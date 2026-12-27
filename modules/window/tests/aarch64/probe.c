#include "../../wm.h"
static wm_state ctx;
enum {W=32,H=16,P=36};
static uint32_t fb[2+H*P];
static unsigned long checks;
static void semihost(unsigned long op,const void *arg){
    register unsigned long x0 __asm__("x0")=op;
    register const void *x1 __asm__("x1")=arg;
    __asm__ volatile ("hlt #0xf000" : "+r"(x0) : "r"(x1) : "memory");
}
static _Noreturn void done(unsigned s){
    unsigned long why[2]={0x20026u,s};
    semihost(0x20,why);
    for(;;) __asm__ volatile ("wfe");
}
#define CHECK(expr) do{++checks;if(!(expr)){semihost(4,"WINDOW_ARM64_FAIL: " #expr "\n");done(1);}}while(0)
static void paint(void *p,wm_handle h,const wm_info *d,wm_canvas *c){
    (void)p;(void)h;
    if(d->tag==3) wm_line(c,0,0,3,3,42);
}
static void put_decimal(unsigned long n){
    char v[32];unsigned i=31;v[i]=0;
    do{v[--i]=(char)('0'+n%10);n/=10;}while(n);
    semihost(4,&v[i]);
}
void wm_probe(void){
    for(size_t i=0;i<sizeof(fb)/sizeof(*fb);++i) fb[i]=0x1234;
    wm_surface s={fb+1,H*P,P,W,H};CHECK(wm_init(&ctx,&s,0)==WM_OK);
    wm_handle a=0,b=0,c=0;uint32_t flags=WM_VISIBLE|WM_FOCUSABLE;
    wm_info d={0,{1,2,14,13},1,flags,1};CHECK(wm_create(&ctx,&d,&a)==WM_OK);
    d=(wm_info){0,{7,3,23,12},2,flags,2};CHECK(wm_create(&ctx,&d,&b)==WM_OK);
    d=(wm_info){a,{2,1,7,5},3,flags,3};CHECK(wm_create(&ctx,&d,&c)==WM_OK);
    CHECK(wm_render(&ctx,paint,0)==WM_OK);
    for(int y=0;y<H;++y)for(int x=0;x<W;++x){
        uint32_t v=0;
        if(x>=1 && x<14 && y>=2 && y<13) v=1;
        if(x>=3 && x<8 && y>=3 && y<7) v=(x==y)?42:3;
        if(x>=7 && x<23 && y>=3 && y<12) v=2;
        CHECK(fb[1+y*P+x]==v);
    }
    CHECK(wm_input_pointer(&ctx,WM_EV_BUTTON_DOWN,4,4,1,0)==WM_OK);
    wm_message e;CHECK(wm_poll(&ctx,&e)==WM_OK && e.kind==WM_EV_FOCUS_IN && e.target==c);
    CHECK(wm_poll(&ctx,&e)==WM_OK && e.kind==WM_EV_BUTTON_DOWN && e.x==1 && e.y==1);
    CHECK(wm_input_key(&ctx,true,99,2)==WM_OK);
    CHECK(wm_poll(&ctx,&e)==WM_OK && e.kind==WM_EV_KEY_DOWN && e.a==99 && e.b==2);
    CHECK(wm_at(&ctx,7,4)==c && wm_at(&ctx,8,4)==a);
    CHECK(wm_render(&ctx,paint,0)==WM_OK && fb[1+4*P+7]==3);
    CHECK(wm_destroy(&ctx,a)==WM_OK && wm_get_focus(&ctx)==0);
    CHECK(wm_render(&ctx,paint,0)==WM_OK && fb[1+4*P+7]==2);
    CHECK(wm_query(&ctx,c,&d)==WM_INVALID);
    wm_canvas cv;CHECK(wm_canvas_for(&cv,&s));
    wm_fill(&cv,(wm_rect){1,2,8,4},9);
    CHECK(wm_blit(&cv,3,3,&s,(wm_rect){1,2,8,4}) && fb[1+4*P+9]==9);
    for(int y=0;y<H;++y)for(int x=W;x<P;++x) CHECK(fb[1+y*P+x]==0x1234);
    CHECK(fb[0]==0x1234 && fb[1+H*P]==0x1234);
    semihost(4,"WINDOW_ARM64_PASS ");put_decimal(checks);semihost(4," guest checks\n");done(0);
}
