#include "../resapi.h"
#include "fixture.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static w16_vm vm;
static resapi r;
static ne_image im,im2;
static uint8_t file[RF_SIZE],file2[RF_SIZE],arena[32],pool[16],code[32],stack[64],dg[65536];
static w16_handle m,m2,t,inst,ds,ss,cs;
static unsigned long count;
#define C(x) do{++count;if(!(x)){fprintf(stderr,"%s:%d: %s (%s)\n",__FILE__,__LINE__,#x,w16_error_name(res_error(&r)));exit(1);}}while(0)
static void fresh(uint32_t n){
    C(w16_init(&vm,arena,sizeof arena)==W16_OK);
    C(res_init(&r,&vm,pool,n)==W16_OK);
    C(res_install(&r)==W16_OK);
    C(res_install(&r)==W16_E_DUPLICATE);
    m=w16_module_add(&vm,"APP");m2=w16_module_add(&vm,"OTHER");C(m&&m2);
    rf_make(file,0xa0);rf_make(file2,0xb0);
    ne_error e;C(ne_parse(&im,file,sizeof file,&e)==NE_OK);C(ne_parse(&im2,file2,sizeof file2,&e)==NE_OK);
    C(im.resource_count==4);C(res_register(&r,m,&im)==W16_OK);C(res_register(&r,m2,&im2)==W16_OK);
    memset(dg,0,sizeof dg);ds=w16_seg_bind(&vm,dg,sizeof dg,3);
    ss=w16_seg_bind(&vm,stack,sizeof stack,3);cs=w16_seg_bind(&vm,code,sizeof code,5);C(ds&&ss&&cs);
    inst=w16_instance_add(&vm,m,ds);t=w16_task_add(&vm,inst);C(t&&inst);
    C(w16_task_switch(&vm,t)==W16_OK);
}
static void word(unsigned p,uint16_t x){stack[p]=(uint8_t)x;stack[p+1]=(uint8_t)(x>>8);}
static void dword(unsigned p,uint32_t x){word(p,(uint16_t)x);word(p+2,(uint16_t)(x>>16));}
static w16_regs frame(void){word(8,3);word(10,cs);return (w16_regs){.ax=0xabcd,.dx=0xcdef,.ss=ss,.sp=8,.cs=0xbeef,.ip=0x4567,.ds=ds};}
static uint16_t guest_find(w16_handle mod,w16_far n,w16_far type){
    w16_regs g=frame();dword(12,type);dword(16,n);word(20,mod);
    C(w16_dispatch_ord(&vm,&g,vm.kernel,60)==W16_OK);C(g.sp==22&&g.cs==cs&&g.ip==3&&g.dx==0xcdef);
    return g.ax;
}
static uint16_t guest_load(w16_handle mod,w16_handle h){
    w16_regs g=frame();word(12,h);word(14,mod);
    C(w16_dispatch_name(&vm,&g,vm.kernel,"loadresource")==W16_OK);C(g.sp==16&&g.cs==cs&&g.ip==3&&g.dx==0xcdef);
    return g.ax;
}
static w16_far guest_lock(w16_handle h){
    w16_regs g=frame();word(12,h);
    C(w16_dispatch_ord(&vm,&g,vm.kernel,62)==W16_OK);C(g.sp==14&&g.cs==cs&&g.ip==3);
    return w16_ptr(g.dx,g.ax);
}
static uint32_t guest_size(w16_handle m0,w16_handle h){
    w16_regs g=frame();word(12,h);word(14,m0);
    C(w16_dispatch_ord(&vm,&g,vm.kernel,65)==W16_OK);C(g.sp==16&&g.cs==cs&&g.ip==3);
    return w16_ptr(g.dx,g.ax);
}
static uint16_t guest_free(w16_handle h){
    w16_regs g=frame();word(12,h);
    C(w16_dispatch_ord(&vm,&g,vm.kernel,63)==W16_OK);C(g.sp==14&&g.cs==cs&&g.ip==3&&g.dx==0xcdef);
    return g.ax;
}
static void lifecycle(void){
    fresh(16);
    uint16_t ord=0;C(w16_export_resolve(&vm,vm.kernel,"findresource",0,&ord)==W16_OK&&ord==60);
    uint16_t h=guest_find(0,1,10);
    C(h&&(h&7u)==4);C(guest_find(m,1,10)==h);C(guest_find(inst,1,10)==h);C(guest_size(m,h)==3);
    C(guest_size(m2,h)==0&&res_error(&r)==W16_E_HANDLE);
    uint16_t h2=guest_find(m2,1,10);C(h2&&h2!=h);
    uint16_t d=guest_load(m,h);C(d&&(d&7u)==5&&d!=h);C(guest_load(m,h)==d);
    uint16_t d2=guest_load(m2,h2);C(d2&&d2!=d);
    w16_far p=guest_lock(d),p2=guest_lock(d2);C(p&&p2&&p!=p2&&w16_off(p)==0);
    uint8_t b[3];C(w16_mem_read(&vm,p,b,3)==W16_OK&&b[0]==0xa0&&b[1]==0x55&&b[2]==0);
    C(w16_mem_read(&vm,p2,b,3)==W16_OK&&b[0]==0xb0);
    C(w16_mem_write(&vm,p,"bad",3)==W16_E_ACCESS);C(w16_mem_fetch(&vm,p,b,1)==W16_E_ACCESS);
    C(w16_mem_read(&vm,p,b,4)==W16_E_BOUNDS);
    C(res_unregister(&r,m)==W16_E_BUSY);C(res_uninstall(&r)==W16_E_BUSY);
    C(guest_free(d)==0);C(guest_lock(d)==p);C(guest_free(d)==0);
    C(w16_mem_check(&vm,p,1,1)==W16_E_SELECTOR);
    C(guest_free(d)!=0&&res_error(&r)==W16_E_HANDLE);C(guest_lock(d)==0&&res_error(&r)==W16_E_HANDLE);
    C(guest_size(m,h)==3);uint16_t again=guest_load(m,h);C(again&&again!=d);
    C(guest_lock(again)!=p&&guest_lock(again)!=p2);
    C(guest_free(again)==0);C(guest_free(d2)==0);
    C(res_unregister(&r,m)==W16_OK);C(guest_size(m,h)==0&&res_error(&r)==W16_E_HANDLE);
    C(res_register(&r,m,&im)==W16_OK);C(guest_find(m,1,10)!=h);
    C(res_unregister(&r,m)==W16_OK);C(res_unregister(&r,m2)==W16_OK);
    C(res_uninstall(&r)==W16_OK);C(w16_export_resolve(&vm,vm.kernel,0,60,&ord)==W16_E_UNSUPPORTED);
}
static void guest_names(void){
    fresh(16);memcpy(dg+12,"tip",4);memcpy(dg+64,"kind",5);
    uint16_t a=guest_find(m,w16_ptr(ds,12),10),b=guest_find(m,3,w16_ptr(ds,64));
    C(a&&b&&a!=b);C(res_size(&r,m,a)==4);C(res_size(&r,m,b)==6);
    uint16_t n=guest_find(m,1,10);memcpy(dg+80,"#1",3);memcpy(dg+90,"#10",4);
    C(guest_find(m,w16_ptr(ds,80),w16_ptr(ds,90))==n);
    memcpy(dg+100,"#32768",7);C(!guest_find(m,w16_ptr(ds,100),10)&&res_error(&r)==W16_E_ARGUMENT);
    memcpy(dg+100,"#x",3);C(!guest_find(m,w16_ptr(ds,100),10)&&res_error(&r)==W16_E_ARGUMENT);
    C(!guest_find(m,0x8001,10)&&res_error(&r)==W16_E_ARGUMENT);
    C(!guest_find(m,w16_ptr(0xdead,0),10)&&res_error(&r)==W16_E_SELECTOR);
    C(!guest_find(m,w16_ptr(ds,0),10)&&res_error(&r)==W16_E_STRING);
    dg[65535]='t';C(!guest_find(m,w16_ptr(ds,65535),10)&&res_error(&r)==W16_E_STRING);
    memset(dg+128,'a',256);C(!guest_find(m,w16_ptr(ds,128),10)&&res_error(&r)==W16_E_STRING);
    C(!guest_find(m,2,10)&&res_error(&r)==W16_E_NOT_FOUND);
    C(!guest_find(0xface,1,10)&&res_error(&r)==W16_E_HANDLE);
    uint16_t zero=guest_find(m,5,10);C(zero&&guest_size(m,zero)==0&&res_error(&r)==W16_OK);
    C(!guest_load(m,zero)&&res_error(&r)==W16_E_UNSUPPORTED);
}
static void limits_cleanup(void){
    fresh(6);uint16_t a=guest_find(m,1,10),b=guest_find(m,3,0);
    C(a&&!b);memcpy(dg+32,"KIND",5);b=guest_find(m,3,w16_ptr(ds,32));C(b);
    uint16_t d=guest_load(m,a);C(d&&!guest_load(m,b)&&res_error(&r)==W16_E_NOMEM);
    C(guest_load(m2,a)==0&&res_error(&r)==W16_E_HANDLE);
    w16_far p=guest_lock(d);
    w16_regs g=frame();g.ds=w16_sel(p);word(12,d);C(w16_dispatch_ord(&vm,&g,vm.kernel,63)==W16_OK);
    C(g.ax!=0&&res_error(&r)==W16_E_BUSY&&guest_lock(d)==p);
    C(guest_free(d)==0);d=guest_load(m,b);C(d&&w16_mem_check(&vm,guest_lock(d),6,W16_SEG_READ)==W16_OK);
    uint16_t old=w16_sel(guest_lock(d));C(w16_seg_unbind(&vm,old)==W16_OK);
    C(!guest_lock(d)&&res_error(&r)==W16_E_SELECTOR);
    C(guest_free(d)!=0&&res_error(&r)==W16_E_SELECTOR);C(res_unregister(&r,m)==W16_OK);
    C(res_register(&r,m,&im)==W16_OK);
    C(res_register(&r,m,&im)==W16_E_DUPLICATE);
    uint16_t i2=guest_find(m2,1,10),d2=guest_load(m2,i2);C(d2);
    C(w16_module_drop(&vm,m2)==W16_OK);C(!guest_lock(d2)&&res_error(&r)==W16_E_HANDLE);
    C(guest_free(d2)==0);C(res_unregister(&r,m2)==W16_OK);
    C(!guest_find(m2,1,10)&&res_error(&r)==W16_E_HANDLE);
}
static w16_err dummy(void *o,w16_vm *v,const w16_call *c,uint32_t *p){(void)o;(void)v;(void)c;*p=42;return W16_OK;}
static void hook_rollback(void){
    C(w16_init(&vm,arena,sizeof arena)==W16_OK);C(res_init(&r,&vm,pool,sizeof pool)==W16_OK);
    w16_arg a=W16_ARG_WORD;C(w16_hook_add(&vm,vm.kernel,"LockResource",62,W16_RET_FAR,&a,1,dummy,0)==W16_OK);
    C(res_install(&r)==W16_E_DUPLICATE);uint16_t ord=0;
    C(w16_export_resolve(&vm,vm.kernel,0,60,&ord)==W16_E_UNSUPPORTED);
    C(w16_export_resolve(&vm,vm.kernel,0,61,&ord)==W16_E_UNSUPPORTED);
    C(w16_export_resolve(&vm,vm.kernel,0,62,&ord)==W16_OK&&ord==62);
    C(w16_hook_remove(&vm,vm.kernel,62)==W16_OK);C(res_install(&r)==W16_OK);
    w16_regs g={0};g.ss=ds;C(w16_dispatch_ord(&vm,&g,vm.kernel,60)==W16_E_FRAME);
    C(res_uninstall(&r)==W16_OK);
    C(res_init(&r,&vm,(uint8_t*)&r,2)==W16_E_ACCESS);
    C(res_init(&r,&vm,arena,2)==W16_E_ACCESS);
    C(res_init(&r,&vm,pool,sizeof pool)==W16_OK);
    m=w16_module_add(&vm,"A");rf_make(file,1);C(ne_parse(&im,file,sizeof file,0)==NE_OK);
    uint16_t rw=w16_seg_bind(&vm,file,sizeof file,3);C(rw);
    C(res_register(&r,m,&im)==W16_E_ACCESS);C(w16_seg_unbind(&vm,rw)==W16_OK);
    C(res_register(&r,m,&im)==W16_OK);
}
static void exhaustion(void){
    fresh(16);uint16_t a=res_find(&r,m,1,10);uint16_t d=res_load(&r,m,a);C(d);
    for(unsigned i=1;i<65535u;++i)C(res_load(&r,m,a)==d);
    C(!res_load(&r,m,a)&&res_error(&r)==W16_E_LOCK_LIMIT);
    for(unsigned i=0;i<65535u;++i)C(res_free(&r,d)==0);
    C(!res_lock(&r,d));
    unsigned n=0;uint16_t old=d;
    while((d=res_load(&r,m,a))!=0){C(d!=old);C(res_free(&r,d)==0);old=d;++n;}
    C(n>8000 && res_error(&r)==W16_E_IDS);C(!res_lock(&r,old)&&res_error(&r)==W16_E_HANDLE);
}
int main(void){
    lifecycle();guest_names();limits_cleanup();hook_rollback();exhaustion();
    printf("PASS resapi: %lu assertions (actual Pascal dispatch + NE fixture + limits)\n",count);return 0;
}
