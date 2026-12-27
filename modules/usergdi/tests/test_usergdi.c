#include "../usergdi.h"
#ifdef UG_BARE
static void output(const char *s){
    register unsigned long x0 __asm__("x0")=4;
    register const char *x1 __asm__("x1")=s;
    __asm__ volatile ("hlt #0xf000" : "+r"(x0) : "r"(x1) : "memory");
}
static _Noreturn void done(unsigned s){
    unsigned long why[2]={0x20026u,s};
    register unsigned long x0 __asm__("x0")=0x20;
    register const void *x1 __asm__("x1")=why;
    __asm__ volatile ("hlt #0xf000" : "+r"(x0) : "r"(x1) : "memory");
    for(;;)__asm__ volatile ("wfe");
}
static void number(unsigned long n){
    char v[32];unsigned i=31;v[i]=0;do{v[--i]=(char)('0'+n%10);n/=10;}while(n);output(&v[i]);
}
#else
#include <stdio.h>
#include <stdlib.h>
static void output(const char *s){fputs(s,stdout);}
static void number(unsigned long n){printf("%lu",n);}
static _Noreturn void done(unsigned s){exit((int)s);}
#endif
static unsigned long count;
#define CHECK(e) do{++count;if(!(e)){output("FAIL " #e " line ");number(__LINE__);output("\n");done(1);}}while(0)
#define RUN(f) do{unsigned long before=count;f();output("PASS " #f " ");number(count-before);output(" checks\n");}while(0)
static w16_vm vm;
static wm_state wm;
static ug_state ug;
static uint8_t arena[196608],stack[65536],data[65536],code[32];
static uint16_t cs,ss,ds,user,gdi,task;
enum{W=24,H=20,P=28,CW=8,CH=6,CP=10};
static uint32_t fb[2+H*P],app[2+CH*CP],mem[2+CH*CP];
static uint16_t parent,child,sibling,dc;
static wm_handle hp,hc,hs;
static void zero8(void *buf,size_t n){volatile uint8_t *b=buf;for(size_t i=0;i<n;++i)b[i]=0;}
static bool str_eq(const char *a,const char *b){if(!a||!b)return false;while(*a&&*b)if(*a++!=*b++)return false;return *a==*b;}
static void p16(uint8_t *p,uint16_t n){p[0]=(uint8_t)n;p[1]=(uint8_t)(n>>8);}
static uint16_t g16(const uint8_t *p){return (uint16_t)(p[0]|((uint16_t)p[1]<<8));}
static bool regs_eq(const w16_regs *a,const w16_regs *b){
    return a->ax==b->ax && a->dx==b->dx && a->ss==b->ss && a->ds==b->ds &&
           a->sp==b->sp && a->ip==b->ip && a->cs==b->cs;
}
static wm_surface backing(void){return (wm_surface){app+1,CH*CP,CP,CW,CH};}
static wm_surface standalone(void){return (wm_surface){mem+1,CH*CP,CP,CW,CH};}
static wm_handle win(wm_handle p,wm_rect r,uint32_t color,uint32_t flags){
    wm_info d={p,r,color,flags,0};wm_handle h=0;CHECK(wm_create(&wm,&d,&h)==WM_OK);return h;
}
static void fresh(void){
    zero8(data,sizeof data);zero8(stack,sizeof stack);zero8(code,sizeof code);
    CHECK(w16_init(&vm,arena,sizeof arena)==W16_OK);
    cs=w16_seg_bind(&vm,code,sizeof code,W16_SEG_READ|W16_SEG_EXEC);
    ss=w16_seg_bind(&vm,stack,sizeof stack,W16_SEG_READ|W16_SEG_WRITE);
    ds=w16_seg_bind(&vm,data,sizeof data,W16_SEG_READ|W16_SEG_WRITE);
    CHECK(cs && ss && ds);
    user=w16_module_add(&vm,"USER");gdi=w16_module_add(&vm,"GDI");
    uint16_t a=w16_module_add(&vm,"TEST"),ins=w16_instance_add(&vm,a,ds);
    task=w16_task_add(&vm,ins);CHECK(user && gdi && task && w16_task_switch(&vm,task)==W16_OK);
    for(size_t i=0;i<sizeof(fb)/sizeof(*fb);++i)fb[i]=0x12345678;
    for(size_t i=0;i<sizeof(app)/sizeof(*app);++i)app[i]=mem[i]=0xabcdef;
    wm_surface s={fb+1,H*P,P,W,H};
    CHECK(wm_init(&wm,&s,0)==WM_OK && ug_init(&ug,&vm,&wm));
    CHECK(ug_install(&ug,user,gdi)==W16_OK);
    hp=win(0,(wm_rect){1,2,9,8},0x100,WM_VISIBLE|WM_FOCUSABLE);
    hc=win(hp,(wm_rect){1,1,3,3},0x200,WM_VISIBLE|WM_FOCUSABLE);
    hs=win(0,(wm_rect){13,2,18,8},0x300,WM_FOCUSABLE);
    parent=ug_bind_window(&ug,hp);child=ug_bind_window(&ug,hc);sibling=ug_bind_window(&ug,hs);
    s=backing();dc=ug_bind_dc(&ug,parent,&s);
    CHECK(parent && child && sibling && dc && parent!=dc);
}
typedef struct {uint32_t val;unsigned bytes;} arg;
#define WORD(v) ((arg){(uint16_t)(v),2})
#define LONG(v) ((arg){(uint32_t)(v),4})
/* Push far return and Pascal arguments in reverse source order at SS:SP. */
static w16_regs call(uint16_t m,uint16_t ord,const char *name,const arg *a,size_t n,w16_err expected){
    uint16_t pos=0x3000;p16(stack+pos,7);p16(stack+pos+2,cs);unsigned end=pos+4u;
    for(size_t i=n;i>0;){
        --i;p16(stack+end,(uint16_t)a[i].val);end+=2u;
        if(a[i].bytes==4){p16(stack+end,(uint16_t)(a[i].val>>16));end+=2u;}
    }
    w16_regs r={0xaaaa,0xbbbb,ss,pos,0xfafa,0xdddd,ds};
    w16_regs before=r;
    w16_err e=name?w16_dispatch_name(&vm,&r,m,name):w16_dispatch_ord(&vm,&r,m,ord);
    CHECK(e==expected);
    if(expected==W16_OK)CHECK(r.ip==7 && r.cs==cs && r.sp==end && r.ss==ss && r.ds==ds);
    else CHECK(regs_eq(&r,&before));
    return r;
}
static uint32_t rval(w16_regs r){return (uint32_t)r.ax|((uint32_t)r.dx<<16);}
static uint16_t u1(uint16_t no,uint16_t h){return call(user,no,NULL,(arg[]){WORD(h)},1,W16_OK).ax;}
static uint16_t uv(uint16_t no,uint16_t h,int val){return call(user,no,NULL,(arg[]){WORD(h),WORD(val)},2,W16_OK).ax;}
static uint32_t lineop(uint16_t no,uint16_t h,int x,int y){
    return rval(call(gdi,no,NULL,(arg[]){WORD(h),WORD(x),WORD(y)},3,W16_OK));
}
static uint32_t setpixel(uint16_t h,int x,int y,uint32_t col){
    return rval(call(gdi,31,NULL,(arg[]){WORD(h),WORD(x),WORD(y),LONG(col)},4,W16_OK));
}
static void user_semantics(void){
    fresh();
    CHECK(ug_bind_window(&ug,hp)==parent && ug_native_window(&ug,parent)==hp);
    CHECK(u1(47,parent)==1 && u1(47,dc)==0 && u1(47,0)==0);
    data[8]=42;data[17]=79;
    w16_regs r=call(user,0,"GetClientRect",(arg[]){WORD(parent),LONG(w16_ptr(ds,9))},2,W16_OK);
    CHECK(r.ax==0xaaaa && r.dx==0xbbbb);
    CHECK(!g16(data+9) && !g16(data+11) && g16(data+13)==CW && g16(data+15)==CH && data[8]==42 && data[17]==79);
    const char title[]="Desk example";
    for(size_t i=0;i<sizeof(title);++i)data[30+i]=(uint8_t)title[i];
    call(user,37,NULL,(arg[]){WORD(parent),LONG(w16_ptr(ds,30))},2,W16_OK);
    CHECK(str_eq(ug_title(&ug,parent),title));
    data[30]='x';CHECK(str_eq(ug_title(&ug,parent),title));
    CHECK(uv(42,sibling,8)==0 && wm_get_focus(&wm)==0);
    CHECK(uv(42,sibling,5)==1 && wm_get_focus(&wm)==hs);
    wm_message e;CHECK(wm_poll(&wm,&e)==WM_OK && e.kind==WM_EV_FOCUS_IN && e.target==hs);
    CHECK(uv(42,sibling,0)==1 && wm_get_focus(&wm)==0 && uv(42,sibling,0)==0);
    for(unsigned i=0;i<WM_QUEUE_CAPACITY;++i){
        /* One pending focus-out notification makes capacity one less. */
        if(wm_pending(&wm)==WM_QUEUE_CAPACITY)break;
        CHECK(wm_post(&wm,hp,i,0)==WM_OK);
    }
    call(user,42,NULL,(arg[]){WORD(sibling),WORD(5)},2,W16_E_BUSY);
    wm_info d;CHECK(wm_query(&wm,hs,&d)==WM_OK && !(d.flags&WM_VISIBLE));
    call(user,42,NULL,(arg[]){WORD(parent),WORD(3)},2,W16_E_UNSUPPORTED);
    CHECK(u1(53,parent)==1 && u1(47,parent)==0 && u1(47,child)==0 && u1(53,parent)==0);
    CHECK(!ug_title(&ug,parent) && !ug_native_window(&ug,child) && setpixel(dc,0,0,0)==UG_COLOR_INVALID);
    wm_handle newer=win(0,(wm_rect){1,2,9,8},0,WM_VISIBLE);
    uint16_t next=ug_bind_window(&ug,newer);CHECK(next && next!=parent && next!=child && next!=dc);
    CHECK(!u1(47,parent));
}
static void invalid_memory(void){
    fresh();const char title[]="fixed";
    for(size_t i=0;i<sizeof title;++i)data[10+i]=(uint8_t)title[i];
    call(user,37,NULL,(arg[]){WORD(parent),LONG(w16_ptr(ds,10))},2,W16_OK);
    /* Unmapped selector, non-writable executable segment, tail overrun. */
    call(user,33,NULL,(arg[]){WORD(parent),LONG(w16_ptr(0,20))},2,W16_E_SELECTOR);
    call(user,33,NULL,(arg[]){WORD(parent),LONG(w16_ptr(cs,0))},2,W16_E_ACCESS);
    for(unsigned i=65530;i<65536;++i)data[i]=0x53;
    call(user,33,NULL,(arg[]){WORD(parent),LONG(w16_ptr(ds,65530))},2,W16_E_BOUNDS);
    for(unsigned i=65530;i<65536;++i)CHECK(data[i]==0x53);
    call(user,37,NULL,(arg[]){WORD(parent),LONG(w16_ptr(ds,65530))},2,W16_E_BOUNDS);
    for(unsigned i=0;i<=UG_TITLE_MAX;++i)data[100+i]='x';
    call(user,37,NULL,(arg[]){WORD(parent),LONG(w16_ptr(ds,100))},2,W16_E_STRING);
    CHECK(str_eq(ug_title(&ug,parent),title));
    call(user,37,NULL,(arg[]){WORD(dc),LONG(w16_ptr(ds,30))},2,W16_E_HANDLE);
    call(user,33,NULL,(arg[]){WORD(dc),LONG(w16_ptr(ds,9))},2,W16_E_HANDLE);
}
static bool glyph(void *ctx,uint32_t cp,wm_glyph *g){
    (void)ctx;
    if(cp!='A')return false;
    g->w=3;g->h=2;g->advance=4;g->rows[0]=7;g->rows[1]=5;return true;
}
static void drawing_and_pixels(void){
    fresh();CHECK(ug_dc_colors(&ug,dc,0x112233,0x445566,0x778899));
    CHECK(!ug_dc_colors(&ug,dc,0,0,0x1000000));
    CHECK(lineop(20,dc,0,0)==0);
    CHECK((uint16_t)lineop(19,dc,4,0)==1);
    for(int x=0;x<CW;++x)CHECK(app[1+x]==(x<4?0x112233u:0xabcdefu));
    CHECK(lineop(20,dc,-3,-5)==4);
    CHECK(lineop(20,dc,0,0)==0xfffbfffdu);
    CHECK(lineop(19,dc,0,0)==UINT32_C(0xbbbb0001) && app[1]==0x112233);
    CHECK(setpixel(dc,4,0,0x112233)==0x112233 && app[1+4]==0x332211);
    CHECK(setpixel(dc,-1,0,1)==UG_COLOR_INVALID && setpixel(dc,CW,0,1)==UG_COLOR_INVALID &&
          setpixel(dc,0,0,0x1000000)==UG_COLOR_INVALID);
    CHECK(call(gdi,27,NULL,(arg[]){WORD(dc),WORD(2),WORD(1),WORD(7),WORD(5)},5,W16_OK).ax==1);
    for(int y=1;y<5;++y)for(int x=2;x<7;++x)
        CHECK(app[1+y*CP+x]==(y==1||y==4||x==2||x==6?0x112233u:0x445566u));
    data[13]='A';data[14]='A';data[15]=0xff;
    call(gdi,33,NULL,(arg[]){WORD(dc),WORD(0),WORD(0),LONG(w16_ptr(ds,13)),WORD(2)},5,W16_E_UNSUPPORTED);
    ug_set_font(&ug,glyph,NULL);
    call(gdi,33,NULL,(arg[]){WORD(dc),WORD(0),WORD(0),LONG(w16_ptr(ds,65535)),WORD(2)},5,W16_E_BOUNDS);
    call(gdi,33,NULL,(arg[]){WORD(dc),WORD(0),WORD(0),LONG(w16_ptr(ds,13)),WORD(3)},5,W16_E_UNSUPPORTED);
    CHECK(app[1]==0x112233); /* failed TextOut changed nothing */
    CHECK(call(gdi,0,"TextOut",(arg[]){WORD(dc),WORD(0),WORD(0),LONG(w16_ptr(ds,13)),WORD(2)},5,W16_OK).ax==1);
    CHECK(app[1]==0x778899 && app[1+CP+1]==0xabcdef && app[1+CP+6]==0x778899);
    CHECK(wm_render(&wm,ug_paint,&ug)==WM_OK);
    CHECK(fb[1+2*P+1]==0x778899 && fb[1+3*P+2]==0x200); /* child occludes backing */
    CHECK(wm_destroy(&wm,hc)==WM_OK && wm_render(&wm,ug_paint,&ug)==WM_OK);
    CHECK(fb[1+3*P+3]==0x778899);
    CHECK(wm_set_bounds(&wm,hp,(wm_rect){10,10,18,16})==WM_OK);
    CHECK(wm_render(&wm,ug_paint,&ug)==WM_OK && fb[1+10*P+10]==0x778899 && fb[1+2*P+1]==0);
    for(int y=0;y<CH;++y)for(int x=CW;x<CP;++x)CHECK(app[1+y*CP+x]==0xabcdef);
    for(int y=0;y<H;++y)for(int x=W;x<P;++x)CHECK(fb[1+y*P+x]==0x12345678);
    CHECK(app[0]==0xabcdef && app[CH*CP+1]==0xabcdef && fb[0]==0x12345678 && fb[H*P+1]==0x12345678);
}
static void lifetime_clock_and_quit(void){
    fresh();
    ug_set_ticks(&ug,UINT32_C(0xfffffffe));CHECK(rval(call(user,13,NULL,NULL,0,W16_OK))==UINT32_C(0xfffffffe));
    ug_set_ticks(&ug,7);CHECK(rval(call(user,13,NULL,NULL,0,W16_OK))==7);
    CHECK(call(user,6,NULL,(arg[]){WORD(-2)},1,W16_OK).ax==0xaaaa);
    call(user,6,NULL,(arg[]){WORD(17)},1,W16_OK);
    uint16_t codeout=0;CHECK(!ug_take_quit(&ug,(uint16_t)(task+1u),&codeout));
    CHECK(ug_take_quit(&ug,task,&codeout) && codeout==17 && !ug_take_quit(&ug,task,&codeout));
    wm_surface a=backing(),m=standalone();CHECK(!ug_bind_dc(&ug,0,&a) && !ug_bind_dc(&ug,parent,&m));
    CHECK(!ug_bind_dc(&ug,0,&wm.surface) && !ug_bind_dc(&ug,child,&m));
    CHECK(ug_release_dc(&ug,dc));CHECK(!ug_release_dc(&ug,dc));
    uint16_t renewed=ug_bind_dc(&ug,parent,&a);CHECK(renewed && renewed!=dc && setpixel(dc,0,0,0)==UG_COLOR_INVALID);
    uint16_t md=ug_bind_dc(&ug,0,&m);CHECK(md && md!=renewed && setpixel(md,1,2,0x11)==0x11 && mem[1+2*CP+1]==0x110000);
    CHECK(wm_destroy(&wm,hp)==WM_OK && !ug_native_window(&ug,parent) && !ug_native_window(&ug,child));
    CHECK(setpixel(renewed,0,0,0)==UG_COLOR_INVALID && setpixel(md,0,0,0)==0);
    /* IDs are never silently reused, including when a native slot frees up. */
    for(unsigned i=0;i<1000;++i){
        wm_handle h=win(0,(wm_rect){1,1,9,7},0,WM_VISIBLE);
        uint16_t k=ug_bind_window(&ug,h);CHECK(k && k>md && k>renewed);
        CHECK(ug_unbind_window(&ug,k) && !ug_native_window(&ug,k));
        CHECK(wm_destroy(&wm,h)==WM_OK);
    }
    ug.next_id=0xfffeu;uint16_t final=ug_bind_window(&ug,hs); /* already bound, still same */
    CHECK(final==sibling);
    wm_handle h=win(0,(wm_rect){1,1,9,7},0,WM_VISIBLE);
    CHECK(ug_bind_window(&ug,h)==0xfffeu && ug_unbind_window(&ug,0xfffeu));
    CHECK(!ug_bind_window(&ug,h));
}
static w16_err dummy(void *cookie,w16_vm *v,const w16_call *c,uint32_t *r){
    (void)cookie;(void)v;(void)c;*r=7;return W16_OK;
}
static void install_transaction(void){
    fresh();
    ug_state another;CHECK(ug_init(&another,&vm,&wm));
    CHECK(ug_install(&another,gdi,user)==W16_E_HANDLE);
    /* Remove this fixture's hooks and deliberately conflict midway in GDI. */
    const uint16_t usr[]={6,13,33,37,42,47,53},gd[]={19,20,27,31,33};
    for(size_t i=0;i<sizeof usr/sizeof *usr;++i)CHECK(w16_hook_remove(&vm,user,usr[i])==W16_OK);
    for(size_t i=0;i<sizeof gd/sizeof *gd;++i)CHECK(w16_hook_remove(&vm,gdi,gd[i])==W16_OK);
    CHECK(w16_hook_known(&vm,gdi,27,dummy,NULL)==W16_OK);
    CHECK(ug_install(&another,user,gdi)==W16_E_DUPLICATE);
    uint16_t ord=0;
    for(size_t i=0;i<sizeof usr/sizeof *usr;++i)CHECK(w16_export_resolve(&vm,user,NULL,usr[i],&ord)==W16_E_UNSUPPORTED);
    CHECK(w16_export_resolve(&vm,gdi,NULL,19,&ord)==W16_E_UNSUPPORTED);
    CHECK(w16_export_resolve(&vm,gdi,NULL,27,&ord)==W16_OK && ord==27);
    CHECK(w16_hook_remove(&vm,gdi,27)==W16_OK && ug_install(&another,user,gdi)==W16_OK);
    CHECK(w16_export_resolve(&vm,user,"MessageBox",0,&ord)==W16_E_UNSUPPORTED);
    CHECK(w16_export_resolve(&vm,user,"CreateWindow",0,&ord)==W16_E_UNSUPPORTED);
}
static void run(void){
    RUN(user_semantics);RUN(invalid_memory);RUN(drawing_and_pixels);RUN(lifetime_clock_and_quit);RUN(install_transaction);
    output("USERGDI_PASS ");number(count);output(" checks\n");
}
#ifdef UG_BARE
void ug_probe(void){run();done(0);}
#else
int main(void){run();return 0;}
#endif
