#include "../win16.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned long checks;
static unsigned groups;
#define C(x) do { ++checks; if(!(x)){fprintf(stderr,"%s:%d: %s (last=%s)\n",__FILE__,__LINE__,#x,w16_error_name(w16_last_error(&v)));exit(1);} } while(0)
#define GROUP(fn) do {unsigned long old=checks;fn();printf("ok %-26s %lu assertions\n",#fn,checks-old);++groups;}while(0)
enum { RW=3, RX=5 };
static w16_vm v;
static uint8_t arena[196608], data[65536], code[32], stack[65536], tmp[65536];
static uint16_t ds,cs,ss;
static void fresh(void){
    memset(arena,0xc3,sizeof arena);memset(data,0,sizeof data);memset(stack,0,sizeof stack);
    C(w16_init(&v,arena,sizeof arena)==W16_OK);
    C(w16_seg_bind_at(&v,0x4000,data,sizeof data,RW)==W16_OK);ds=0x4000;
    cs=w16_seg_bind(&v,code,sizeof code,RX);ss=w16_seg_bind(&v,stack,sizeof stack,RW);C(cs&&ss&&ss!=cs);
}
static void put16(uint8_t *b,uint32_t p,uint16_t v0){b[p]=(uint8_t)v0;b[p+1]=(uint8_t)(v0>>8);}
static void put32(uint8_t *b,uint32_t p,uint32_t v0){put16(b,p,(uint16_t)v0);put16(b,p+2,(uint16_t)(v0>>16));}
static w16_regs frame(uint16_t sp){
    w16_regs r={.ax=0xabcd,.dx=0xcdef,.ss=ss,.sp=sp,.cs=0xbeef,.ip=0x8abc,.ds=ds};
    put16(stack,sp,12);put16(stack,(uint32_t)sp+2,cs);return r;
}
static void segments(void){
    fresh();
    C(w16_seg_bind_at(&v,ds|1u,tmp,7,RW)==W16_E_DUPLICATE);
    C(w16_seg_bind_at(&v,7,tmp,1,RW)==W16_E_ARGUMENT);
    C(w16_seg_bind_at(&v,0,tmp,1,RW)==W16_E_ARGUMENT);
    C(w16_seg_bind_at(&v,0x1020,tmp,65537,RW)==W16_E_ARGUMENT);
    C(w16_seg_bind_at(&v,0x1020,tmp,sizeof tmp,W16_SEG_READ)==W16_OK);
    C(w16_mem_write(&v,w16_ptr(0x1020,0),"x",1)==W16_E_ACCESS);
    C(!w16_seg_bind(&v,data+12,1,2)&&w16_last_error(&v)==W16_E_ACCESS);
    C(!w16_seg_bind(&v,(uint8_t *)&v,1,1)&&w16_last_error(&v)==W16_E_ACCESS);
    C(!w16_seg_bind(&v,arena+12,1,1)&&w16_last_error(&v)==W16_E_ACCESS);
    C(w16_init(&v,(uint8_t *)&v,1)==W16_E_ACCESS);
    C(!w16_global_lock(&v,0)&&w16_last_error(&v)==W16_E_HANDLE);
    C(w16_mem_map(&v,w16_ptr(ds,0),1,RW)==data&&w16_last_error(&v)==W16_E_HANDLE);
    C(w16_mem_map(&v,w16_ptr(0,0),1,RW)==0&&w16_last_error(&v)==W16_E_HANDLE);
    C(w16_mem_check(&v,w16_ptr(ds,65535),1,RW)==W16_OK);
    C(w16_mem_check(&v,w16_ptr(ds,65535),2,RW)==W16_E_BOUNDS);
    C(w16_mem_check(&v,w16_ptr(ds,1),UINT32_MAX,RW)==W16_E_BOUNDS);
    C(w16_mem_check(&v,w16_ptr(ds,1),2,8)==W16_E_ARGUMENT);
    C(w16_mem_check(&v,w16_ptr(ds,1),2,0)==W16_E_ARGUMENT);
    C(w16_mem_read(&v,w16_ptr(ds,0),0,1)==W16_E_ARGUMENT);
    C(w16_mem_write(&v,w16_ptr(ds,0),0,0)==W16_OK);
    C(w16_mem_fetch(&v,w16_ptr(ds,0),tmp,1)==W16_E_ACCESS);
    C(w16_mem_fetch(&v,w16_ptr(cs,0),tmp,1)==W16_OK);
    C(w16_mem_write(&v,w16_ptr(cs,0),tmp,1)==W16_E_ACCESS);
    C(w16_mem_map(&v,w16_ptr(ds,2),2,RW)==data+2);
    *w16_mem_map(&v,w16_ptr(ds,2),1,RW)=42;C(data[2]==42);
    C(w16_mem_map(&v,w16_ptr(ds|1,0),1,RW)==0);
    C(w16_seg_unbind(&v,0x1020)==W16_OK);
    C(w16_seg_bind_at(&v,0x1020,tmp,4,RW)==W16_E_DUPLICATE);
    C(w16_mem_check(&v,w16_ptr(0x1020,0),1,1)==W16_E_SELECTOR);
    C(w16_seg_bind_at(&v,0x110,tmp,1,RW)==W16_OK); /* next auto descriptor index = 34 */
    C(w16_seg_bind(&v,tmp+1,1,1)==0x11f); /* skips it; no TI/RPL alias */
}
static void global_basic(void){
    fresh();uint16_t h=w16_global_alloc(&v,W16_GMEM_MOVEABLE,64);
    C(h && (h&7u)==6);w16_far p=w16_global_lock(&v,h);C(w16_off(p)==0&&w16_sel(p)==h+1);
    C(w16_global_flags(&v,h)==0);C(w16_global_size(&v,h)==64);
    C(w16_global_handle(&v,w16_sel(p))==w16_ptr(w16_sel(p),h));
    C(w16_mem_check(&v,w16_ptr(h,0),1,1)==W16_E_SELECTOR);
    C(w16_mem_read(&v,p,tmp,64)==W16_OK);for(unsigned i=0;i<64;i++)C(tmp[i]==0);
    C(w16_mem_write(&v,p+63,"A",1)==W16_OK);C(w16_mem_write(&v,p+63,"AB",2)==W16_E_BOUNDS);
    C(w16_global_unlock(&v,h)==0&&w16_last_error(&v)==W16_OK);
    C(w16_global_free(&v,h)==0);C(w16_global_free(&v,h)==h&&w16_last_error(&v)==W16_E_HANDLE);
    C(!w16_global_lock(&v,h));C(w16_mem_check(&v,p,1,1)==W16_E_SELECTOR);
    uint16_t f=w16_global_alloc(&v,0,64);C(f&&f!=h&&w16_sel(w16_global_lock(&v,f))==f);
    C(w16_global_size(&v,f)==64);C(w16_global_flags(&v,h)==0x8000);
    C(w16_global_free(&v,0)==0&&w16_last_error(&v)==W16_OK);
    C(!w16_global_alloc(&v,W16_GMEM_DISCARDABLE,20)&&w16_last_error(&v)==W16_E_FLAGS);
    C(!w16_global_alloc(&v,0x2000,20)&&w16_last_error(&v)==W16_E_FLAGS);
    C(!w16_global_alloc(&v,0,65537)&&w16_last_error(&v)==W16_E_UNSUPPORTED);
    C(!w16_global_alloc(&v,0,0)&&w16_last_error(&v)==W16_E_ARGUMENT);
}
static void global_locks_resize(void){
    fresh();uint16_t h=w16_global_alloc(&v,0x102,50);C(h);w16_far p=w16_global_lock(&v,h);
    C(p&&w16_global_lock(&v,h)==p&&w16_global_flags(&v,h)==0x102);
    C(w16_global_free(&v,h)==h&&w16_last_error(&v)==W16_E_LOCKED);
    C(!w16_global_realloc(&v,h,80,2)&&w16_last_error(&v)==W16_E_LOCKED);
    C(w16_global_unlock(&v,h)==1);C(w16_global_unlock(&v,h)==0&&w16_last_error(&v)==W16_OK);
    C(w16_global_unlock(&v,h)==0&&w16_last_error(&v)==W16_E_NOT_LOCKED);
    C(w16_global_realloc(&v,h,0,2)==h);C(w16_global_size(&v,h)==0);
    C(w16_global_flags(&v,h)==0x4100);C(!w16_global_lock(&v,h)&&w16_last_error(&v)==W16_E_DISCARDED);
    C(w16_mem_check(&v,p,1,1)==W16_E_DISCARDED);
    C(w16_global_realloc(&v,h,50,2)==h);
    for(unsigned i=0;i<255;i++)C(w16_global_lock(&v,h)==p);
    C(!w16_global_lock(&v,h)&&w16_last_error(&v)==W16_E_LOCK_LIMIT);C(w16_global_flags(&v,h)==0x1ff);
    for(unsigned i=255;i>0;--i)C(w16_global_unlock(&v,h)==(i>1));
    C(w16_global_realloc(&v,h,0,0x80)==h);C(w16_global_flags(&v,h)==0);
    C(!w16_global_realloc(&v,h,0,2)&&w16_last_error(&v)==W16_E_FLAGS);
    C(w16_global_realloc(&v,h,0,0x180)==h);C(w16_global_flags(&v,h)==0x100);
    C(w16_global_free(&v,h)==0);
    h=w16_global_alloc(&v,2,0);C(h&&w16_global_flags(&v,h)==0x4000);
    C(w16_global_realloc(&v,h,7,0)==h);C(w16_global_size(&v,h)==7);
}
static void allocator_fragmentation(void){
    C(w16_init(&v,arena,160)==W16_OK);
    uint16_t a=w16_global_alloc(&v,0,32),b=w16_global_alloc(&v,0,32),c=w16_global_alloc(&v,0,32);C(a&&b&&c);
    uint8_t val[32];for(unsigned j=0;j<sizeof val;++j)val[j]=(uint8_t)(200+j);
    w16_far p=w16_global_lock(&v,a);C(w16_mem_write(&v,p,val,32)==W16_OK);
    C(!w16_global_realloc(&v,a,48,0)&&w16_last_error(&v)==W16_E_NOMEM);
    C(w16_global_realloc(&v,a,48,W16_GMEM_MOVEABLE)==a);
    C(w16_mem_read(&v,p,tmp,48)==W16_OK&&!memcmp(tmp,val,32));
    for(unsigned j=32;j<48;++j)C(tmp[j]==0);
    C(!w16_global_realloc(&v,a,100,2)&&w16_global_size(&v,a)==48);
    C(w16_mem_read(&v,p,tmp,32)==W16_OK&&!memcmp(tmp,val,32));
    C(w16_global_free(&v,b)==0);C(w16_global_free(&v,c)==0);
    C(w16_global_realloc(&v,a,128,2)==a); /* overlapping move between arena locations */
    C(w16_mem_read(&v,p,tmp,128)==W16_OK&&!memcmp(tmp,val,32));
    uint16_t d=w16_global_alloc(&v,0,32);C(d);
    C(!w16_global_alloc(&v,2,1)&&w16_last_error(&v)==W16_E_NOMEM);
    C(w16_global_free(&v,a)==0&&w16_global_free(&v,d)==0);
    C(w16_global_alloc(&v,0,160)!=0);
}
static void local_heaps(void){
    fresh();C(w16_local_attach(&v,ds,16,134)==W16_OK);C(w16_local_attach(&v,ds,16,32)==W16_E_DUPLICATE);
    C(w16_local_attach(&v,cs,2,10)==W16_E_ACCESS);C(w16_local_attach(&v,ss,3,10)==W16_E_BOUNDS);
    C(w16_local_attach(&v,ss,16,134)==W16_OK);
    uint16_t a=w16_local_alloc(&v,ds,0,7),b=w16_local_alloc(&v,ds,2,16),bh=w16_local_alloc(&v,ss,2,3);
    C(a==16&&b==24&&bh==16);C(w16_local_lock(&v,ds,a)==a);
    uint16_t o=w16_local_lock(&v,ds,b);C(o&&o!=b&&o+16<=134);C(w16_local_handle(&v,ds,o)==b);
    C(data[b]==(uint8_t)o&&data[b+1]==(uint8_t)(o>>8));C(w16_local_lock(&v,ds,b)==o);
    C(w16_local_free(&v,ds,b)==b && w16_last_error(&v)==W16_E_LOCKED);
    C(w16_local_unlock(&v,ds,b)==1);C(w16_local_unlock(&v,ds,b)==0);C(w16_local_size(&v,ds,b)==16);
    C(w16_local_free(&v,ds,b)==0&&data[b]==0&&data[b+1]==0);
    C(!w16_local_lock(&v,ds,b)&&w16_last_error(&v)==W16_E_HANDLE);
    uint16_t c=w16_local_alloc(&v,ds,2,16);C(c&&c!=b);C(w16_local_lock(&v,ds,c)==o);
    C(!w16_local_alloc(&v,ds,0,120)&&w16_last_error(&v)==W16_E_NOMEM);
    C(!w16_local_alloc(&v,ds,0x100,2)&&w16_last_error(&v)==W16_E_FLAGS);
    C(!w16_local_alloc(&v,cs,0,2)&&w16_last_error(&v)==W16_E_SELECTOR);
    C(w16_seg_unbind(&v,ds)==W16_E_BUSY);C(w16_local_free(&v,ds,a)==0);
    C(!w16_local_size(&v,ds,a)&&w16_last_error(&v)==W16_E_HANDLE);
    C(w16_local_size(&v,ss,bh)==3);C(!w16_local_unlock(&v,ds,c));C(w16_local_free(&v,ds,c)==0);
    C(w16_seg_unbind(&v,ds)==W16_OK);
}
static void strings(void){
    fresh();w16_far p=w16_ptr(ds,0);memcpy(data,"abcdefg",8);
    C(w16_lstrlen(&v,p)==7);C(w16_lstrcpy(&v,p+2,p)==p+2);C(!strcmp((char *)data+2,"abcdefg"));
    C(w16_lstrcpy(&v,p,p+2)==p);C(!strcmp((char *)data,"abcdefg"));
    data[65535]='x';C(!w16_lstrlen(&v,p+65535)&&w16_last_error(&v)==W16_E_STRING);
    C(!w16_lstrcpy(&v,p+65535,p)&&w16_last_error(&v)==W16_E_BOUNDS&&data[65535]=='x');
    C(!w16_lstrcpy(&v,w16_ptr(cs,0),p)&&w16_last_error(&v)==W16_E_ACCESS);
    memset(data,'a',sizeof data);data[65535]=0;C(w16_lstrlen(&v,p)==65535);
    C(w16_lstrcpy(&v,w16_ptr(ss,0),p)==w16_ptr(ss,0));C(!memcmp(stack,data,65536));
    C(!w16_lstrlen(&v,0)&&w16_last_error(&v)==W16_E_SELECTOR);
}
static void modules_tasks(void){
    fresh();uint16_t m=w16_module_add(&v,"CLOCK"),n=w16_module_add(&v,"MAIN");C(m&&n);
    C(w16_module_find(&v,"ClOcK")==m);C(!w16_module_add(&v,"clocK")&&w16_last_error(&v)==W16_E_DUPLICATE);
    C(!w16_module_add(&v,"A/B")&&w16_last_error(&v)==W16_E_ARGUMENT);
    C(!w16_module_add(&v,"12345678901234567890123456789012")&&w16_last_error(&v)==W16_E_ARGUMENT);
    uint16_t ins=w16_instance_add(&v,m,ds),ins2=w16_instance_add(&v,n,ss);C(ins&&ins2);
    uint16_t t=w16_task_add(&v,ins),t2=w16_task_add(&v,ins2);C(t&&t2);
    C(w16_instance_drop(&v,ins)==W16_E_BUSY);C(w16_module_drop(&v,m)==W16_E_BUSY);C(w16_seg_unbind(&v,ds)==W16_E_BUSY);
    C(w16_task_switch(&v,t)==W16_OK);C(w16_current_module(&v)==m);C(w16_current_task(&v)==t);
    C(w16_set_error_mode(&v,9)==0);C(!w16_global_lock(&v,0x313)&&w16_last_error(&v)==W16_E_HANDLE);
    C(w16_task_switch(&v,t2)==W16_OK&&w16_last_error(&v)==W16_OK);
    C(w16_set_error_mode(&v,7)==0);C(w16_current_module(&v)==n);C(w16_task_switch(&v,t)==W16_OK&&w16_last_error(&v)==W16_E_HANDLE);
    C(w16_set_error_mode(&v,0)==9);C(w16_task_drop(&v,t)==W16_E_BUSY);
    C(w16_task_switch(&v,0)==W16_OK);C(w16_task_drop(&v,t)==W16_OK);C(w16_task_switch(&v,t)==W16_E_HANDLE);
    C(w16_instance_drop(&v,ins)==W16_OK);C(w16_module_drop(&v,m)==W16_OK);C(!w16_module_find(&v,"CLOCK"));
    C(w16_module_add(&v,"CLOCK")!=m);C(w16_module_drop(&v,v.kernel)==W16_E_BUSY);
}
static void pascal_kernel(void){
    fresh();uint16_t out=0;
    C(w16_export_resolve(&v,v.kernel,"glObalAlloc",0,&out)==W16_OK&&out==15);
    C(w16_export_resolve(&v,v.kernel,"glObalAlloc",15,&out)==W16_E_ARGUMENT);
    C(w16_export_resolve(&v,v.kernel,0,6,&out)==W16_E_UNSUPPORTED&&out==15);
    w16_regs r=frame(200);put32(stack,204,256);put16(stack,208,2);
    C(w16_dispatch_ord(&v,&r,v.kernel,15)==W16_OK);
    uint16_t h=r.ax;C(h&&r.dx==0xcdef&&r.sp==210&&r.cs==cs&&r.ip==12&&r.ss==ss&&r.ds==ds);
    C(w16_global_size(&v,h)==256);r=frame(100);put16(stack,104,h);
    C(w16_dispatch_name(&v,&r,v.kernel,"GlobalLOCK")==W16_OK);C(r.ax==0&&r.dx==h+1&&r.sp==106);
    w16_far p=w16_ptr(r.dx,r.ax);
    C(w16_mem_write(&v,w16_ptr(ds,100),"AB",3)==W16_OK);
    r=frame(220);put32(stack,224,w16_ptr(ds,100));put32(stack,228,p+9); /* source last */
    C(w16_dispatch_ord(&v,&r,v.kernel,88)==W16_OK);C(w16_ptr(r.dx,r.ax)==p+9&&r.sp==232);
    r=frame(80);put32(stack,84,p+9);C(w16_dispatch_ord(&v,&r,v.kernel,90)==W16_OK&&r.ax==2&&r.dx==0xcdef);
    r=frame(64);put16(stack,68,0xdead);C(w16_dispatch_ord(&v,&r,v.kernel,18)==W16_OK);
    C(!r.ax&&!r.dx&&r.sp==70&&w16_last_error(&v)==W16_E_HANDLE);
    r=frame(65532);C(w16_dispatch_ord(&v,&r,v.kernel,3)==W16_OK&&r.sp==0&&r.ax==0x0a03&&r.dx==0x0500);
    r=frame(22);put32(stack,26,w16_ptr(ds,128));memcpy(data+128,"KERNeL",7);
    C(w16_dispatch_ord(&v,&r,v.kernel,47)==W16_OK&&r.ax==v.kernel);
    C(w16_local_attach(&v,ds,128,512)==W16_OK);r=frame(64);put16(stack,68,40);put16(stack,70,2);
    C(w16_dispatch_ord(&v,&r,v.kernel,5)==W16_OK&&r.ax);h=r.ax;r=frame(64);put16(stack,68,h);
    C(w16_dispatch_ord(&v,&r,v.kernel,8)==W16_OK&&r.ax==472&&r.dx==0xcdef);
}
static unsigned hook_count,reentry_result,busy_result;
static w16_err pixel(void *arg,w16_vm *vm,const w16_call *c,uint32_t *val){
    ++hook_count;C(c->argc==4&&c->type[0]==W16_ARG_WORD&&c->type[3]==W16_ARG_DWORD);
    C(c->value[0]==7&&c->value[1]==0xfffd&&c->value[2]==120&&c->value[3]==0x00112233);
    C(c->ds==ds&&arg==tmp&&!strcmp(c->name,"SetPixel"));
    w16_regs r={0};reentry_result=(unsigned)w16_dispatch_ord(vm,&r,vm->kernel,3);
    busy_result=(unsigned)w16_seg_unbind(vm,cs);
    *val=c->value[3];return W16_OK;
}
static w16_err unsupported_hook(void *p,w16_vm *vm,const w16_call *c,uint32_t *val){
    (void)p;(void)vm;(void)c;*val=0xfeed;return W16_E_UNSUPPORTED;
}
static w16_err putquit(void *arg,w16_vm *vm,const w16_call *c,uint32_t *val){
    (void)vm;*(uint32_t*)arg=c->value[0];*val=60000u;return W16_OK;
}
static w16_err readfake(void *p,w16_vm *vm,const w16_call *c,uint32_t *val){
    (void)p;
    if(c->value[0]!=5 || c->value[2]!=4)return W16_E_ARGUMENT;
    w16_err e=w16_mem_write(vm,c->value[1],"demo",4);
    if(e!=W16_OK)return e;
    *val=4;return W16_OK;
}
static void adapter_and_traps(void){
    fresh();uint16_t g=w16_module_add(&v,"GDI"),u=w16_module_add(&v,"USER");C(g&&u);
    C(w16_hook_known(&v,g,31,pixel,tmp)==W16_OK);C(w16_hook_known(&v,g,31,pixel,tmp)==W16_E_DUPLICATE);
    w16_arg wa=W16_ARG_WORD;
    C(w16_hook_add(&v,u,"bad",1,W16_RET_WORD,&wa,1,putquit,0)==W16_E_ARGUMENT);
    C(w16_hook_add(&v,v.kernel,"GlobalLock",400,W16_RET_WORD,&wa,1,putquit,0)==W16_E_DUPLICATE);
    uint32_t quit=0;
    C(w16_hook_known(&v,u,6,putquit,&quit)==W16_OK);
    C(w16_hook_known(&v,v.kernel,82,readfake,0)==W16_OK);
    C(w16_hook_known(&v,g,444,readfake,0)==W16_E_UNSUPPORTED);
    C(w16_hook_add(&v,u,"Unfinished",444,W16_RET_WORD,&wa,1,unsupported_hook,0)==W16_OK);
    C(w16_module_drop(&v,u)==W16_E_BUSY);
    w16_regs r=frame(32);
    put32(stack,36,0x00112233);put16(stack,40,120);put16(stack,42,(uint16_t)-3);put16(stack,44,7);
    C(w16_dispatch_name(&v,&r,g,"setpixel")==W16_OK);
    C(hook_count==1&&r.sp==46&&r.cs==cs&&r.ip==12&&r.ax==0x2233&&r.dx==0x11);
    C(reentry_result==W16_E_BUSY&&busy_result==W16_E_BUSY);
    r=frame(64);put16(stack,68,54);C(w16_dispatch_ord(&v,&r,u,6)==W16_OK);
    C(quit==54&&r.ax==0xabcd&&r.dx==0xcdef&&r.sp==70);
    r=frame(64);put16(stack,68,4);put32(stack,70,w16_ptr(ds,119));put16(stack,74,5);
    C(w16_dispatch_ord(&v,&r,v.kernel,82)==W16_OK&&r.ax==4&&!memcmp(data+119,"demo",4));
    r=frame(64);put16(stack,68,4);put32(stack,70,w16_ptr(ds,65534));put16(stack,74,5);
    w16_regs old=r;C(w16_dispatch_ord(&v,&r,v.kernel,82)==W16_E_BOUNDS&&!memcmp(&r,&old,sizeof r));
    r=frame(64);old=r;
    C(w16_dispatch_name(&v,&r,u,"Absent")==W16_E_UNSUPPORTED&&!memcmp(&r,&old,sizeof r));
    C(w16_dispatch_ord(&v,&r,u,444)==W16_E_UNSUPPORTED&&!memcmp(&r,&old,sizeof r));
    r.ss=0x9999;old=r;C(w16_dispatch_ord(&v,&r,g,31)==W16_E_FRAME&&!memcmp(&r,&old,sizeof r));
    r=frame(65532);old=r;C(w16_dispatch_ord(&v,&r,g,31)==W16_E_FRAME&&!memcmp(&r,&old,sizeof r));
    r=frame(50);put16(stack,52,ds);old=r;C(w16_dispatch_ord(&v,&r,g,31)==W16_E_RETURN&&!memcmp(&r,&old,sizeof r));
    r=frame(50);put16(stack,50,32);old=r;C(w16_dispatch_ord(&v,&r,g,31)==W16_E_RETURN&&!memcmp(&r,&old,sizeof r));
    C(hook_count==1);C(w16_hook_remove(&v,g,31)==W16_OK);C(w16_module_drop(&v,g)==W16_OK);
}
static void id_capacity(void){
    fresh();
    for(unsigned i=3;i<W16_MAX_REGIONS;i++)C(w16_global_alloc(&v,2,0)!=0);
    C(!w16_global_alloc(&v,2,0)&&w16_last_error(&v)==W16_E_TABLE);
    C(w16_init(&v,arena,8)==W16_OK);
    uint16_t first=0;
    for(unsigned i=32;i<8191;i++){uint16_t h=w16_global_alloc(&v,2,1);C(h!=0&&(!first||h!=first));if(!first)first=h;C(w16_global_free(&v,h)==0);}
    C(!w16_global_alloc(&v,2,1)&&w16_last_error(&v)==W16_E_IDS);C(w16_global_free(&v,first)==first);
}
typedef struct {uint16_t h;uint32_t n;uint8_t marker;} tracked;
static uint32_t rng=0x31a64c11u;
static uint32_t next(void){rng^=rng<<13;rng^=rng>>17;return rng^=rng<<5;}
static void stress(void){
    enum {N=24};tracked a[N]={{0}};C(w16_init(&v,arena,2048)==W16_OK);
    for(unsigned step=0;step<12000u;++step){
        unsigned i=next()%N,op=next()%3;uint32_t n=1u+next()%128u;
        if(!a[i].h){
            uint16_t h=w16_global_alloc(&v,2,n);
            if(!h){C(w16_last_error(&v)==W16_E_NOMEM);continue;}
            a[i]=(tracked){h,n,(uint8_t)next()};w16_far p=w16_global_lock(&v,h);memset(tmp,a[i].marker,n);
            C(w16_mem_write(&v,p,tmp,n)==W16_OK);
        } else if(op==0){
            w16_far old=w16_global_lock(&v,a[i].h);
            C(!w16_global_free(&v,a[i].h));C(w16_mem_check(&v,old,1,1)==W16_E_SELECTOR);a[i].h=0;
        } else if(op==1){
            uint16_t h=w16_global_realloc(&v,a[i].h,n,2);
            if(h){
                uint32_t keep=n<a[i].n?n:a[i].n;w16_far p=w16_global_lock(&v,h);C(w16_mem_read(&v,p,tmp,n)==W16_OK);
                for(unsigned q=0;q<keep;q++)C(tmp[q]==a[i].marker);
                for(unsigned q=keep;q<n;q++)C(tmp[q]==0);
                memset(tmp,a[i].marker,n);C(w16_mem_write(&v,p,tmp,n)==W16_OK);a[i].n=n;
            }else C(w16_last_error(&v)==W16_E_NOMEM);
        }else{
            C(w16_global_size(&v,a[i].h)==a[i].n);
            C(w16_mem_read(&v,w16_global_lock(&v,a[i].h),tmp,a[i].n)==W16_OK);
            for(unsigned q=0;q<a[i].n;q++)C(tmp[q]==a[i].marker);
        }
    }
}
int main(int argc,char **argv){
    if(argc==2 && !strcmp(argv[1],"stress")){GROUP(stress);}
    else if(argc==1){GROUP(segments);GROUP(global_basic);GROUP(global_locks_resize);GROUP(allocator_fragmentation);
        GROUP(local_heaps);GROUP(strings);GROUP(modules_tasks);GROUP(pascal_kernel);GROUP(adapter_and_traps);GROUP(id_capacity);}
    else return 2;
    printf("PASS %u groups; %lu assertions\n",groups,checks);return 0;
}
