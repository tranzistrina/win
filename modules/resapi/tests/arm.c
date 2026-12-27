#include "../resapi.h"
#include "fixture.h"
static w16_vm v;
static resapi r;
static ne_image im;
static uint8_t f[RF_SIZE],pool[16],heap[32],ssb[32],csb[32];
static void word(unsigned p,uint16_t x){ssb[p]=(uint8_t)x;ssb[p+1]=(uint8_t)(x>>8);}
static void start(w16_regs *g){word(0,1);word(2,0x1028);g->sp=0;g->ss=0x1020;}
int res_arm_probe(void){
    if(w16_init(&v,heap,sizeof heap)!=W16_OK||res_init(&r,&v,pool,sizeof pool)!=W16_OK)return 1;
    rf_make(f,0x31);if(ne_parse(&im,f,sizeof f,0)!=NE_OK)return 2;
    uint16_t m=w16_module_add(&v,"APP");if(!m||res_register(&r,m,&im)!=W16_OK||res_install(&r)!=W16_OK)return 3;
    if(w16_seg_bind_at(&v,0x1020,ssb,sizeof ssb,3)!=W16_OK||w16_seg_bind_at(&v,0x1028,csb,sizeof csb,5)!=W16_OK)return 4;
    w16_regs g={0};start(&g);word(4,10);word(6,0);word(8,1);word(10,0);word(12,m);
    if(w16_dispatch_ord(&v,&g,v.kernel,60)!=W16_OK||!g.ax||g.sp!=14)return 5;
    uint16_t h=g.ax;start(&g);word(4,h);word(6,m);
    if(w16_dispatch_ord(&v,&g,v.kernel,65)!=W16_OK||g.ax!=3||g.dx)return 6;
    start(&g);word(4,h);word(6,m);
    if(w16_dispatch_ord(&v,&g,v.kernel,61)!=W16_OK||!g.ax)return 7;
    uint16_t d=g.ax;start(&g);word(4,d);
    if(w16_dispatch_ord(&v,&g,v.kernel,62)!=W16_OK||!g.dx||g.ax)return 8;
    w16_far p=w16_ptr(g.dx,g.ax);uint8_t b[3];
    if(w16_mem_read(&v,p,b,3)!=W16_OK||b[0]!=0x31||b[1]!=0x55||b[2])return 9;
    if(w16_mem_write(&v,p,b,1)!=W16_E_ACCESS)return 10;
    start(&g);word(4,d);
    if(w16_dispatch_ord(&v,&g,v.kernel,63)!=W16_OK||g.ax||w16_mem_check(&v,p,1,1)!=W16_E_SELECTOR)return 11;
    if(res_unregister(&r,m)!=W16_OK||res_uninstall(&r)!=W16_OK)return 12;
    return 0;
}
