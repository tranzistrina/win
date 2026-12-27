#include "../x86.h"
#ifdef X86_TEST_FREESTANDING
#include "aarch64_semihost/minic.h"
#else
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#endif

static unsigned long checks;
#define CHECK(v) do { ++checks; if(!(v)) {fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#v);exit(1);} } while(0)
enum { CODE=0x18, DATA=0x20, STACK=0x28, EXTRA=0x30, OTHER=0x38, ROM=0x40 };
static uint8_t bank[6][65536];
static unsigned cap[6], calls, ints, lastvec;
static x86_cpu c;
static x86_fault f;
static x86_bus bus;
static uint8_t *map_(void *u,uint16_t s,uint16_t o,uint32_t n,x86_access a) {
    unsigned i;
    (void)u; ++calls;
    if(s<CODE || s>ROM || (s&7u)) return NULL;
    i=(s-CODE)/8u;
    if(!n || (uint32_t)o+n>cap[i]) return NULL;
    if(a==X86_EXEC && i!=0 && i!=4) return NULL;
    if(a==X86_WRITE && (i==0 || i>=4)) return NULL;
    return bank[i]+o;
}
static x86_result intr(void *u,x86_cpu *p,uint8_t v) {
    (void)u; ++ints; lastvec=v;
    if(v==0xfd) { p->r[X86_AX]=0xbad; return X86_INTERRUPT; }
    if(v==0xf1) { p->r[X86_AX]=(uint16_t)(p->r[X86_AX]+10u); return X86_OK; }
    return v==0xfe ? X86_STOP : X86_INTERRUPT;
}
static void init(void) {
    unsigned i; for(i=0;i<6;i++) cap[i]=65536;
    memset(bank,0,sizeof(bank)); calls=ints=lastvec=0;
    x86_reset(&c); c.s[X86_CS]=CODE;c.s[X86_DS]=DATA;c.s[X86_SS]=STACK;c.s[X86_ES]=EXTRA;
    c.r[X86_SP]=0x200;
    bus.opaque=0;bus.map=map_;bus.interrupt=intr;bus.fault=&f;
}
static void code(const uint8_t *p,size_t n) { memcpy(bank[0],p,n); c.ip=0; }
#define CODEBYTES(...) do { const uint8_t v_[]={__VA_ARGS__}; code(v_,sizeof v_); }while(0)
static uint16_t at(unsigned i,unsigned off) { return (uint16_t)(bank[i][off]|(bank[i][off+1]<<8)); }
static void wr(unsigned i,unsigned off,uint16_t v) { bank[i][off]=(uint8_t)v;bank[i][off+1]=(uint8_t)(v>>8); }
static void step(void) { x86_result z=x86_step(&c,&bus); if(z!=X86_OK) fprintf(stderr,"at %04x:%04x op %02x: %s\n",f.cs,f.ip,f.opcode,x86_result_name(z)); CHECK(z==X86_OK); }
static void bad(x86_result want) {
    x86_cpu old=c; CHECK(x86_step(&c,&bus)==want);CHECK(!memcmp(&c,&old,sizeof c));
}
static void core(void) {
    static const uint8_t gate[]={0x55,0x89,0xe5,0x8b,0x46,0x06,0x05,7,0,0x5d,0xca,2,0};
    uint32_t n;
    init(); memcpy(bank[4],gate,sizeof gate); c.r[X86_BP]=0x1234;
    CODEBYTES(0xb8,3,0,0x50,0x9a,0,0,OTHER,0,0xa3,0x10,0,0xcd,0xfe);
    CHECK(x86_run(&c,&bus,100,&n)==X86_STOP && n==11);
    CHECK(c.r[X86_AX]==10 && at(1,16)==10 && c.s[X86_CS]==CODE && c.ip==14);
    CHECK(c.r[X86_BP]==0x1234 && c.r[X86_SP]==0x200 && ints==1 && lastvec==0xfe);
    /* Import trampoline: indirect FAR CALL [DS:20], INT, RETF 0. */
    init(); wr(1,20,7); wr(1,22,OTHER);
    bank[4][7]=0xcd;bank[4][8]=0xf1;bank[4][9]=0xcb;
    CODEBYTES(0xff,0x1e,20,0,0xcd,0xfe);
    CHECK(x86_run(&c,&bus,100,&n)==X86_STOP && n==4 && ints==2);
    CHECK(c.r[X86_AX]==10 && c.r[X86_SP]==0x200 && c.ip==6);
    init(); CODEBYTES(0xe8,2,0,0xcd,0xfe,0xb8,0x44,0x55,0xc3);
    CHECK(x86_run(&c,&bus,5,&n)==X86_STOP && c.r[X86_AX]==0x5544 && n==4);
    init(); CODEBYTES(0x55,0x89,0xe5,0x83,0xec,8,0xc9,0xcd,0xfe);
    c.r[X86_BP]=0x8888; CHECK(x86_run(&c,&bus,10,&n)==X86_STOP && n==5);
    CHECK(c.r[X86_BP]==0x8888 && c.r[X86_SP]==0x200);
    init(); CODEBYTES(0xc8,0x10,0,3,0xc9,0xcd,0xfe);
    c.r[X86_BP]=0x180;wr(2,0x17e,0x1234);wr(2,0x17c,0x5678);
    step(); CHECK(c.r[X86_BP]==0x1fe && c.r[X86_SP]==0x1e8);
    CHECK(at(2,0x1fe)==0x180 && at(2,0x1fc)==0x1234 && at(2,0x1fa)==0x5678 && at(2,0x1f8)==0x1fe);
    step(); CHECK(c.r[X86_BP]==0x180 && c.r[X86_SP]==0x200);
    init(); CODEBYTES(0x60,0x61); { unsigned i; x86_cpu old;
        for(i=0;i<8;i++) if(i!=X86_SP)c.r[i]=(uint16_t)(i*11u+1000u);
        old=c;step();CHECK(c.r[X86_SP]==0x1f0 && at(2,0x1f6)==0x200);
        for(i=0;i<8;i++) if(i!=X86_SP)c.r[i]=0;
        step();CHECK(!memcmp(old.r,c.r,sizeof c.r));
    }
}
static int parity(unsigned a) {
    unsigned i,n=0; for(i=0;i<8;i++) n+=(a>>i)&1u;
    return !(n&1u);
}
static unsigned long alu_cases;
static void checkalu(unsigned op,unsigned w,unsigned a,unsigned b,unsigned carry) {
    unsigned bits=8*w, mask=(1u<<bits)-1,sign=1u<<(bits-1),lo=0,ef=0;
    int sa=(a&sign)?(int)a-(int)(mask+1):(int)a, sb=(b&sign)?(int)b-(int)(mask+1):(int)b, math=0;
    int logic=(op==1||op==4||op==6), add=(op==0||op==2);
    unsigned cin=(op==2||op==3)?carry:0u;
    uint16_t prior=(uint16_t)(0x2u|X86_IF|X86_DF|X86_AF|(carry?X86_CF:0u));
    unsigned fm=X86_CF|X86_SF|X86_ZF|X86_PF|X86_OF|(!logic?X86_AF:0u);
    c.ip=0;c.flags=prior;c.r[X86_AX]=(uint16_t)(w==1 ? (a|0xa500u) : a);
    bank[0][0]=(uint8_t)(op*8u+4u+w-1u);bank[0][1]=(uint8_t)b;bank[0][2]=(uint8_t)(b>>8);
    if(logic) lo=op==1?a|b:op==4?a&b:a^b;
    else if(add) {
        math=sa+sb+(int)cin; lo=(a+b+cin)&mask;
        if(a+b+cin>mask)ef|=X86_CF;
        if((a&15)+(b&15)+cin>15)ef|=X86_AF;
    } else {
        math=sa-sb-(int)cin;lo=(a-b-cin)&mask;
        if(a<b+cin)ef|=X86_CF;
        if((a&15)<(b&15)+cin)ef|=X86_AF;
    }
    if(!logic&&(math< -(int)sign || math>= (int)sign))ef|=X86_OF;
    if(!lo)ef|=X86_ZF;
    if(lo&sign)ef|=X86_SF;
    if(parity(lo))ef|=X86_PF;
    CHECK(x86_step(&c,&bus)==X86_OK);
    if((c.flags&fm)!=ef)fprintf(stderr,"ALU op=%u w=%u a=%x b=%x cy=%u flags=%x expected=%x\n",op,w,a,b,carry,c.flags&fm,ef);
    CHECK((c.flags&fm)==ef);
    CHECK(c.r[X86_AX]==(uint16_t)((op==7?a:lo)|(w==1?0xa500:0)));
    CHECK(c.ip==1+w && (c.flags&(X86_DF|X86_IF|2u))==(X86_DF|X86_IF|2u));++alu_cases;
}
static uint32_t rnd=0x31415926u;
static uint16_t rand16(void) { rnd=rnd*1664525u+1013904223u;return (uint16_t)(rnd>>16); }
static void arithmetic(void) {
    unsigned op,a,b,cy,i,j;
    const unsigned edge[]={0,1,7,15,16,127,128,255,256,0x7ffe,0x7fff,0x8000,0x8001,0xfffe,0xffff};
    init();
    for(op=0;op<8;op++) {
        for(a=0;a<256;a++)for(b=0;b<256;b++) {
            checkalu(op,1,a,b,(a^b)&1u);
            if(op==2 || op==3) checkalu(op,1,a,b,((a^b)&1u)^1u);
        }
        for(i=0;i<sizeof(edge)/sizeof(edge[0]);i++)for(j=0;j<sizeof(edge)/sizeof(edge[0]);j++)
            for(cy=0;cy<2;cy++)checkalu(op,2,edge[i],edge[j],cy);
        for(i=0;i<4096;i++) { a=rand16(); b=rand16();checkalu(op,2,a,b,i&1u); }
    }
    init();CODEBYTES(0x40,0x48,0xb4,0xab,0xb0,0xcd,0x84,0xc0);
    c.r[X86_AX]=0x7fff;c.flags|=X86_CF;step();CHECK(c.r[X86_AX]==0x8000 && (c.flags&(X86_CF|X86_OF))==(X86_CF|X86_OF));
    step();CHECK(c.r[X86_AX]==0x7fff && (c.flags&(X86_CF|X86_OF))==(X86_CF|X86_OF));
    step();step();CHECK(c.r[X86_AX]==0xabcd);step();CHECK(!(c.flags&X86_CF) && (c.flags&X86_SF));
}
static int condref(unsigned code_,unsigned of,unsigned cf,unsigned zf,unsigned sf,unsigned pf) {
    unsigned vals[16]={of,!of,cf,!cf,zf,!zf,cf||zf,!(cf||zf),sf,!sf,pf,!pf,sf!=of,sf==of,zf||(sf!=of),!zf&&(sf==of)};
    return (int)vals[code_];
}
static void branches(void) {
    unsigned op,k,big;uint32_t n;
    init();
    for(op=0;op<16;op++)for(k=0;k<32;k++)for(big=0;big<2;big++){
        unsigned of=k&1u,cf=(k>>1)&1u,zf=(k>>2)&1u,sf=(k>>3)&1u,pf=(k>>4)&1u;
        int take=condref(op,of,cf,zf,sf,pf);
        c.flags=(uint16_t)(2|of*X86_OF|cf*X86_CF|zf*X86_ZF|sf*X86_SF|pf*X86_PF);
        if(big) {bank[0][0]=15;bank[0][1]=(uint8_t)(128+op);bank[0][2]=4;bank[0][3]=0;}
        else {bank[0][0]=(uint8_t)(112+op);bank[0][1]=4;}
        c.ip=0;step();CHECK(c.ip==(unsigned)(big?4:2)+(take?4u:0u));
    }
    init();CODEBYTES(0xb9,3,0,0x40,0xe2,0xfd,0xe3,2,0x48,0x48,0xcd,0xfe);
    CHECK(x86_run(&c,&bus,20,&n)==X86_STOP && c.r[X86_AX]==3 && c.r[X86_CX]==0 && n==9);
    init();CODEBYTES(0xeb,0xfe);CHECK(x86_run(&c,&bus,100,&n)==X86_BUDGET && n==100 && c.ip==0);
}
static void address_(void) {
    unsigned mod,r,p,i,off,which;uint16_t initial[8];
    const unsigned bases[8]={0x3010,0x2fe0,0x4110,0x40e0,0x10,0xffe0,0x4100,0x3000};
    init(); c.r[X86_BX]=0x3000;c.r[X86_SI]=0x10;c.r[X86_DI]=0xffe0;c.r[X86_BP]=0x4100;
    for(mod=0;mod<3;mod++)for(r=0;r<8;r++)for(p=0;p<5;p++) {
        const unsigned pref[5]={0,0x26,0x2e,0x36,0x3e};
        i=0;if(p)bank[0][i++]=(uint8_t)pref[p];bank[0][i++]=0x8b;bank[0][i++]=(uint8_t)(mod*64+r);
        off=bases[r];which=(r==2||r==3||(mod&&r==6))?2:1;
        if(!mod && r==6){off=0x5000;bank[0][i++]=0;bank[0][i++]=0x50;}
        if(mod==1){off=(off-48u)&0xffffu;bank[0][i++]=0xd0;}
        if(mod==2){off=(off+0x100u)&0xffffu;bank[0][i++]=0;bank[0][i++]=1;}
        if(p) {const unsigned s[5]={0,3,0,2,1};which=s[p];}
        wr(which,off,0xef42);c.ip=0;step();
        CHECK(c.r[X86_AX]==0xef42 && c.ip==i);wr(which,off,0);
    }
    for(r=0;r<8;r++) for(p=0;p<8;p++) {
        for(i=0;i<8;i++) c.r[i]=initial[i]=(uint16_t)(0x1000+i*0x103);
        CODEBYTES(0x8a,(uint8_t)(0xc0+8*p+r)); step();
        off=(initial[r&3]>>((r&4)?8:0))&255u;
        CHECK(c.r[p&3]==(uint16_t)((initial[p&3]&(p&4?0x00ff:0xff00))|(off<<((p&4)?8:0))));
    }
    init();CODEBYTES(0xc5,0x1e,0x22,0,0xc4,0x36,0x22,0);
    wr(1,0x22,0x3210);wr(1,0x24,EXTRA);wr(3,0x22,0x4321);wr(3,0x24,STACK);
    step();CHECK(c.r[X86_BX]==0x3210 && c.s[X86_DS]==EXTRA);
    step();CHECK(c.r[X86_SI]==0x4321 && c.s[X86_ES]==STACK);
    init();CODEBYTES(0x8d,0x42,0xd1);c.r[X86_BP]=0x20;c.r[X86_SI]=0x20;c.s[X86_SS]=0;
    step();CHECK(c.r[X86_AX]==0x11); /* LEA uses no segment memory access */
}
static void stringtests(void) {
    uint32_t n=77;
    init(); CODEBYTES(0xf3,0xa4,0xcd,0xfe);memcpy(bank[1]+42,"abcde",5);
    c.r[X86_SI]=42;c.r[X86_DI]=100;c.r[X86_CX]=5;
    CHECK(x86_run(&c,&bus,0,&n)==X86_BUDGET && n==0 && calls==0);
    CHECK(x86_run(&c,&bus,2,&n)==X86_BUDGET && n==2 && c.ip==0 && c.r[X86_CX]==3 && c.r[X86_DI]==102);
    CHECK(!memcmp(bank[3]+100,"ab",2) && !bank[3][102]);
    cap[3]=103;
    CHECK(x86_run(&c,&bus,9,&n)==X86_MEMORY && n==1 && c.ip==0 && c.r[X86_CX]==2 && f.selector==EXTRA);
    CHECK(f.offset==103 && f.access==X86_WRITE && !memcmp(bank[3]+100,"abc",3));
    cap[3]=65536;CHECK(x86_run(&c,&bus,8,&n)==X86_STOP && n==3 && !memcmp(bank[3]+100,"abcde",5));
    init();CODEBYTES(0xfd,0xf3,0xa5);c.r[X86_SI]=2;c.r[X86_DI]=10;c.r[X86_CX]=2;
    wr(1,0,0xabcd);wr(1,2,0x1234);CHECK(x86_run(&c,&bus,3,&n)==X86_BUDGET);
    CHECK(c.ip==3 && c.r[X86_SI]==0xfffe && c.r[X86_DI]==6 && at(3,10)==0x1234 && at(3,8)==0xabcd);
    init();CODEBYTES(0xf2,0xae);memcpy(bank[3],"ABCC",4);c.r[X86_CX]=4;c.r[X86_AX]='C';
    CHECK(x86_run(&c,&bus,3,&n)==X86_BUDGET && c.ip==2 && c.r[X86_DI]==3 && c.r[X86_CX]==1 && (c.flags&X86_ZF));
    init();CODEBYTES(0xf3,0xa6);memcpy(bank[1],"ABC",3);memcpy(bank[3],"ADE",3);c.r[X86_CX]=3;
    CHECK(x86_run(&c,&bus,2,&n)==X86_BUDGET && c.ip==2 && c.r[X86_CX]==1 && !(c.flags&X86_ZF));
    init();CODEBYTES(0xf3,0xab);c.r[X86_CX]=0;c.s[X86_ES]=0;step();CHECK(c.ip==2 && c.r[X86_DI]==0 && calls==2);
    init();CODEBYTES(0x36,0xad,0xab);wr(2,0,0xa1b2);step();step();
    CHECK(c.r[X86_AX]==0xa1b2 && at(3,0)==0xa1b2 && c.r[X86_SI]==2 && c.r[X86_DI]==2);
}
static void muldiv(void) {
    init();CODEBYTES(0xf6,0xe3,0xf6,0xf3);c.r[X86_AX]=200;c.r[X86_BX]=3;
    step();CHECK(c.r[X86_AX]==600 && (c.flags&(X86_CF|X86_OF))==(X86_CF|X86_OF));
    step();CHECK(c.r[X86_AX]==200);
    init();CODEBYTES(0xf7,0xeb,0xf7,0xfb);c.r[X86_AX]=0xff9c;c.r[X86_BX]=7;
    step();CHECK(c.r[X86_AX]==(uint16_t)-700 && c.r[X86_DX]==65535 && !(c.flags&(X86_CF|X86_OF)));
    step();CHECK(c.r[X86_AX]==(uint16_t)-100 && c.r[X86_DX]==0);
    init();CODEBYTES(0xf7,0xfb);c.r[X86_AX]=0;c.r[X86_DX]=0x8000;c.r[X86_BX]=0xffff;
    bad(X86_DIVIDE);c.r[X86_DX]=0;c.r[X86_BX]=0;bad(X86_DIVIDE);
    init();CODEBYTES(0xf7,0xf3);c.r[X86_DX]=2;c.r[X86_BX]=2;bad(X86_DIVIDE);
    c.r[X86_DX]=1;c.r[X86_AX]=1;step();CHECK(c.r[X86_AX]==32768 && c.r[X86_DX]==1);
    init();CODEBYTES(0x6b,0xc3,0xf6,0x0f,0xaf,0xc3);c.r[X86_BX]=500;
    step();CHECK(c.r[X86_AX]==(uint16_t)-5000 && !(c.flags&X86_OF));
    step();CHECK(c.r[X86_AX]==(uint16_t)-2500000 && (c.flags&X86_OF));
    init();CODEBYTES(0xf7,0xdb,0xf7,0xd3);c.r[X86_BX]=0x8000;
    step();CHECK(c.r[X86_BX]==0x8000 && (c.flags&X86_CF) && (c.flags&X86_OF));step();CHECK(c.r[X86_BX]==0x7fff);
}
static void failures(void) {
    uint32_t n;
    init();CODEBYTES(0xb8,1,2);cap[0]=2;bad(X86_MEMORY);CHECK(f.ip==0&&f.access==X86_EXEC&&f.offset==2);
    cap[0]=65536;bank[0][65535]=0x90;c.ip=65535;step();CHECK(c.ip==0);
    bank[0][65535]=0xb8;c.ip=65535;bad(X86_MEMORY);
    init();CODEBYTES(0xa3,0xff,0xff);c.r[X86_AX]=0xffff;bank[1][65535]=0x8e;
    bad(X86_MEMORY);CHECK(f.offset==0xffff && f.width==2 && f.access==X86_WRITE && bank[1][65535]==0x8e && bank[1][0]==0);
    init();CODEBYTES(0x9a,4,0,OTHER,0);c.r[X86_SP]=2;cap[2]=16;wr(2,0,0xbeef);
    bad(X86_MEMORY);CHECK(at(2,0)==0xbeef && f.selector==STACK && f.access==X86_WRITE);
    init();CODEBYTES(0x9a,4,0,ROM,0);wr(2,0x1fc,0xabcd);wr(2,0x1fe,0x1234);
    bad(X86_MEMORY);CHECK(at(2,0x1fc)==0xabcd && at(2,0x1fe)==0x1234 && f.selector==ROM && f.access==X86_EXEC);
    init();CODEBYTES(0xff,0x2e,0xfe,0xff);bad(X86_MEMORY);CHECK(f.width==4&&f.offset==0xfffe);
    init();CODEBYTES(0x83,0x06,0x10,0x00,0x01);c.s[X86_DS]=ROM;bank[5][16]=0xff;
    bad(X86_MEMORY);CHECK(f.access==X86_WRITE && bank[5][16]==0xff);
    init();CODEBYTES(0x26,0xa2,0,0);c.s[X86_ES]=CODE;bad(X86_MEMORY);
    init();CODEBYTES(0x60);c.r[X86_SP]=8;cap[2]=8;memset(bank[2],0xcc,8);bad(X86_MEMORY);
    CHECK(at(2,0)==0xcccc && at(2,2)==0xcccc && at(2,4)==0xcccc && at(2,6)==0xcccc);
    init();CODEBYTES(0xcd,0xfd);bad(X86_INTERRUPT);CHECK(ints==1 && f.vector==0xfd);
    bus.interrupt=NULL;bad(X86_INTERRUPT);CHECK(ints==1);
    CHECK(x86_run(&c,&bus,2,&n)==X86_INTERRUPT && n==0);
    init();CODEBYTES(0xf4);bad(X86_PRIVILEGED);CODEBYTES(0xef);bad(X86_PRIVILEGED);
    CODEBYTES(0x66,0xb8,0,0,0,0);bad(X86_UNSUPPORTED);CODEBYTES(0x8d,0xc0);bad(X86_INVALID);
    CODEBYTES(0xc7,0xc8,0,0);bad(X86_INVALID);CODEBYTES(0x8e,0xc8);bad(X86_INVALID);
    CODEBYTES(0xff,0xdb);bad(X86_INVALID);CODEBYTES(0xf3,0x40);bad(X86_UNSUPPORTED);
    init();memset(bank[0],0x26,15);bank[0][15]=0x90;bad(X86_INVALID);
    bank[0][14]=0x90;step();CHECK(c.ip==15);
    init();bus.map=NULL;CHECK(x86_run(&c,&bus,0,&n)==X86_ARGUMENT && n==0);
}
#ifdef X86_NATIVE_ORACLE
extern uint32_t x86_native_shift(unsigned kind,unsigned val,unsigned count,unsigned carry);
static unsigned long native_cases;
static void shiftdiff(void) {
    unsigned sub,w,cy,cnt,j,i,kind,mask,defined;uint16_t input;
    static const unsigned samples[]={0,1,2,0x80,0xff,0x100,0x5555,0x8000,0x8001,0xfd7e,0xffff};
    init();
    for(sub=0;sub<8;sub++)if(sub!=6)for(w=1;w<=2;w++)for(cy=0;cy<2;cy++)
      for(cnt=1;cnt<=31;cnt++)for(j=0;j<sizeof(samples)/sizeof(samples[0]);j++){
        uint32_t ref;
        kind=2*sub+(w-1);mask=w==1?255u:65535u;input=(uint16_t)samples[j];
        ref=x86_native_shift(kind,input,cnt,cy);
        if(w==1)CHECK((ref&0xff00u)==(input&0xff00u));
        c.ip=0;c.r[X86_AX]=input;c.flags=(uint16_t)(2u|(cy?X86_CF:0u));
        bank[0][0]=(uint8_t)(0xc0+w-1);bank[0][1]=(uint8_t)(0xc0+8*sub);bank[0][2]=(uint8_t)cnt;
        step();
        defined=0;
        if(sub<4){defined|=X86_CF;}
        else {
            defined|=X86_SF|X86_ZF|X86_PF;
            if(cnt<8*w || sub==7)defined|=X86_CF;
        }
        if(cnt==1)defined|=X86_OF;
        i=c.flags&defined;
        if((c.r[X86_AX]&mask)!=(ref&mask) || i!=((ref>>16)&defined))
          fprintf(stderr,"native shift %u w%u %x count %u carry %u result %x/%x flags %x/%x\n",sub,w,input,cnt,cy,c.r[X86_AX],ref&mask,i,(ref>>16)&defined);
        CHECK(c.r[X86_AX]==(ref&65535u));CHECK(i==((ref>>16)&defined));++native_cases;
    }
}
#endif

