/* Clean-room, freestanding, bounded Win16 user-mode execution core. */
#include "x86.h"

#define ARITH (X86_CF|X86_PF|X86_AF|X86_ZF|X86_SF|X86_OF)
#define NOSEG 255u
#define STAGED 64u /* maximum: ENTER nesting level 31, 32 pushed words */

typedef struct { uint8_t *p, v; } pending_byte;
typedef struct {
    x86_cpu c;
    const x86_bus *b;
    x86_result err;
    uint16_t start;
    unsigned len, over, rep, nstore;
    pending_byte stores[STAGED];
} insn;
typedef struct { unsigned mem, reg; uint16_t sel, off; } operand;

static int sx8(unsigned x) { return x < 128u ? (int)x : (int)x - 256; }
static int32_t sx16(uint32_t x) { return x < 32768u ? (int32_t)x : (int32_t)x-65536; }
static uint16_t getreg(const x86_cpu *c,unsigned reg,unsigned w) {
    if (w == 2) return c->r[reg];
    return (uint16_t)((c->r[reg & 3u] >> ((reg & 4u) ? 8 : 0)) & 255u);
}
static void putreg(x86_cpu *c,unsigned reg,unsigned w,uint16_t v) {
    if (w == 2) c->r[reg] = v;
    else if (reg & 4u) c->r[reg&3u] = (uint16_t)((c->r[reg&3u]&255u)|((v&255u)<<8));
    else c->r[reg&3u] = (uint16_t)((c->r[reg&3u]&0xff00u)|(v&255u));
}
static uint8_t *span(insn *d,uint16_t sel,uint16_t off,unsigned w,x86_access a) {
    uint8_t *p;
    if (d->err != X86_OK) return 0;
    p = (uint32_t)off + w > 65536u ? 0 : d->b->map(d->b->opaque,sel,off,w,a);
    if (!p) {
        d->err=X86_MEMORY;
        if(d->b->fault) {
            d->b->fault->selector=sel; d->b->fault->offset=off;
            d->b->fault->width=w; d->b->fault->access=a;
        }
    }
    return p;
}
static uint8_t byte_at(const insn *d,const uint8_t *p) {
    unsigned i=d->nstore;
    while(i) { --i; if(d->stores[i].p==p) return d->stores[i].v; }
    return *p;
}
static uint32_t memrd(insn *d,uint16_t sel,uint16_t off,unsigned w) {
    uint8_t *p=span(d,sel,off,w,X86_READ);
    unsigned i;
    uint32_t x=0;
    if(p) for(i=0;i<w;i++) x|=(uint32_t)byte_at(d,p+i) << (8*i);
    return x;
}
static void memwr(insn *d,uint16_t sel,uint16_t off,unsigned w,uint16_t x) {
    uint8_t *p=span(d,sel,off,w,X86_WRITE);
    unsigned i;
    if(!p) return;
    if(w>STAGED-d->nstore) { d->err=X86_INVALID; return; }
    for(i=0;i<w;i++) {
        d->stores[d->nstore].p=p+i;
        d->stores[d->nstore++].v=(uint8_t)(x>>(8*i));
    }
}
static uint8_t fetch(insn *d) {
    uint8_t *p;
    if(d->err!=X86_OK) return 0;
    if(d->len>=15u) { d->err=X86_INVALID; return 0; }
    if((uint32_t)d->start+d->len>65535u) {
        d->err=X86_MEMORY;
        if(d->b->fault) {
            d->b->fault->selector=d->c.s[X86_CS]; d->b->fault->offset=0xffffu;
            d->b->fault->width=2; d->b->fault->access=X86_EXEC;
        }
        return 0;
    }
    p=span(d,d->c.s[X86_CS],d->c.ip,1,X86_EXEC);
    if(!p) return 0;
    d->len++; d->c.ip=(uint16_t)(d->c.ip+1u); return *p;
}
static uint16_t imm(insn *d,unsigned w) {
    uint16_t a=fetch(d);
    if(w==2) { uint16_t b=fetch(d); a=(uint16_t)(a|(b<<8)); }
    return a;
}
static uint16_t segment(const insn *d,unsigned def) {
    return d->c.s[d->over!=NOSEG ? d->over : def];
}
static operand regop(unsigned r) {
    operand o={0,r,0,0}; return o;
}
static operand absolute(uint16_t s,uint16_t off) {
    operand o={1,0,s,off}; return o;
}
static operand rm(insn *d,uint8_t m) {
    unsigned mod=m>>6, r=m&7u, seg=X86_DS;
    uint16_t base=0;
    if(mod==3u) return regop(r);
    switch(r) {
    case 0: base=(uint16_t)(d->c.r[X86_BX]+d->c.r[X86_SI]); break;
    case 1: base=(uint16_t)(d->c.r[X86_BX]+d->c.r[X86_DI]); break;
    case 2: base=(uint16_t)(d->c.r[X86_BP]+d->c.r[X86_SI]); seg=X86_SS; break;
    case 3: base=(uint16_t)(d->c.r[X86_BP]+d->c.r[X86_DI]); seg=X86_SS; break;
    case 4: base=d->c.r[X86_SI]; break;
    case 5: base=d->c.r[X86_DI]; break;
    case 6: if(!mod) base=imm(d,2); else { base=d->c.r[X86_BP]; seg=X86_SS; } break;
    case 7: base=d->c.r[X86_BX]; break;
    }
    if(mod==1) base=(uint16_t)(base+sx8(fetch(d)));
    else if(mod==2) base=(uint16_t)(base+imm(d,2));
    return absolute(segment(d,seg),base);
}
static uint16_t get(insn *d,operand o,unsigned w) {
    return o.mem ? (uint16_t)memrd(d,o.sel,o.off,w) : getreg(&d->c,o.reg,w);
}
static void put(insn *d,operand o,unsigned w,uint16_t v) {
    if(o.mem) memwr(d,o.sel,o.off,w,v); else putreg(&d->c,o.reg,w,v);
}
static void push(insn *d,uint16_t v) {
    uint16_t sp=(uint16_t)(d->c.r[X86_SP]-2u);
    memwr(d,d->c.s[X86_SS],sp,2,v); d->c.r[X86_SP]=sp;
}
static uint16_t pop(insn *d) {
    uint16_t sp=d->c.r[X86_SP], v=(uint16_t)memrd(d,d->c.s[X86_SS],sp,2);
    d->c.r[X86_SP]=(uint16_t)(sp+2u); return v;
}
static void jump(insn *d,uint16_t cs,uint16_t ip) {
    (void)span(d,cs,ip,1,X86_EXEC);
    d->c.s[X86_CS]=cs; d->c.ip=ip;
}
static void setf(insn *d,unsigned mask,int value) {
    if(value) d->c.flags|=(uint16_t)mask;
    else d->c.flags&=(uint16_t)~mask;
}
static int flag(const insn *d,unsigned mask) { return (d->c.flags & mask)!=0; }
static void szp(insn *d,uint16_t x,unsigned w) {
    unsigned b=x&255u;
    b^=b>>4; b^=b>>2; b^=b>>1;
    setf(d,X86_PF,(b&1u)==0); setf(d,X86_ZF,x==0);
    setf(d,X86_SF,(x&(w==1 ? 128u : 32768u))!=0);
}
/* ALU operation numbers match Intel's group-1 encoding. Undefined logical AF
   is retained rather than treated as an architectural output. */
