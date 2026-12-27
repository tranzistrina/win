/* Independent word arithmetic oracle + direct silicon oracle on x86-64.
   Uses the same public interface as Win16 guests. No privileged instructions. */
#include "../x86.h"
#ifdef X86_TEST_FREESTANDING
#include "aarch64_semihost/minic.h"
#else
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#endif
#define FLAGS (X86_CF|X86_PF|X86_AF|X86_ZF|X86_SF|X86_OF)
#define ALL (FLAGS|X86_IF|X86_DF|2u)
#define CH(x) do{++checks;if(!(x)){fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#x);exit(1);}}while(0)
enum {CS=8,DS=16,SS=24,ES=32,ROM=40};
static uint8_t seg[5][65536];
static unsigned cap[5], checks, natreg, natmem, portable, walk, fault_cases;
static x86_cpu cpu;
static x86_fault info;
static uint8_t *map(void *arg,uint16_t s,uint16_t o,uint32_t n,x86_access a){
    unsigned i;
    (void)arg;
    if(s<CS||s>ROM||(s&7u))return NULL;
    i=s/8u-1u;
    if(n==0|| (uint32_t)o+n>cap[i] || (a==X86_EXEC&&s!=CS) || (a==X86_WRITE&&(s==CS||s==ROM)))
        return NULL;
    return &seg[i][o];
}
static const x86_bus bus={NULL,map,NULL,&info};
static void reset(void){
    for(unsigned i=0;i<5;i++)cap[i]=65536;
    x86_reset(&cpu);
    cpu.s[X86_CS]=CS;cpu.s[X86_DS]=DS;cpu.s[X86_SS]=SS;cpu.s[X86_ES]=ES;
    cpu.r[X86_SP]=0x100;
}
static void code(const uint8_t *p,size_t n){memcpy(seg[0],p,n);cpu.ip=0;}
#define CODE(...) do{const uint8_t v_[]={__VA_ARGS__};code(v_,sizeof v_);}while(0)
static void step(void){CH(x86_step(&cpu,&bus)==X86_OK);}
static uint16_t rand16(void){static uint32_t s=34834177;s^=s<<13;s^=s>>17;s^=s<<5;return (uint16_t)s;}
static unsigned parity(uint16_t x){unsigned n=0;for(unsigned i=0;i<8;i++) n+=(x>>i)&1u;return !(n&1u);}
static unsigned word(unsigned bank,unsigned i){return (unsigned)seg[bank][i]|((unsigned)seg[bank][i+1]<<8);}
static void wr(unsigned bank,unsigned i,uint16_t x){seg[bank][i]=(uint8_t)x;seg[bank][i+1]=(uint8_t)(x>>8);}
#ifdef X86_NATIVE_ORACLE
extern uint32_t xplus_native(unsigned kind,uint16_t a,uint16_t b,uint8_t count,uint16_t flags);
extern unsigned xplus_mem_native(unsigned kind,void *base,uint16_t index);
static void native_reg(unsigned kind,uint16_t a,uint16_t b,unsigned count,uint16_t prior,
                       unsigned mask,int dst_defined) {
    uint32_t out=xplus_native(kind,a,b,(uint8_t)count,prior);
    if(dst_defined) CH(cpu.r[X86_AX]==(uint16_t)out);
    CH((cpu.flags&mask)==((out>>16)&mask));
    natreg++;
}
#else
#define native_reg(kind,a,b,count,prior,mask,defined) ((void)0)
#endif
static void scans(void){
    reset();
    for(unsigned rev=0;rev<2;rev++)for(unsigned x=0;x<65536;x++){
        uint16_t init=rand16();unsigned k=0;
        cpu.r[X86_AX]=init;cpu.r[X86_DX]=(uint16_t)x;
        uint16_t prior=(uint16_t)(2u|X86_IF|X86_DF|(rand16()&FLAGS));cpu.flags=prior;
        CODE(0x0f,0xbc+rev,0xc2); /* BS[F/R] AX,DX */
        step();
        if(x){
            if(rev){for(unsigned j=0;j<16;j++)if(x&(1u<<j))k=j;}
            else {for(k=0;k<16;k++)if(x&(1u<<k))break;}
            CH(cpu.r[X86_AX]==k);
        }
        CH(((cpu.flags&X86_ZF)!=0u)==(x==0));
        CH((cpu.flags&~FLAGS)==(prior&~FLAGS) && cpu.r[X86_DX]==x && cpu.ip==3);
        native_reg(4u+rev,init,(uint16_t)x,0,prior,X86_ZF,x!=0);
        portable++;
    }
}
static void register_bits(void){
    reset();
    for(unsigned kind=0;kind<4;kind++)for(unsigned direct=0;direct<2;direct++){
        for(unsigned j=0;j<4096;j++){
            uint16_t a=rand16(),ix=rand16(),prior=(uint16_t)(2u|X86_DF|X86_IF|(rand16()&FLAGS));
            uint16_t m=(uint16_t)(1u<<(ix%16u));
            cpu.flags=prior;cpu.r[X86_AX]=a;cpu.r[X86_DX]=ix;
            if(direct){CODE(0x0f,0xba,0xe0+8*kind,(uint8_t)ix);}
            else{CODE(0x0f,0xa3+8*kind,0xd0);}
            step();
            CH(cpu.r[X86_AX]==(kind==0?a:kind==1?(uint16_t)(a|m):kind==2?(uint16_t)(a&~m):(uint16_t)(a^m)));
            CH(((cpu.flags&X86_CF)!=0)==((a&m)!=0) && (cpu.flags&X86_ZF)==(prior&X86_ZF));
            CH(cpu.ip==(direct?4:3) && cpu.r[X86_DX]==ix && (cpu.flags&~FLAGS)==(prior&~FLAGS));
            native_reg(kind,a,ix,0,prior,X86_CF|X86_ZF,1);portable++;
        }
    }
}
static void doubles(void){
    reset();
    for(unsigned right=0;right<2;right++)for(unsigned fromcl=0;fromcl<2;fromcl++){
        for(unsigned j=0;j<16384;j++){
            unsigned raw=j&255u,n=raw%32u,cy=0;
            uint16_t a=rand16(),b=rand16(),r=a,s=b;
            uint16_t prior=(uint16_t)(2u|X86_DF|X86_IF|(rand16()&FLAGS));
            cpu.r[X86_AX]=a;cpu.r[X86_DX]=b;cpu.r[X86_CX]=(uint16_t)(0xee00|raw);cpu.flags=prior;
            CODE(0x0f,0xa4+8*right+fromcl,0xd0,raw); /* r/m=AX, src=DX */
            step();CH(cpu.ip==(fromcl?3:4)&&cpu.r[X86_DX]==b&&cpu.r[X86_CX]==(0xee00u|raw));
            CH((cpu.flags&~FLAGS)==(prior&~FLAGS));
            if(n<=16){
                unsigned mask,expected;
                for(unsigned i=0;i<n;i++){
                    if(right){cy=r&1u;r=(uint16_t)((r/2u)|((s&1u)*32768u));s=(uint16_t)(s/2u);}
                    else {cy=r>>15;r=(uint16_t)(2u*r+(s>>15));s=(uint16_t)(2u*s);}
                }
                /* n=0 preserves ALL flags; n>1 leaves OF undefined; AF
                   undefined for all positive counts. Never test undefined bits. */
                if(!n){mask=FLAGS;expected=prior;}
                else{
                    mask=X86_CF|X86_ZF|X86_SF|X86_PF|(n==1?X86_OF:0);
                    expected=(cy?X86_CF:0)|(r==0?X86_ZF:0)|(r>>15?X86_SF:0)|(parity(r)?X86_PF:0)|
                              (n==1&&((r^a)&0x8000u)?X86_OF:0);
                }
                CH(cpu.r[X86_AX]==r);CH((cpu.flags&mask)==(expected&mask));
                native_reg(6u+right,a,b,raw,prior,mask,1);
                portable++;
            }
        }
    }
}
static void memory_bits(void){
    enum {N=8200};
#ifdef X86_NATIVE_ORACLE
    static uint8_t ref[N];
#endif
    static const uint16_t edge[]={0,1,7,15,16,17,31,32,63,255,0x7ffe,0x7fff,0x8000,0x8001,0xffdf,0xffef,0xfff0,0xfff1,0xfffe,0xffff};
    reset();
    for(unsigned i=0;i<N;i++)seg[1][i]=(uint8_t)rand16();
#ifdef X86_NATIVE_ORACLE
    memcpy(ref,seg[1],N);
#endif
    for(unsigned mode=0;mode<8;mode++)for(unsigned j=0;j<2048;j++){
        unsigned kind=mode%4,imm=mode/4,base=4096u+(j&1u);
        uint16_t bits=imm?0xf1u:j<sizeof edge/sizeof edge[0]?edge[j]:rand16();
        /* Independent reference: walk one byte per eight bits from the base,
           not in 16-bit words. One extra guard byte on both sides. */
        int idx=imm?(int)(bits%16u):bits<0x8000u?(int)bits:(int)bits-65536;
        unsigned p=base,b=(unsigned)(idx<0?-idx:idx)%8u;
        if(idx>=0)p+=(unsigned)idx/8u;
        else {p-=((unsigned)-idx+7u)/8u;b=(8u-b)%8u;}
        unsigned mask=1u<<b, a=seg[1][p],oldf=rand16()&FLAGS;
        unsigned l=p?seg[1][p-1]:0,r=seg[1][p+1];
        unsigned v=kind==0?a:kind==1?(a|mask):kind==2?(a&~mask):(a^mask);
        cpu.r[X86_SI]=bits;cpu.r[X86_BX]=(uint16_t)base;cpu.flags=(uint16_t)(2u|X86_IF|X86_DF|oldf);
        if(imm){CODE(0x0f,0xba,0x27+8*kind,0xf1);}
        else{CODE(0x0f,0xa3+8*kind,0x37);} /* r/m [BX], offset SI */
        step();
        CH(seg[1][p]==v&&((cpu.flags&X86_CF)!=0)==((a&mask)!=0));
        CH((!p||l==seg[1][p-1])&&r==seg[1][p+1]&&(cpu.flags&X86_ZF)==(oldf&X86_ZF));
        CH(cpu.r[X86_SI]==bits&&cpu.r[X86_BX]==base&&cpu.ip==(imm?4:3));
#ifdef X86_NATIVE_ORACLE
        CH(xplus_mem_native(mode,ref+base,bits)==((cpu.flags&X86_CF)!=0));
        CH(!memcmp(seg[1],ref,N));natmem++;
#endif
        walk++;
    }
}
static void fault(x86_result want,uint16_t sel,uint16_t off,unsigned w,x86_access access){
    x86_cpu before=cpu;
    CH(x86_step(&cpu,&bus)==want);CH(!memcmp(&cpu,&before,sizeof cpu));
    CH(info.cs==before.s[X86_CS]&&info.ip==before.ip);
    if(want==X86_MEMORY) CH(info.selector==sel&&info.offset==off&&info.width==w&&info.access==access);
    fault_cases++;
}
static void edges(void){
    /* All destinations must be transactional; width=2 even for a single bit.
       Prefixes do not waive permissions or move a memory immediate to a new word. */
    reset();cpu.s[X86_DS]=ROM;cpu.r[X86_BX]=4;cpu.r[X86_SI]=0xffff;
    wr(4,2,0xffff);CODE(0x0f,0xa3,0x37);step();CH(cpu.flags&X86_CF);
    for(unsigned k=1;k<4;k++){
        CODE(0x0f,0xa3+8*k,0x37);fault(X86_MEMORY,ROM,2,2,X86_WRITE);
        CH(word(4,2)==65535);
    }
    reset();cpu.r[X86_BX]=1;cpu.r[X86_CX]=0xffff;
    CODE(0x0f,0xa3,0x0f);fault(X86_MEMORY,DS,0xffff,2,X86_READ);
    cpu.r[X86_BX]=0;wr(1,65534,0x8000);
    CODE(0x0f,0xa3,0x0f);step();CH(cpu.flags&X86_CF); /* wrapped 16-bit EA */
    reset();cpu.r[X86_BP]=20;wr(2,20,0xf000);wr(3,20,0x0001);
    CODE(0x0f,0xbc,0x46,0);step();CH(cpu.r[X86_AX]==12);
    CODE(0x26,0x0f,0xbc,0x46,0);step();CH(cpu.r[X86_AX]==0);
    cpu.r[X86_SI]=0x1234;CODE(0x26,0x0f,0xac,0x76,0,4);step();
    CH(word(3,20)==0x4000&&word(2,20)==0xf000);
    reset();cpu.s[X86_DS]=ROM;cpu.r[X86_CX]=32;wr(4,64,0xabcd);
    CODE(0x0f,0xa5,0x06,64,0);fault(X86_MEMORY,ROM,64,2,X86_WRITE);CH(word(4,64)==0xabcd);
    cpu.r[X86_CX]=1;CODE(0x0f,0xad,0x06,64,0);fault(X86_MEMORY,ROM,64,2,X86_WRITE);CH(word(4,64)==0xabcd);
    reset();cap[1]=65;CODE(0x0f,0xac,0x06,64,0,8);fault(X86_MEMORY,DS,64,2,X86_READ);
    CODE(0x0f,0xbc,0x06,64,0);fault(X86_MEMORY,DS,64,2,X86_READ);
    reset();cap[0]=5;cpu.s[X86_DS]=ROM;
    CODE(0x0f,0xba,0x36,0x40,0,3);fault(X86_MEMORY,CS,5,1,X86_EXEC);
    CODE(0x0f,0xa4,0x06,0x40,0,8);fault(X86_MEMORY,CS,5,1,X86_EXEC);
    reset();for(unsigned k=0;k<4;k++){CODE(0x0f,0xba,0xc0+8*k,0x0f);fault(X86_INVALID,0,0,0,X86_EXEC);}
    CODE(0xf0,0x0f,0xab,0x07);fault(X86_UNSUPPORTED,0,0,0,X86_EXEC);
    CODE(0x66,0x0f,0xa4,0xd0,3);fault(X86_UNSUPPORTED,0,0,0,X86_EXEC);
    CODE(0xf3,0x0f,0xbc,0xc2);fault(X86_UNSUPPORTED,0,0,0,X86_EXEC);
    reset();cpu.r[X86_AX]=0xfff1;CODE(0x0f,0xbb,0xc0);step();CH(cpu.r[X86_AX]==0xfff3);
    cpu.r[X86_CX]=0x8001;CODE(0x0f,0xa5,0xc9);step();CH(cpu.r[X86_CX]==3&&(cpu.flags&X86_OF));
    cpu.r[X86_DX]=0x0400;CODE(0x0f,0xbd,0xd2);step();CH(cpu.r[X86_DX]==10);
}
int main(void){
    scans();register_bits();doubles();memory_bits();edges();
    printf("x86plus: %u register vectors (defined results), %u memory bit-string cases, %u transaction faults.\n",
           portable,walk,fault_cases);
    printf("Independent native x86-64: %u register result/flag comparisons, %u memory data/carry comparisons.\n",
           natreg,natmem);
    printf("%u extension assertions passed.\n",checks);
    return 0;
}