/* Exercise all 256 primary opcode values repeatedly with random ModR/M,
   operands, state & short segments. This checks transactional error semantics,
   not architectural correctness of random successfully decoded instructions. */
static void bounded_inputs(void) {
    unsigned i,j,k,valid=0,rejected=0;
    uint8_t before[6][80];
    init();
    for(i=0;i<32768;i++) {
        x86_cpu old;
        x86_result st;
        for(k=0;k<6;k++) {
            cap[k]=32u+(rand16()%32u);
            for(j=0;j<80;j++) bank[k][j]=(uint8_t)rand16();
        }
        for(k=0;k<8;k++) c.r[k]=(uint16_t)((i&1)?(rand16()&63u):rand16());
        c.r[X86_SP]=(uint16_t)(rand16()&63u);
        c.s[X86_CS]=CODE;c.s[X86_SS]=STACK;c.s[X86_DS]=DATA;c.s[X86_ES]=EXTRA;
        c.ip=0;c.flags=(uint16_t)((rand16()&0xcd5u)|2u);
        bank[0][0]=(uint8_t)i;
        if(i&1024u) { bank[0][0]=(uint8_t)((i&2048u)?0xf3:0x36);bank[0][1]=(uint8_t)i; }
        old=c;for(k=0;k<6;k++)memcpy(before[k],bank[k],80);
        st=x86_step(&c,&bus);
        CHECK(st>=X86_OK && st<=X86_ARGUMENT && st!=X86_BUDGET);
        if(st!=X86_OK && st!=X86_STOP) {
            ++rejected;CHECK(!memcmp(&c,&old,sizeof c));
            for(k=0;k<6;k++)CHECK(!memcmp(bank[k],before[k],80));
        } else {
            ++valid;
            for(k=0;k<6;k++) {
                j=(k==0||k>=4)?0:cap[k];
                CHECK(!memcmp(bank[k]+j,before[k]+j,80-j));
            }
        }
    }
    CHECK(valid>1000 && rejected>1000);
    printf("bounded generated inputs: %u completed, %u declined without mutation\n",valid,rejected);
}

int main(void) {
    core();arithmetic();branches();address_();stringtests();muldiv();failures();bounded_inputs();
#ifdef X86_NATIVE_ORACLE
    shiftdiff();printf("hardware shift/rotate oracle: %lu cases\n",native_cases);
#endif
    printf("portable ALU oracle: %lu cases; all %lu assertions passed\n",alu_cases,checks);
    return 0;
}
