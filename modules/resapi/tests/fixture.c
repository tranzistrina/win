#include "fixture.h"
static void word(uint8_t *p,unsigned v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static void res(uint8_t *p,unsigned at,unsigned n,unsigned id){
    word(p,at);word(p+2,n);word(p+4,0x0040);word(p+6,id);
}
void rf_make(uint8_t *f,uint8_t marker){
    for(unsigned i=0;i<RF_SIZE;++i)f[i]=0;
    f[0]='M';f[1]='Z';f[60]=0x40;uint8_t *h=f+0x40;h[0]='N';h[1]='E';
    h[2]=5;h[3]=1;h[54]=2;word(h+36,0x40);word(h+38,0xc0);
    word(h+4,0xd0);word(h+6,1);
    /* Raw type 10 contains numeric 1, named TIP and zero-length numeric 5.
       Named type KIND contains numeric 3. Resource units are bytes (shift 0). */
    uint8_t *r=f+0x80;word(r+2,0x800a);word(r+4,3);
    res(r+10,0x160,3,0x8001);res(r+22,0x170,4,73);res(r+34,0x178,0,0x8005);
    word(r+46,68);word(r+48,1);res(r+54,0x180,6,0x8003);
    r[68]=4;r[69]='K';r[70]='I';r[71]='N';r[72]='D';
    r[73]=3;r[74]='T';r[75]='I';r[76]='P';
    f[0x100]=3;f[0x101]='A';f[0x102]='P';f[0x103]='P';
    f[0x160]=marker;f[0x161]=0x55;f[0x162]=0x00;
    f[0x170]='t';f[0x171]='e';f[0x172]='s';f[0x173]='t';
    for(unsigned i=0;i<6;++i)f[0x180+i]=(uint8_t)(i+1);
}
