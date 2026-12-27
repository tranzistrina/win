/* Hand-authored format fixture, not built from or copied from any Windows program. */
#include "fixture.h"
#include <string.h>
void nf_word(uint8_t *p,unsigned v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); }
static size_t string(uint8_t *p,const char *s) {
    size_t n=strlen(s); p[0]=(uint8_t)n; memcpy(p+1,s,n); return n+1;
}
static size_t export_name(uint8_t *p,const char *s,unsigned ord) {
    size_t n=string(p,s); nf_word(p+n,ord); return n+2;
}
static void seg(uint8_t *p,unsigned sec,unsigned len,unsigned flags,unsigned mem) {
    nf_word(p,sec); nf_word(p+2,len); nf_word(p+4,flags); nf_word(p+6,mem);
}
static void res(uint8_t *p,unsigned pos,unsigned bytes,unsigned id) {
    nf_word(p,pos); nf_word(p+2,bytes); nf_word(p+4,0x40); nf_word(p+6,id);
}
static void fix(uint8_t *p,unsigned type,unsigned ref,unsigned site,unsigned a,unsigned b) {
    p[0]=(uint8_t)type; p[1]=(uint8_t)ref; nf_word(p+2,site); nf_word(p+4,a); nf_word(p+6,b);
}
void nf_make(uint8_t img[NF_SIZE]) {
    uint8_t *h=img+NF_H,*rs=img+NF_RT,*ent=img+NF_ET,*c=img+NF_CODE,*f=img+NF_FIX;
    memset(img,0,NF_SIZE); img[0]='M'; img[1]='Z'; nf_word(img+60,NF_H);
    h[0]='N'; h[1]='E'; h[2]=5; h[3]=1; h[54]=2;
    nf_word(h+4,NF_ET-NF_H); nf_word(h+6,21); nf_word(h+12,1);
    nf_word(h+14,2); nf_word(h+16,8); nf_word(h+18,16);
    nf_word(h+22,1); nf_word(h+26,2); nf_word(h+28,3); nf_word(h+30,2);
    nf_word(h+34,NF_ST-NF_H); nf_word(h+36,NF_RT-NF_H); nf_word(h+38,NF_RN-NF_H);
    nf_word(h+40,NF_MT-NF_H); nf_word(h+42,NF_IT-NF_H);
    nf_word(h+44,NF_NR); nf_word(h+48,1); nf_word(h+50,4); nf_word(h+62,0x030a);
    seg(img+NF_ST,0x20,64,0x0100,64); seg(img+NF_ST+8,0x28,16,1,64);
    seg(img+NF_ST+16,0,0,1,64);
    nf_word(rs+2,0x800a); nf_word(rs+4,2);
    res(rs+10,0x300,2,0x8001); res(rs+22,0x304,4,61);
    nf_word(rs+34,56); nf_word(rs+36,1); res(rs+42,0x30c,5,0x8003);
    (void)string(rs+56,"kind"); (void)string(rs+61,"tip");
    uint8_t *p=img+NF_RN; p+=export_name(p,"APP",0); (void)export_name(p,"start",1);
    p=img+NF_NR; p+=export_name(p,"Description",0); p+=export_name(p,"moving",3);
    nf_word(h+32,(unsigned)(p+1-(img+NF_NR)));
    nf_word(img+NF_MT,1); nf_word(img+NF_MT+2,8);
    (void)string(img+NF_IT+1,"KERNEL"); (void)string(img+NF_IT+8,"USER");
    (void)string(img+NF_IT+13,"Ping");
    uint8_t entries[]={1,1,1,0,0, 1,0, 1,255,1,0xcd,0x3f,2,12,0, 1,254,1,0x34,0x12, 0};
    memcpy(ent,entries,sizeof entries);
    /* CALL FAR KERNEL.3; MOV [0],AX; HLT: nine original instruction bytes.
       The unused bytes exercise fixups; HLT is just the harness stop condition. */
    c[0]=0x9a; nf_word(c+1,0xffff); c[5]=0xa3; c[8]=0xf4;
    nf_word(c+12,16); nf_word(c+16,0xffff); nf_word(c+22,0xffff);
    nf_word(c+28,9); nf_word(c+34,0xffff); c[42]=7; nf_word(c+46,0xffff);
    nf_word(f-2,7);
    fix(f,3,1,1,1,3);         fix(f+8,2,0,12,2,0);   fix(f+16,3,0,22,255,3);
    fix(f+24,5,4,28,1,4);     fix(f+32,3,2,34,2,13); fix(f+40,0,4,42,1,3);
    fix(f+48,5,0,46,1,10);
    memcpy(img+NF_DATA,"0123456789ABCDEF",16);
    memcpy(img+0x300,"ok",2); memcpy(img+0x304,"test",4); memcpy(img+0x30c,"rocks",5);
}
#ifdef NF_EMIT_MAIN
#include <stdio.h>
int main(int argc,char **argv) {
    uint8_t image[NF_SIZE]; nf_make(image); if (argc!=2) return 2;
    FILE *f=fopen(argv[1],"wb"); if (!f) return 1;
    int bad=fwrite(image,1,sizeof image,f)!=sizeof image;
    return fclose(f)||bad;
}
#endif
