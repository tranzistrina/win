#include "app.h"
#include "../usergdi/usergdi.h"
#include "fixture.h"
#ifdef AARCH64_PROBE
#include "a64_runtime.h"
#define OUTPUT(s) probe_log(s)
#define CHECK(e) do{++checks;if(!(e))probe_fail(#e);}while(0)
#else
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define OUTPUT(s) fputs(s,stdout)
#define CHECK(e) do{++checks;if(!(e)){fprintf(stderr,"%s:%d: %s (%s phase %d NE %s ABI %s CPU %s cs:ip %04x:%04x)\n",__FILE__,__LINE__,#e,app_status_name(p.diag.status),(int)p.diag.phase,ne_status_name(p.diag.ne.code),w16_error_name(p.diag.abi),x86_result_name(p.diag.cpu),p.cpu.s[X86_CS],p.cpu.ip);exit(1);}}while(0)
#endif
static app_process p;
static ug_state api;
static wm_state wm;
static uint8_t arena[4096],heap[65536];
enum {W=80,H=54,P=86,CW=48,CH=36,CP=52,X=4,Y=5};
static uint32_t fb[2+H*P],app[2+CH*CP];
static const uint32_t guard=0xdededead,bg=0x304050,paper=0xeeddbb,pen=0x112233,brush=0x667788,ink=0x0b5394,childcolor=0x992233;
static wm_handle native,child;
static uint16_t hwnd,hdc;
static unsigned long checks;
static unsigned setups,cleanups;
static void num(unsigned long n){
    char v[32];unsigned i=31;v[i]=0;do{v[--i]=(char)('0'+n%10);n/=10;}while(n);OUTPUT(&v[i]);
}
#define RUN(f) do{unsigned long before=checks;f();OUTPUT("PASS " #f " ");num(checks-before);OUTPUT(" checks\n");}while(0)
static const uint8_t ga[]={14,17,17,31,17,17,17},gb[]={15,17,17,15,17,17,15};
/* Original minimal fixture font; each row LSB=leftmost pixel. */
static bool glyph(void *opaque,uint32_t cp,wm_glyph *g){
    (void)opaque;
    const uint8_t *rows=cp=='A'?ga:cp=='B'?gb:0;if(!rows)return false;
    g->w=5;g->h=7;g->advance=6;
    for(unsigned i=0;i<7;++i)g->rows[i]=rows[i];
    return true;
}
static void put16(uint8_t *b,uint16_t n){b[0]=(uint8_t)n;b[1]=(uint8_t)(n>>8);}
static uint16_t g16(const uint8_t *b){return (uint16_t)(b[0]|((uint16_t)b[1]<<8));}
static w16_err configure(void *ctx,w16_vm *vm){
    (void)ctx;++setups;
    CHECK(wm_init(&wm,&(wm_surface){fb+1,H*P,P,W,H},bg)==WM_OK && ug_init(&api,vm,&wm));
    uint16_t user=w16_module_add(vm,"USER"),gdi=w16_module_add(vm,"GDI");
    CHECK(user && gdi && ug_install(&api,user,gdi)==W16_OK);
    CHECK(wm_create(&wm,&(wm_info){0,{X,Y,X+CW,Y+CH},paper,WM_FOCUSABLE,0},&native)==WM_OK);
    CHECK(wm_create(&wm,&(wm_info){native,{25,13,31,18},childcolor,WM_VISIBLE,0},&child)==WM_OK);
    hwnd=ug_bind_window(&api,native);CHECK(hwnd);
    hdc=ug_bind_dc(&api,hwnd,&(wm_surface){app+1,CH*CP,CP,CW,CH});CHECK(hdc && hwnd!=hdc);
    CHECK(ug_dc_colors(&api,hdc,pen,brush,ink));
    ug_set_font(&api,glyph,NULL);ug_set_ticks(&api,0x76543210u);
    return W16_OK;
}
static void cleanup(void *ctx,w16_vm *vm){
    (void)ctx;(void)vm;++cleanups;
    wm_info d;if(wm_query(&wm,native,&d)==WM_OK)CHECK(wm_destroy(&wm,native)==WM_OK);
    CHECK(!ug_native_window(&api,hwnd));CHECK(!ug_release_dc(&api,hdc));
    native=child=0;hwnd=hdc=0;
}
static const app_services services={configure,cleanup,0};
static void fresh(void){
    for(size_t i=0;i<sizeof(fb)/sizeof(*fb);++i)fb[i]=guard;
    for(size_t i=0;i<sizeof(app)/sizeof(*app);++i)app[i]=guard;
    for(int y=0;y<CH;++y)for(int x=0;x<CW;++x)app[1+y*CP+x]=paper;
    CHECK(app_init(&p,arena,sizeof arena,heap,sizeof heap)==APP_OK);
}
static void loaded(const unsigned char *fixture,size_t size){
    CHECK(app_load(&p,fixture,size,"GDITEST",&services)==APP_OK);
    CHECK(p.import_count==11 && p.loaded.count==2 && p.image.segment_count==2);
    CHECK(p.cpu.s[X86_CS]==APP_FIRST_SEL && p.cpu.s[X86_DS]==APP_FIRST_SEL+8u);
    uint8_t ids[4];put16(ids,hwnd);put16(ids+2,hdc);
    CHECK(w16_mem_write(&p.vm,w16_ptr(p.loaded.ds,0),ids,sizeof ids)==W16_OK);
}
static app_status run(uint32_t quantum){
    for(unsigned k=0;k<256;++k){
        uint32_t used=UINT32_MAX;app_status s=app_run(&p,quantum,&used);
        CHECK(used<=quantum);
        if(s!=APP_BUDGET)return s;
        CHECK(used==quantum);
    }
    CHECK(0);return APP_E_STATE;
}
static uint32_t expected(int x,int y,bool text){
    uint32_t c=paper;
    if((y==3 && x>=2 && x<14) || (x==14 && y>=3 && y<12)) c=pen;
    if(x>=20 && x<38 && y>=7 && y<21)c=(x==20||x==37||y==7||y==20)?pen:brush;
    if(x==30 && y==4)c=0x332211;
    if(text && y>=24 && y<31){
        if(x>=4 && x<9 && (ga[y-24]&(1u<<(unsigned)(x-4))))c=ink;
        if(x>=10 && x<15 && (gb[y-24]&(1u<<(unsigned)(x-10))))c=ink;
    }
    return c;
}
static void check_paint(bool text,bool overlap){
    CHECK(wm_render(&wm,ug_paint,&api)==WM_OK);
    CHECK(!wm_damage(&wm,NULL));
    for(int y=0;y<H;++y)for(int x=0;x<W;++x){
        uint32_t want=bg;int lx=x-X,ly=y-Y;
        if(lx>=0 && lx<CW && ly>=0 && ly<CH){
            want=expected(lx,ly,text);
            if(overlap && lx>=25 && lx<31 && ly>=13 && ly<18)want=childcolor;
        }
        CHECK(fb[1+y*P+x]==want);
    }
    for(int y=0;y<CH;++y)for(int x=0;x<CW;++x)CHECK(app[1+y*CP+x]==expected(x,y,text));
}
static void guards(void){
    CHECK(fb[0]==guard && fb[H*P+1]==guard && app[0]==guard && app[CH*CP+1]==guard);
    for(int y=0;y<H;++y)for(int x=W;x<P;++x)CHECK(fb[1+y*P+x]==guard);
    for(int y=0;y<CH;++y)for(int x=CW;x<CP;++x)CHECK(app[1+y*CP+x]==guard);
}
#ifndef AARCH64_PROBE
static void save_image(void){
    unsigned long before=checks;
    FILE *f=fopen(".build/gditest.ppm","wb");CHECK(f);
    CHECK(fprintf(f,"P6\n%d %d\n255\n",W,H)>0);
    for(int y=0;y<H;++y)for(int x=0;x<W;++x){
        uint32_t c=fb[1+y*P+x];unsigned char rgb[3]={(unsigned char)(c>>16),(unsigned char)(c>>8),(unsigned char)c};
        CHECK(fwrite(rgb,1,3,f)==3);
    }
    CHECK(fclose(f)==0);checks=before;
}
#endif
static void normal(void){
    fresh();loaded(gdi_normal,sizeof gdi_normal);uint16_t sp=p.cpu.r[X86_SP];
    CHECK(run(3)==APP_STOP && p.state==APP_EXITED && p.exit_code==37 && p.api_calls==12);
    CHECK(p.cpu.r[X86_SP]==sp && p.slices>1);
    uint8_t result[36];CHECK(w16_mem_read(&p.vm,w16_ptr(p.loaded.ds,0),result,sizeof result)==W16_OK);
    CHECK(g16(result)==hwnd && g16(result+2)==hdc);
    CHECK(g16(result+4)==0 && g16(result+6)==0 && g16(result+8)==CW && g16(result+10)==CH);
    CHECK(g16(result+12)==0x3210 && g16(result+14)==0x7654); /* DX:AX uptime */
    CHECK(g16(result+16)==0 && g16(result+18)==1);         /* previously hidden, live window */
    CHECK(g16(result+20)==0 && g16(result+22)==0);         /* old current position */
    CHECK(g16(result+24)==1 && g16(result+26)==1 && g16(result+28)==1 && g16(result+34)==1);
    CHECK(g16(result+30)==0x2233 && g16(result+32)==0x11);  /* guest COLORREF */
    CHECK(!strcmp(ug_title(&api,hwnd),"Original GDI app"));
    CHECK(wm_get_focus(&wm)==native);
    wm_message e;CHECK(wm_poll(&wm,&e)==WM_OK && e.kind==WM_EV_FOCUS_IN && e.target==native);
    uint16_t code=0;CHECK(ug_take_quit(&api,p.guest_task,&code) && code==0x49 && !ug_take_quit(&api,p.guest_task,&code));
    check_paint(true,true);guards();
#ifndef AARCH64_PROBE
    save_image();
#endif
    CHECK(wm_destroy(&wm,child)==WM_OK);check_paint(true,false);guards();
    OUTPUT("  guest instructions=");num((unsigned long)p.instructions);OUTPUT("; API calls=");num((unsigned long)p.api_calls);OUTPUT("; slices=");num((unsigned long)p.slices);OUTPUT("\n");
    CHECK(app_unload(&p)==APP_OK && p.state==APP_EMPTY && setups==1 && cleanups==1);
}
static void badrect(void){
    fresh();loaded(gdi_badrect,sizeof gdi_badrect);
    CHECK(run(2)==APP_FAULT && p.state==APP_FAILED && p.api_calls==0 && p.diag.abi==W16_E_BOUNDS);
    uint8_t b[8];CHECK(w16_mem_read(&p.vm,w16_ptr(p.loaded.ds,4),b,sizeof b)==W16_OK);
    for(size_t i=0;i<sizeof b;++i)CHECK(b[i]==0xa5);
    CHECK(!strcmp(ug_title(&api,hwnd),"") && wm_get_focus(&wm)==0);
    CHECK(wm_render(&wm,ug_paint,&api)==WM_OK);
    for(int y=0;y<H;++y)for(int x=0;x<W;++x)CHECK(fb[1+y*P+x]==bg);
    for(int y=0;y<CH;++y)for(int x=0;x<CW;++x)CHECK(app[1+y*CP+x]==paper);
    uint16_t exit_code;CHECK(!ug_take_quit(&api,p.guest_task,&exit_code));guards();
    CHECK(app_unload(&p)==APP_OK && setups==2 && cleanups==2);
}
static void badtext(void){
    fresh();loaded(gdi_badtext,sizeof gdi_badtext);
    CHECK(run(7)==APP_FAULT && p.state==APP_FAILED && p.api_calls==10 && p.diag.abi==W16_E_BOUNDS);
    CHECK(!strcmp(ug_title(&api,hwnd),"Original GDI app"));
    uint16_t exit_code;CHECK(!ug_take_quit(&api,p.guest_task,&exit_code));
    check_paint(false,true);guards();
    CHECK(app_unload(&p)==APP_OK && setups==3 && cleanups==3);
}
static void badimport(void){
    fresh();CHECK(app_load(&p,gdi_badimport,sizeof gdi_badimport,"GDITEST",&services)==APP_E_IMPORTS);
    CHECK(p.state==APP_EMPTY && p.diag.abi==W16_E_UNSUPPORTED && setups==4 && cleanups==4);
    CHECK(!strcmp(p.diag.import_module,"USER") && !strcmp(p.diag.import_name,"Unavailable"));
    CHECK(!p.api_calls && !p.import_count && !p.loaded.maps);
    CHECK(wm_render(&wm,ug_paint,&api)==WM_OK);
    for(int y=0;y<H;++y)for(int x=0;x<W;++x)CHECK(fb[1+y*P+x]==bg);
    guards();
}
int main(void){
    RUN(normal);RUN(badrect);RUN(badtext);RUN(badimport);
    OUTPUT("GDIAPP_PASS ");num(checks);OUTPUT(" checks\n");return 0;
}