static uint16_t alu(insn *d,unsigned op,uint16_t a,uint16_t b,unsigned w) {
    unsigned mask=w==1 ? 255u : 65535u, n=w==1 ? 8 : 16;
    uint32_t x=a&mask, y=b&mask, z, cy=0;
    uint16_t r;
    if(op==1 || op==4 || op==6) {
        z=op==1 ? x|y : op==4 ? x&y : x^y;
        r=(uint16_t)z; setf(d,X86_CF|X86_OF,0); szp(d,r,w); return r;
    }
    if(op==2 || op==3) cy=(unsigned)flag(d,X86_CF);
    if(op==0 || op==2) {
        z=x+y+cy; setf(d,X86_CF,z>mask);
        setf(d,X86_OF,(~(x^y)&(x^z)&(1u<<(n-1)))!=0);
    } else {
        z=x-y-cy; setf(d,X86_CF,x<y+cy);
        setf(d,X86_OF,((x^y)&(x^z)&(1u<<(n-1)))!=0);
    }
    r=(uint16_t)(z&mask); setf(d,X86_AF,((x^y^z)&16u)!=0); szp(d,r,w); return r;
}
static uint16_t incdec(insn *d,uint16_t v,unsigned dec,unsigned w) {
    int c=flag(d,X86_CF); uint16_t r=alu(d,dec ? 5u : 0u,v,1,w);
    setf(d,X86_CF,c); return r;
}
static int cc(const insn *d,unsigned n) {
    int x;
    switch(n>>1) {
    case 0: x=flag(d,X86_OF); break;
    case 1: x=flag(d,X86_CF); break;
    case 2: x=flag(d,X86_ZF); break;
    case 3: x=flag(d,X86_CF|X86_ZF); break;
    case 4: x=flag(d,X86_SF); break;
    case 5: x=flag(d,X86_PF); break;
    case 6: x=flag(d,X86_SF)!=flag(d,X86_OF); break;
    default:x=flag(d,X86_ZF)||(flag(d,X86_SF)!=flag(d,X86_OF)); break;
    }
    return x^(int)(n&1u);
}
static void strings(insn *d,unsigned op) {
    unsigned w=1+(op&1u), kind=op&~1u;
    int ds=(kind==0xa4||kind==0xa6||kind==0xac);
    int es=(kind==0xa4||kind==0xa6||kind==0xaa||kind==0xae);
    uint16_t a=0,b=0, step=(uint16_t)(flag(d,X86_DF) ? (0u-w) : w);
    if(d->rep && d->c.r[X86_CX]==0) return;
    if(ds) a=(uint16_t)memrd(d,segment(d,X86_DS),d->c.r[X86_SI],w);
    if(kind==0xa6||kind==0xae)
        b=(uint16_t)memrd(d,d->c.s[X86_ES],d->c.r[X86_DI],w);
    if(kind==0xa4||kind==0xaa)
        memwr(d,d->c.s[X86_ES],d->c.r[X86_DI],w,
              kind==0xa4 ? a : getreg(&d->c,X86_AX,w));
    if(kind==0xac) putreg(&d->c,X86_AX,w,a);
    if(kind==0xa6||kind==0xae)
        (void)alu(d,7,kind==0xa6 ? a : getreg(&d->c,X86_AX,w),b,w);
    if(ds) d->c.r[X86_SI]=(uint16_t)(d->c.r[X86_SI]+step);
    if(es) d->c.r[X86_DI]=(uint16_t)(d->c.r[X86_DI]+step);
    if(d->rep) {
        d->c.r[X86_CX]--;
        if(d->c.r[X86_CX] &&
           ((kind!=0xa6&&kind!=0xae)||(flag(d,X86_ZF)==(d->rep==0xf3))))
            d->c.ip=d->start;
    }
}
static x86_result interrupt_(insn *d,uint8_t vector) {
    if(d->err!=X86_OK) return d->err;
    if(d->b->fault) d->b->fault->vector=vector;
    if(!d->b->interrupt) return X86_INTERRUPT;
    return d->b->interrupt(d->b->opaque,&d->c,vector);
}
static uint16_t shift(insn *d,unsigned op,uint16_t v,unsigned w,unsigned count) {
    unsigned mask=w==1 ? 255u : 65535u, bits=w*8u, sign=1u<<(bits-1u);
    unsigned i,cur=v&mask,c=(unsigned)flag(d,X86_CF),last=0,count1=count&31u;
    if(!count1) return v;
    /* Small bounded loops avoid signed shifts, & handle counts >= word width. */
    for(i=0;i<count1;i++) {
        if(op==0 || op==2 || op==4) {
            last=(cur&sign)!=0; cur=(cur<<1)&mask;
            if(op==0) cur|=last; else if(op==2) cur|=c;
        } else {
            last=cur&1u;
            if(op==7) cur=(cur>>1)|(cur&sign);
            else { cur>>=1; if(op==1 && last) cur|=sign; if(op==3 && c) cur|=sign; }
        }
        c=last;
    }
    setf(d,X86_CF,(int)c);
    if(count1==1u) {
        if(op==0||op==2||op==4) setf(d,X86_OF,((cur&sign)!=0)!=(int)c);
        else if(op==1||op==3) setf(d,X86_OF,((cur^(cur<<1))&sign)!=0);
        else if(op==5) setf(d,X86_OF,(v&sign)!=0);
        else setf(d,X86_OF,0);
    }
    if(op>=4) szp(d,(uint16_t)cur,w);
    return (uint16_t)cur;
}
static x86_result group3(insn *d,unsigned op) {
    unsigned w=1u+(op&1u);
    uint8_t m=fetch(d); unsigned sub=(m>>3)&7u;
    operand o=rm(d,m);
    uint16_t a=get(d,o,w), v, hi;
    unsigned bits=w*8u, mask=w==1 ? 255u : 65535u;
    uint32_t value, q;
    int32_t product;
    int64_t svalue,sdiv,sq;
    switch(sub) {
    case 0: v=imm(d,w); (void)alu(d,4,a,v,w); break;
    case 1: return X86_INVALID;
    case 2: put(d,o,w,(uint16_t)~a); break;
    case 3: put(d,o,w,alu(d,5,0,a,w)); break;
    case 4: case 5:
        v=getreg(&d->c,X86_AX,w);
        if(sub==4) value=(uint32_t)v*a;
        else {
            product=w==1 ? sx8(v)*sx8(a) : sx16(v)*sx16(a);
            value=(uint32_t)product;
        }
        hi=(uint16_t)((value>>bits)&mask);
        if(w==1) d->c.r[X86_AX]=(uint16_t)value;
        else { d->c.r[X86_AX]=(uint16_t)value; d->c.r[X86_DX]=hi; }
        setf(d,X86_CF|X86_OF,sub==4 ? hi!=0 :
             hi!=((value&(1u<<(bits-1))) ? mask : 0u));
        break;
    case 6: case 7:
        if(!a) return X86_DIVIDE;
        value=w==1 ? d->c.r[X86_AX] :
             ((uint32_t)d->c.r[X86_DX]<<16)|d->c.r[X86_AX];
        if(sub==6) {
            q=value/a;
            if(q>mask) return X86_DIVIDE;
            v=(uint16_t)q; hi=(uint16_t)(value%a);
        } else {
            svalue=value;
            if(w==1) svalue=sx16(value);
            else if(value & 0x80000000u) svalue-=((int64_t)1<<32);
            sdiv=w==1 ? sx8(a) : sx16(a);
            sq=svalue/sdiv;
            if(sq < -(int64_t)(1u<<(bits-1)) || sq >= (int64_t)(1u<<(bits-1)))
                return X86_DIVIDE;
            v=(uint16_t)sq; hi=(uint16_t)(svalue%sdiv);
        }
        if(w==1) d->c.r[X86_AX]=(uint16_t)((v&255u)|((hi&255u)<<8));
        else { d->c.r[X86_AX]=v; d->c.r[X86_DX]=hi; }
        break;
    }
    return X86_OK;
}
static void imul2(insn *d,unsigned reg,uint16_t a,uint16_t b) {
    int32_t p=sx16(a)*sx16(b);
    d->c.r[reg]=(uint16_t)p; setf(d,X86_CF|X86_OF,p>32767 || p< -32768);
}
/* 386 bit strings (16-bit operands/addressing). The register index is
   SIGNED only for locating a word in memory; immediate indices never move
   the encoded effective address. No implementation-defined signed shift. */
