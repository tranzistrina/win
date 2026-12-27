#include "../win16.h"
/* The following deterministic guest frame sequence is run by native AArch64 code.
 * This is a unit harness, not a UEFI boot or an emulated original Windows app. */
static w16_vm vm;
static uint8_t pool[256],ssbuf[64],csbuf[32],dsbuf[128];
static void word(uint8_t *p,uint16_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static void sf(uint16_t cs,uint16_t ip){word(ssbuf+8,ip);word(ssbuf+10,cs);}
int w16_arm_probe(void){
    if(w16_init(&vm,pool,sizeof pool)!=W16_OK)return 1;
    if(w16_seg_bind_at(&vm,0x1020,csbuf,sizeof csbuf,5)!=W16_OK)return 2;
    if(w16_seg_bind_at(&vm,0x1028,ssbuf,sizeof ssbuf,3)!=W16_OK)return 3;
    if(w16_seg_bind_at(&vm,0x1030,dsbuf,sizeof dsbuf,3)!=W16_OK)return 4;
    w16_regs r={.ss=0x1028,.sp=8,.ds=0x1030};sf(0x1020,1);
    word(ssbuf+12,32);word(ssbuf+14,0);word(ssbuf+16,2);
    if(w16_dispatch_ord(&vm,&r,vm.kernel,15)!=W16_OK||!r.ax||r.cs!=0x1020||r.ip!=1||r.sp!=18)return 5;
    uint16_t h=r.ax;r.sp=8;sf(0x1020,2);word(ssbuf+12,h);
    if(w16_dispatch_name(&vm,&r,vm.kernel,"GlobalLock")!=W16_OK||r.ax||!r.dx)return 6;
    w16_far p=w16_ptr(r.dx,r.ax);
    if(w16_mem_write(&vm,p,"arm",4)!=W16_OK)return 7;
    r.sp=8;sf(0x1020,3);word(ssbuf+12,w16_off(p));word(ssbuf+14,w16_sel(p));
    if(w16_dispatch_ord(&vm,&r,vm.kernel,90)!=W16_OK||r.ax!=3||r.sp!=16)return 8;
    if(w16_global_free(&vm,h)!=0||w16_mem_check(&vm,p,1,1)!=W16_E_SELECTOR)return 9;
    if(w16_seg_unbind(&vm,0x1030)!=W16_OK||w16_seg_bind_at(&vm,0x1030,dsbuf,sizeof dsbuf,3)!=W16_E_DUPLICATE)return 10;
    return 0;
}