static x86_result bit_string(insn *d,unsigned op) {
    uint8_t m=fetch(d);
    unsigned sub=(m>>3)&7u, index, mode;
    operand o;
    uint16_t a,mask;
    if(op==0xba && sub<4u) return X86_INVALID;
    o=rm(d,m);
    if(op==0xba) {
        mode=sub-4u; index=fetch(d);
    } else {
        mode=(op-0xa3u)>>3;
        index=d->c.r[sub];
        if(o.mem) {
            /* Removing the remainder before dividing is exact for negatives. */
            int32_t word=(sx16(index)-(int32_t)(index&15u))/16;
            o.off=(uint16_t)((int32_t)o.off+2*word);
        }
    }
    mask=(uint16_t)(1u<<(index&15u)); a=get(d,o,2);
    setf(d,X86_CF,(a&mask)!=0);
    if(mode==1) put(d,o,2,(uint16_t)(a|mask));
    else if(mode==2) put(d,o,2,(uint16_t)(a&~mask));
    else if(mode==3) put(d,o,2,(uint16_t)(a^mask));
    return X86_OK;
}
static void bit_scan(insn *d,unsigned reverse) {
    uint8_t m=fetch(d); operand o=rm(d,m);
    uint16_t a=get(d,o,2); unsigned n;
    setf(d,X86_ZF,a==0);
    if(a) {
        n=reverse ? 15u : 0u;
        while((a&(1u<<n))==0u){if(reverse) --n; else ++n;}
        d->c.r[(m>>3)&7u]=(uint16_t)n;
    } /* Zero source: architectural destination is undefined; keep it. */
}
static void double_shift(insn *d,unsigned op) {
    uint8_t m=fetch(d); operand o=rm(d,m);
    unsigned n=((op&1u)?d->c.r[X86_CX]:fetch(d))&31u;
    uint16_t src=d->c.r[(m>>3)&7u],old=get(d,o,2),v;
    uint32_t pair;
    if(!n) {
        /* This is an r/m destination even when the effective count is zero.
           Check its write permission without changing any bytes or flags. */
        if(o.mem) (void)span(d,o.sel,o.off,2,X86_WRITE);
        return;
    }
    /* Treat the pair as an unsigned 32-bit ring. For documented counts
       1..16 every incoming bit is from src. Results and affected flags for
       counts 17..31 are undefined on x86; this deterministic extension is
       not a guest compatibility promise. n is 1..31, no width-sized C shift. */
    if(op&8u) {
        pair=((uint32_t)src<<16)|old;
        setf(d,X86_CF,(int)((pair>>(n-1u))&1u));
        v=(uint16_t)((pair>>n)|(pair<<(32u-n)));
    } else {
        pair=((uint32_t)old<<16)|src;
        setf(d,X86_CF,(int)((pair>>(32u-n))&1u));
        v=(uint16_t)(((pair<<n)|(pair>>(32u-n)))>>16);
    }
    if(n==1u) setf(d,X86_OF,((old^v)&0x8000u)!=0);
    szp(d,v,2); put(d,o,2,v);
}
/* 8086/286/386 legacy decimal adjust operations. The two decimal corrections
   are based on the input AL and AF/CF, not the already-adjusted byte. */
static void decimal_adjust(insn *d,unsigned op) {
    unsigned al=getreg(&d->c,X86_AX,1),ax=d->c.r[X86_AX];
    int low=(al&15u)>9u || flag(d,X86_AF);
    int high=al>0x99u || flag(d,X86_CF);
    if(op==0x27 || op==0x2f) {
        unsigned correction=(low?6u:0u)+(high?0x60u:0u);
        uint16_t adjusted=(uint16_t)((op==0x27?al+correction:al-correction)&255u);
        putreg(&d->c,X86_AX,1,adjusted);
        setf(d,X86_AF,low);
        /* DAS unlike DAA may borrow from the low adjust alone (AL < 6). */
        setf(d,X86_CF,high || (op==0x2f && low && al<6u));
        szp(d,adjusted,1);
    } else {
        /* AAA/AAS adjust the full AX; this also handles out-of-range digits
           as on 286+. Only the low nibble of AL is retained. */
        if(low) ax=op==0x37 ? ax+0x106u : ax-0x106u;
        d->c.r[X86_AX]=(uint16_t)(ax&0xff0fu);
        setf(d,X86_AF|X86_CF,low);
    }
}
static x86_result decimal_radix(insn *d,unsigned op) {
    unsigned base=fetch(d);
    uint16_t ax=d->c.r[X86_AX],low=(uint16_t)(ax&255u);
    if(d->err!=X86_OK) return d->err;
    if(op==0xd4) {
        if(!base) return X86_DIVIDE;
        d->c.r[X86_AX]=(uint16_t)(((low/base)<<8)|(low%base));
    } else d->c.r[X86_AX]=(uint16_t)((low+(ax>>8)*base)&255u);
    szp(d,(uint16_t)(d->c.r[X86_AX]&255u),1);
    return X86_OK;
}
static x86_result execute(insn *d,unsigned op) {
    uint8_t m; unsigned w=1u+(op&1u),sub,r,i;
    uint16_t a,b,off,sel,tmp; uint32_t fp;
    operand o, rg; int take;
    if(op<0x40u && (op&7u)<=5u) {
        sub=op>>3; 
        if((op&7u)<4u) {
            m=fetch(d); o=rm(d,m); rg=regop((m>>3)&7u);
            if(op&2u) { operand swap=o; o=rg; rg=swap; }
            a=get(d,o,w); b=get(d,rg,w);
        } else { o=regop(0); a=get(d,o,w); b=imm(d,w); }
        tmp=alu(d,sub,a,b,w);
        if(sub!=7u) put(d,o,w,tmp);
        return X86_OK;
    }
    if(op>=0x40 && op<0x50) {
        r=op&7u; d->c.r[r]=incdec(d,d->c.r[r],op&8u,2); return X86_OK;
    }
    if(op>=0x50 && op<0x60) {
        r=op&7u;
        if(op&8u) { a=pop(d); d->c.r[r]=a; } else push(d,d->c.r[r]);
        return X86_OK;
    }
    if(op>=0x70 && op<0x80) {
        a=(uint16_t)sx8(fetch(d));
        if(cc(d,op&15u)) jump(d,d->c.s[X86_CS],(uint16_t)(d->c.ip+a));
        return X86_OK;
    }
    if(op>=0x90 && op<=0x97) {
        r=op&7u; a=d->c.r[X86_AX]; d->c.r[X86_AX]=d->c.r[r]; d->c.r[r]=a;
        return X86_OK;
    }
    if(op>=0xb0 && op<=0xbf) {
        w=op<0xb8 ? 1u : 2u; a=imm(d,w); putreg(&d->c,op&7u,w,a); return X86_OK;
    }
    switch(op) {
    case 0x27: case 0x2f: case 0x37: case 0x3f: decimal_adjust(d,op); break;
    case 0x06: case 0x0e: case 0x16: case 0x1e: push(d,d->c.s[op>>3]); break;
    case 0x07: case 0x17: case 0x1f: a=pop(d); d->c.s[op>>3]=a; break;
    case 0x0f:
        sub=fetch(d);
        if(sub==0x01) {
            /* Legacy user-mode SMSW r16: report the guest's virtual PE bit.
               All other group-7 operations and memory SMSW remain declined,
               including LMSW, descriptor table access and host state reads. */
            m=fetch(d);
            if((m&0xf8u)!=0xe0u)return X86_UNSUPPORTED;
            d->c.r[m&7u]=1;
        } else if(sub>=0x80 && sub<=0x8f) {
            a=imm(d,2);
            if(cc(d,sub&15u)) jump(d,d->c.s[X86_CS],(uint16_t)(d->c.ip+a));
        } else if(sub>=0x90 && sub<=0x9f) {
            m=fetch(d); o=rm(d,m); put(d,o,1,(uint16_t)cc(d,sub&15u));
        } else if(sub==0xa3 || sub==0xab || sub==0xb3 || sub==0xbb || sub==0xba) {
            return bit_string(d,sub);
        } else if(sub==0xbc || sub==0xbd) {
            bit_scan(d,sub&1u);
        } else if(sub==0xa4 || sub==0xa5 || sub==0xac || sub==0xad) {
            double_shift(d,sub);
        } else if(sub==0xaf || sub==0xb6 || sub==0xbe) {
            m=fetch(d); o=rm(d,m); r=(m>>3)&7u;
            if(sub==0xaf) { a=get(d,o,2); imul2(d,r,d->c.r[r],a); }
            else { a=get(d,o,1); d->c.r[r]=sub==0xb6 ? a : (uint16_t)sx8(a); }
        } else return X86_UNSUPPORTED;
        break;
    case 0x60:
        a=d->c.r[X86_SP]; for(i=0;i<8;i++) push(d,i==X86_SP ? a : d->c.r[i]);
        break;
    case 0x61:
        for(i=8;i;i--) {
            if(i-1==X86_SP) d->c.r[X86_SP]=(uint16_t)(d->c.r[X86_SP]+2u);
            else { a=pop(d); d->c.r[i-1]=a; }
        } break;
    case 0x68: case 0x6a:
        a=op==0x68 ? imm(d,2) : (uint16_t)sx8(fetch(d)); push(d,a); break;
    case 0x69: case 0x6b:
        m=fetch(d); o=rm(d,m); a=get(d,o,2);
        b=op==0x69 ? imm(d,2) : (uint16_t)sx8(fetch(d));
        imul2(d,(m>>3)&7u,a,b); break;
    case 0x80: case 0x81: case 0x83:
        m=fetch(d); o=rm(d,m); sub=(m>>3)&7u;
        b=op==0x83 ? (uint16_t)sx8(fetch(d)) : imm(d,w);
        a=get(d,o,w); tmp=alu(d,sub,a,b,w); if(sub!=7) put(d,o,w,tmp); break;
    case 0x84: case 0x85:
        m=fetch(d); o=rm(d,m); a=get(d,o,w); b=getreg(&d->c,(m>>3)&7u,w);
        (void)alu(d,4,a,b,w); break;
    case 0x86: case 0x87:
        m=fetch(d); o=rm(d,m); r=(m>>3)&7u;
        a=get(d,o,w); b=getreg(&d->c,r,w); put(d,o,w,b); putreg(&d->c,r,w,a); break;
    case 0x88: case 0x89: case 0x8a: case 0x8b:
        m=fetch(d); o=rm(d,m); r=(m>>3)&7u;
        if(op&2u) { a=get(d,o,w); putreg(&d->c,r,w,a); }
        else put(d,o,w,getreg(&d->c,r,w));
        break;
    case 0x8c: case 0x8e:
        m=fetch(d); r=(m>>3)&7u; o=rm(d,m);
        if(r>=4 || (op==0x8e && r==X86_CS)) return X86_INVALID;
        if(op==0x8c) put(d,o,2,d->c.s[r]); else { a=get(d,o,2); d->c.s[r]=a; }
        break;
    case 0x8d: m=fetch(d); o=rm(d,m); if(!o.mem) return X86_INVALID;
        d->c.r[(m>>3)&7u]=o.off; break;
    case 0x8f: m=fetch(d); if(m&0x38u) return X86_INVALID;
        o=rm(d,m); a=pop(d); put(d,o,2,a); break;
    case 0x98: d->c.r[X86_AX]=(uint16_t)sx8(d->c.r[X86_AX]&255u); break;
    case 0x99: d->c.r[X86_DX]=(d->c.r[X86_AX]&32768u) ? 65535u : 0; break;
    case 0x9a: case 0xea:
        off=imm(d,2); sel=imm(d,2);
        if(op==0x9a) { push(d,d->c.s[X86_CS]); push(d,d->c.ip); }
        jump(d,sel,off); break;
    case 0x9c: push(d,(uint16_t)(d->c.flags|2u)); break;
    case 0x9d: a=pop(d);
        d->c.flags=(uint16_t)((d->c.flags&~(ARITH|X86_DF))|(a&(ARITH|X86_DF))|2u); break;
    case 0x9e: d->c.flags=(uint16_t)((d->c.flags&~0xd5u)|((d->c.r[X86_AX]>>8)&0xd5u)|2u); break;
    case 0x9f: putreg(&d->c,4,1,(uint16_t)((d->c.flags&0xd5u)|2u)); break;
    case 0xa0: case 0xa1: case 0xa2: case 0xa3:
        a=imm(d,2); o=absolute(segment(d,X86_DS),a);
        if(op&2u) put(d,o,w,getreg(&d->c,X86_AX,w));
        else { a=get(d,o,w); putreg(&d->c,X86_AX,w,a); }
        break;
    case 0xa4: case 0xa5: case 0xa6: case 0xa7:
    case 0xaa: case 0xab: case 0xac: case 0xad: case 0xae: case 0xaf: strings(d,op); break;
    case 0xa8: case 0xa9: a=imm(d,w); (void)alu(d,4,getreg(&d->c,X86_AX,w),a,w); break;
    case 0xc0: case 0xc1: case 0xd0: case 0xd1: case 0xd2: case 0xd3:
        m=fetch(d); o=rm(d,m); sub=(m>>3)&7u;
        if(sub==6) return X86_INVALID;
        r=op<0xd0 ? fetch(d) : (op&2u) ? getreg(&d->c,X86_CX,1) : 1u;
        a=get(d,o,w);
        if(r&31u) put(d,o,w,shift(d,sub,a,w,r));
        break;
    case 0xc2: case 0xc3: case 0xca: case 0xcb:
        a=!(op&1u) ? imm(d,2) : 0; off=pop(d); sel=(op&8u) ? pop(d) : d->c.s[X86_CS];
        d->c.r[X86_SP]=(uint16_t)(d->c.r[X86_SP]+a); jump(d,sel,off); break;
    case 0xc4: case 0xc5:
        m=fetch(d); o=rm(d,m); if(!o.mem) return X86_INVALID;
        fp=memrd(d,o.sel,o.off,4); d->c.r[(m>>3)&7u]=(uint16_t)fp;
        d->c.s[op==0xc4 ? X86_ES : X86_DS]=(uint16_t)(fp>>16); break;
    case 0xc6: case 0xc7:
        m=fetch(d); if(m&0x38u) return X86_INVALID;
        o=rm(d,m); a=imm(d,w); put(d,o,w,a); break;
    case 0xc8: { /* ENTER: stage all frame copies; failed final push is atomic. */
        unsigned level;
        a=imm(d,2); level=fetch(d)&31u; off=d->c.r[X86_BP];
        push(d,off); b=d->c.r[X86_SP];
        if(level) { for(i=1;i<level;i++) {
            off=(uint16_t)(off-2u); tmp=(uint16_t)memrd(d,d->c.s[X86_SS],off,2); push(d,tmp);
        } push(d,b); }
        d->c.r[X86_BP]=b; d->c.r[X86_SP]=(uint16_t)(d->c.r[X86_SP]-a); break;
    }
    case 0xc9: d->c.r[X86_SP]=d->c.r[X86_BP]; a=pop(d); d->c.r[X86_BP]=a; break;
    case 0xcc: return interrupt_(d,3);
    case 0xcd: a=fetch(d); return interrupt_(d,(uint8_t)a);
    case 0xce: if(flag(d,X86_OF)) return interrupt_(d,4); break;
    case 0xd4: case 0xd5: return decimal_radix(d,op);
    case 0xd7:
        off=(uint16_t)(d->c.r[X86_BX]+getreg(&d->c,X86_AX,1));
        a=(uint16_t)memrd(d,segment(d,X86_DS),off,1); putreg(&d->c,X86_AX,1,a); break;
    case 0xe0: case 0xe1: case 0xe2: case 0xe3:
        a=(uint16_t)sx8(fetch(d));
        if(op==0xe3) take=d->c.r[X86_CX]==0;
        else { d->c.r[X86_CX]--; take=d->c.r[X86_CX]!=0 &&
                     (op==0xe2 || flag(d,X86_ZF)==(op==0xe1)); }
        if(take) jump(d,d->c.s[X86_CS],(uint16_t)(d->c.ip+a));
        break;
    case 0xe8: case 0xe9: case 0xeb:
        a=op==0xeb ? (uint16_t)sx8(fetch(d)) : imm(d,2);
        if(op==0xe8) push(d,d->c.ip);
        jump(d,d->c.s[X86_CS],(uint16_t)(d->c.ip+a)); break;
    case 0xf5: setf(d,X86_CF,!flag(d,X86_CF)); break;
    case 0xf6: case 0xf7: return group3(d,op);
    case 0xf8: case 0xf9: setf(d,X86_CF,(int)(op&1u)); break;
    case 0xfc: case 0xfd: setf(d,X86_DF,(int)(op&1u)); break;
    case 0xfe: case 0xff:
        m=fetch(d); o=rm(d,m); sub=(m>>3)&7u;
        if(sub<2) { a=get(d,o,w); tmp=incdec(d,a,sub,w); put(d,o,w,tmp); break; }
        if(op==0xfe || sub==7) return X86_INVALID;
        if(sub==3 || sub==5) {
            if(!o.mem) return X86_INVALID;
            fp=memrd(d,o.sel,o.off,4); off=(uint16_t)fp; sel=(uint16_t)(fp>>16);
            if(sub==3) { push(d,d->c.s[X86_CS]); push(d,d->c.ip); }
            jump(d,sel,off);
        } else {
            a=get(d,o,2);
            if(sub==2) push(d,d->c.ip);
            if(sub==6) push(d,a); else jump(d,d->c.s[X86_CS],a);
        } break;
    case 0x6c: case 0x6d: case 0x6e: case 0x6f: case 0xe4: case 0xe5: case 0xe6:
    case 0xe7: case 0xec: case 0xed: case 0xee: case 0xef: case 0xf4: case 0xfa:
    case 0xfb: return X86_PRIVILEGED;
    default: return X86_UNSUPPORTED;
    }
    return X86_OK;
}
void x86_reset(x86_cpu *c) {
    unsigned i; if(!c) return;
    for(i=0;i<8;i++) c->r[i]=0;
    for(i=0;i<4;i++) c->s[i]=0;
    c->ip=0; c->flags=2;
}
x86_result x86_step(x86_cpu *c,const x86_bus *b) {
    insn d;
    unsigned op,i;
    x86_result status;
    if(!c||!b||!b->map) return X86_ARGUMENT;
    d.c=*c; d.b=b; d.err=X86_OK; d.start=c->ip;
    d.len=0; d.over=NOSEG; d.rep=0; d.nstore=0;
    if(b->fault) {
        b->fault->cs=c->s[X86_CS]; b->fault->ip=c->ip; b->fault->opcode=0;
        b->fault->selector=0; b->fault->offset=0; b->fault->width=0;
        b->fault->vector=0; b->fault->access=X86_EXEC;
    }
    for(;;) {
        op=fetch(&d); if(d.err!=X86_OK) return d.err;
        if(op==0x26||op==0x2e||op==0x36||op==0x3e) d.over=(op>>3)&3u;
        else if(op==0xf2||op==0xf3) d.rep=op;
        else break;
    }
    if(b->fault) b->fault->opcode=(uint8_t)op;
    if(d.rep && !(op>=0xa4&&op<=0xaf&&op!=0xa8&&op!=0xa9) &&
       !(d.rep==0xf3&&op==0x90)) return X86_UNSUPPORTED;
    status=execute(&d,op);
    if(d.err!=X86_OK) return d.err;
    if(status==X86_OK || status==X86_STOP) {
        for(i=0;i<d.nstore;i++) *d.stores[i].p=d.stores[i].v;
        *c=d.c;
    }
    return status;
}
x86_result x86_run(x86_cpu *c,const x86_bus *b,uint32_t budget,uint32_t *used) {
    uint32_t n=0;
    x86_result s;
    if(used) *used=0;
    if(!c||!b||!b->map) return X86_ARGUMENT;
    while(n<budget) {
        s=x86_step(c,b);
        if(s==X86_OK || s==X86_STOP) ++n;
        if(s!=X86_OK) { if(used) *used=n; return s; }
    }
    if(used) *used=n;
    return X86_BUDGET;
}
const char *x86_result_name(x86_result r) {
    switch(r) {
    case X86_OK:return "ok"; case X86_STOP:return "stop"; case X86_BUDGET:return "budget";
    case X86_MEMORY:return "memory"; case X86_UNSUPPORTED:return "unsupported";
    case X86_INVALID:return "invalid"; case X86_PRIVILEGED:return "privileged";
    case X86_INTERRUPT:return "unhandled interrupt"; case X86_DIVIDE:return "divide error";
    case X86_ARGUMENT:return "invalid argument"; default:return "unknown";
    }
}
