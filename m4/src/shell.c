#include "shell.h"
#include "m4_scratch.h"
#include "wm.h"
#include "usergdi.h"
#include "user_msg.h"
#include "w16file.h"
#include "w31fat_ram.h"
#include "resapi.h"
#include "m23_input.h"
#include "hid_win16.h"
#include "mini_runtime.h"
#include "fixture.h"
#include "fileprobe_data.h"
#include "msgdemo_data.h"
#include "notes_data.h"
typedef uint8_t u8;
#include "test_font.h"

#define MAX_APPS 8u
#define MAX_CLIENTS 8u
#define APP_W 360
#define APP_H 240
#define DC_MAX (APP_W*APP_H)
#define BUDGET 128u
#define MAX_RUN 1000000u
#define SIZE(a) (sizeof(a)/sizeof((a)[0]))
typedef struct {uint16_t hwnd; uint32_t pixels[DC_MAX];} client;
static struct {
    app_process p;
    uint8_t arena[65536], heap[65536], image[65536], disk[128*1024], stage[4096], pool[8192];
    w31f_volume volume; struct w31f_ram ram; m4_scratch storage;
    launch_context launch;
    char root[LAUNCH_PATH_MAX+1u], active[13], last[13], status[64], detail[64];
    launch_entry files[MAX_APPS]; unsigned count,selected,scroll,launches;
    bool observed_dialog,want_exit,running,waiting,legacy,resource_registered,cleanup_error,show_preview;
    uint8_t key_owner[256]; bool caps;
    unsigned retired,preview_w,preview_h;
    uint16_t preview_hwnd,legacy_hwnd,legacy_dc;
    uint16_t mouse_hwnd; unsigned mouse_buttons; bool show_menu,system_menu; unsigned menu_index;
    int mouse_x,mouse_y,client_x,client_y; bool mouse_seen;
    ug_state ug; um_state um; resapi res; w16_file_state file;
    wm_state wm;
    client clients[MAX_CLIENTS]; uint32_t guest_fb[APP_W*APP_H],preview[APP_W*APP_H],fb[M3_W*M3_H];
} e;

static void copy(char *d,size_t n,const char*s){size_t i=0;if(!n)return;while(i+1<n&&s[i]){d[i]=s[i];++i;}d[i]=0;}
static void concat(char *d,size_t n,const char*s){size_t i=0;while(i<n&&d[i])++i;if(i<n)copy(d+i,n-i,s);}
static void udec(char *d,size_t n,unsigned v){
    char rev[16];unsigned i=0;do{rev[i++]=(char)('0'+v%10);v/=10;}while(v);
    size_t off=0;while(off+1<n&&i)d[off++]=rev[--i];if(n)d[off]=0;
}
static void logapp(const char *prefix,const char*name,const char*suffix){m2_log(prefix);m2_log(name);m2_log(suffix);m2_log("\n");}
static void wr(uint8_t *p,unsigned n){p[0]=(uint8_t)n;p[1]=(uint8_t)(n>>8);}
static bool glyph_fn(void *unused,uint32_t cp,wm_glyph *g){
    (void)unused;if(cp<32||cp>126)return false;
    g->w=5;g->h=7;g->advance=6;
    for(int y=0;y<7;y++){uint32_t r=0;for(int x=0;x<5;x++)if(font[cp-32][y]&(1u<<(4-x)))r|=1u<<x;g->rows[y]=r;}return true;
}
static void label(wm_canvas*c,int x,int y,const char*s,uint32_t color){
    uint32_t cp[54];size_t n=0;while(n<SIZE(cp)&&s[n]){cp[n]=(uint8_t)s[n];++n;}wm_text(c,x,y,cp,n,glyph_fn,0,color);
}
static void rect(wm_canvas*c,int l,int t,int r,int b,uint32_t rgb){wm_fill(c,(wm_rect){l,t,r,b},rgb);}
static void bevel(wm_canvas*c,int l,int t,int r,int b){
    rect(c,l,t,r,b,0xc0c0c0);wm_line(c,l,t,r-1,t,0xffffff);wm_line(c,l,t,l,b-1,0xffffff);
    wm_line(c,l,b-1,r-1,b-1,0x444444);wm_line(c,r-1,t,r-1,b-1,0x444444);
}
/* Identical viewport math for drawing and hit-testing. */
static bool viewport(wm_rect *r){
    if(!e.show_preview||!e.preview_w||!e.preview_h)return false;
    const unsigned w=152,h=94;
    unsigned outw=w,outh=e.preview_h*w/e.preview_w;if(outh>h){outh=h;outw=e.preview_w*h/e.preview_h;}
    if(!outh||!outw)return false;
    unsigned left=159+(w-outw)/2,top=92+(h-outh)/2;
    *r=(wm_rect){(int)left,(int)top,(int)(left+outw),(int)(top+outh)};return true;
}
static void draw_preview(wm_canvas*c){
    wm_rect r;if(!viewport(&r))return;
    wm_frame(c,(wm_rect){r.l-1,r.t-1,r.r+1,r.b+1},0x101010);
    for(int y=r.t;y<r.b;++y)for(int x=r.l;x<r.r;++x)
        wm_pixel(c,x,y,e.preview[((unsigned)(y-r.t)*e.preview_h/(unsigned)(r.b-r.t))*e.preview_w+(unsigned)(x-r.l)*e.preview_w/(unsigned)(r.r-r.l)]);
}
static void cursor(wm_canvas*c){
    if(!e.mouse_seen)return;
    const uint16_t edge[10]={1,3,7,15,31,63,127,31,27,19};
    for(int y=0;y<10;++y)for(int x=0;x<7;++x)if(edge[y]&(1u<<x)){
        bool ink=(x==0||!(edge[y]&(2u<<x))||y==9||!(edge[y+1]&(1u<<x)));
        wm_pixel(c,e.mouse_x+x,e.mouse_y+y,ink?0x101010:0xffffff);
    }
}
static uint16_t focused(void);
static bool hit(wm_rect r,int x,int y){return x>=r.l&&x<r.r&&y>=r.t&&y<r.b;}
static wm_rect dlg_control(const ui_dialog*d,const ui_control*t){
    return (wm_rect){40+t->x*240/d->w,58+t->y*116/d->h,
         40+(t->x+t->w)*240/d->w,58+(t->y+t->h)*116/d->h};
}
static void dialog_draw(wm_canvas*c,const ui_dialog*d){
    if(!d)return;
    bevel(c,33,40,287,194);
    rect(c,36,43,284,55,0x102e6f);label(c,42,45,d->title,0xffffff);
    if(d->box)label(c,45,75,d->text,0x101010);
    for(unsigned i=0;i<d->n;++i){
        const ui_control*t=&d->item[i];wm_rect r=dlg_control(d,t);
        if(t->kind==0x80){bevel(c,r.l,r.t,r.r,r.b);label(c,r.l+4,r.t+(r.b-r.t-7)/2,t->text,0x101010);}
        else if((t->style&31u)==3u){
            uint32_t px[256];if(um_icon(&e.um,t->id,0xc0c0c0,px))
                for(int y=0;y<16;++y)for(int x=0;x<16;++x)rect(c,r.l+2*x,r.t+2*y,r.l+2*x+2,r.t+2*y+2,px[y*16+x]);
        }else label(c,r.l,r.t,t->text,0x101010);
    }
}
static const ui_menu *current_menu(void){return e.running?um_window_menu(&e.um,focused(),e.system_menu):0;}
static bool menu_item_live(const ui_menu*m,unsigned i){return m&&i<m->count&&m->items[i].id&&!(m->items[i].flags&0x803);}
static void toggle_menu(bool sys){
    if(e.show_menu&&e.system_menu==sys)e.show_menu=false;
    else {e.system_menu=sys;e.show_menu=true;e.menu_index=0;
        const ui_menu*m=current_menu();if(!m){e.show_menu=false;return;}
        while(e.menu_index<m->count&&!menu_item_live(m,e.menu_index))++e.menu_index;
        if(e.menu_index==m->count)e.show_menu=false;}
}
static void menu_draw(wm_canvas*c,const ui_menu*m){
    if(!m)return;
    bevel(c,34,40,286,187);rect(c,37,43,283,55,0x102e6f);label(c,42,45,m->system?"System menu":"Application menu",0xffffff);
    for(unsigned i=0;i<m->count&&i<9;++i){int y=61+13*(int)i;const ui_item*t=&m->items[i];
        if(i==e.menu_index)rect(c,40,y-2,280,y+10,0x183a85);
        if(!t->id)wm_line(c,42,y+4,278,y+4,0x777777);
        else{label(c,44,y,t->group,0x303030);label(c,105,y,t->text,i==e.menu_index?0xffffff:menu_item_live(m,i)?0x111111:0x888888);}
    }
}
static void render(void){
    wm_canvas c;wm_surface sf={e.fb,M3_W*M3_H,M3_W,M3_W,M3_H};
    if(!wm_canvas_for(&c,&sf))return;
    rect(&c,0,0,M3_W,M3_H,0x147e85);
    bevel(&c,5,6,315,226);
    rect(&c,8,9,312,24,0x102e6f);
    label(&c,13,13,"inh Desk / Program Manager",0xffffff);
    bevel(&c,12,26,63,38);label(&c,20,28,e.running?"Stop":"Open",0x181818);
    bevel(&c,69,26,118,38);label(&c,79,28,"Exit",0x181818);
    if(e.running){bevel(&c,126,26,174,38);label(&c,132,28,"Menu",0x181818);bevel(&c,180,26,240,38);label(&c,186,28,"System",0x181818);}
    else {label(&c,126,29,m4_scratch_label(&e.storage),0x181818);label(&c,189,29,"ARM64 / Win16",0x181818);}
    if(e.running)label(&c,245,29,m4_scratch_label(&e.storage),0x181818);
    rect(&c,10,40,310,204,0x8c8c8c);
    bevel(&c,12,42,150,202);bevel(&c,153,42,308,202);
    rect(&c,15,45,147,59,0x434343);label(&c,19,49,"Programs",0xffffff);
    rect(&c,157,45,305,59,0x434343);label(&c,160,49,e.running?"Active application":"Application details",0xffffff);
    for(unsigned row=0;row<5&&row+e.scroll<e.count;++row){
        unsigned i=row+e.scroll;int y=63+(int)row*26;
        bool select=i==e.selected;
        rect(&c,17,y,145,y+24,select?0x183a85:0xdfdfdf);
        rect(&c,21,y+4,33,y+16,select?0xffefb8:0xffffff);
        wm_frame(&c,(wm_rect){21,y+4,33,y+16},0x222222);wm_line(&c,23,y+8,30,y+8,0x5b8590);wm_line(&c,23,y+11,30,y+11,0x5b8590);
        char name[16]={(char)('1'+i),' ',0};concat(name,sizeof name,e.files[i].name);
        label(&c,38,y+8,name,select?0xffffff:0x101010);
    }
    label(&c,160,65,e.running?e.active:e.count?e.files[e.selected].name:"No programs",0x101010);
    label(&c,160,77,e.running?"Keyboard goes to guest":"Enter to open",0x101010);
    rect(&c,158,88,306,191,0xb0b0b0);draw_preview(&c);
    if(!e.show_preview)label(&c,166,135,e.running?"Starting...":"Ready",0x333333);
    rect(&c,10,205,310,222,0xe6e6e6);
    label(&c,14,209,e.status,0x222222);
    rect(&c,0,229,320,240,0x083b46);
    label(&c,5,231,e.running?"Esc: stop guest     Input: guest":"Arrows / 1-8: select  Enter: open  F10: exit",0xffffff);
    if(e.show_menu)menu_draw(&c,current_menu());
    dialog_draw(&c,um_active_dialog(&e.um));
    cursor(&c);m3_present(e.fb,M3_W,M3_H);
}
static bool ram_prepare(bool examples,const persist_device*device){
    if(!m4_scratch_open(&e.storage,examples?NULL:device,e.disk,&e.volume,&e.ram))return false;
    m2_log("M4 SCRATCH MODE ");m2_log(m4_scratch_label(&e.storage));m2_log("\n");
    if(device&&e.storage.mode==M4_RAM_ONLY){m2_log("M4 SCRATCH FALLBACK ");m2_log(persist_status_name(e.storage.reason));m2_log("\n");}
    if(e.storage.mode==M4_PERSISTENT||e.storage.mode==M4_READ_ONLY){
        m2_log("M4 COLD SNAPSHOT LOADED\n");
        if(m4_scratch_fixture_log(&e.storage))m2_log("M4 COLD LOG.TXT EXACT ABCDWXYZIJKLMN\n");
        if(m4_scratch_fixture_notes(&e.storage))m2_log("M4 COLD NOTES.TXT EXACT HEX 6163\n");
    }
    if(!examples)return w31f_check(&e.volume)==W31F_OK;
    return w31f_put(&e.volume,"GDITEST.EXE",gdi_normal,sizeof gdi_normal,W31F_CREATE)==W31F_OK&&
       w31f_put(&e.volume,"FILEPROB.EXE",fileprobe,sizeof fileprobe,W31F_CREATE)==W31F_OK&&
       w31f_put(&e.volume,"MSGDEMO.EXE",um_exe,sizeof um_exe,W31F_CREATE)==W31F_OK&&w31f_put(&e.volume,"NOTES.EXE",notes_exe,sizeof notes_exe,W31F_CREATE)==W31F_OK&&w31f_check(&e.volume)==W31F_OK;
}
static bool list(void){
    size_t n=0,total=0;launch_entry all[MAX_APPS];
    if(launch_list(&e.launch,e.root,all,SIZE(all),&n,&total)!=LAUNCH_OK||total>SIZE(all))return false;
    e.count=0;for(size_t i=0;i<n;++i)if(!(all[i].flags&LAUNCH_DIRECTORY))e.files[e.count++]=all[i];
    for(unsigned i=1;i<e.count;++i){launch_entry v=e.files[i];unsigned j=i;
        while(j&&strcmp(e.files[j-1].name,v.name)>0){e.files[j]=e.files[j-1];--j;}e.files[j]=v;}
    if(e.selected>=e.count)e.selected=0;
    if(e.scroll>e.selected)e.scroll=e.selected;
    return true;
}
static bool lend(void *ctx,uint16_t h,int16_t w,int16_t ht,wm_surface *sf){
    (void)ctx;if(!h||w<=0||ht<=0||w>APP_W||ht>APP_H)return false;
    for(unsigned i=0;i<MAX_CLIENTS;++i)if(!e.clients[i].hwnd){
        client *p=&e.clients[i];p->hwnd=h;for(unsigned k=0;k<(unsigned)w*(unsigned)ht;++k)p->pixels[k]=0xf2f1df;
        *sf=(wm_surface){p->pixels,(size_t)w*(size_t)ht,(size_t)w,w,ht};return true;}
    return false;
}
static void release(void *ctx,uint16_t h){(void)ctx;for(unsigned i=0;i<MAX_CLIENTS;++i)if(h&&e.clients[i].hwnd==h){e.clients[i].hwnd=0;return;}e.cleanup_error=true;}
static w16_err config(void *ctx,w16_vm *vm){
    (void)ctx;wm_surface sf={e.guest_fb,SIZE(e.guest_fb),APP_W,APP_W,APP_H};
    if(wm_init(&e.wm,&sf,0x666666)!=WM_OK||!ug_init(&e.ug,vm,&e.wm))return W16_E_ARGUMENT;
    uint16_t user=w16_module_add(vm,"USER"),gdi=w16_module_add(vm,"GDI");if(!user||!gdi)return w16_last_error(vm);
    w16_err r=ug_install(&e.ug,user,gdi);if(r!=W16_OK)return r;
    ug_set_font(&e.ug,glyph_fn,0);ug_set_ticks(&e.ug,0x12345678);
    r=w16_file_attach(&e.file,vm,&e.volume,e.stage,sizeof e.stage);if(r!=W16_OK)return r;
    r=res_init(&e.res,vm,e.pool,sizeof e.pool);if(r!=W16_OK)return r;
    r=res_install(&e.res);if(r!=W16_OK)return r;
    return um_install(&e.um,&e.p,&e.ug,(um_surfaces){lend,release,0});
}
static void cleanup(void *ctx,w16_vm *vm){
    (void)ctx;(void)vm;
    um_cleanup(&e.um);
    if(e.legacy_hwnd){
        wm_handle h=ug_native_window(&e.ug,e.legacy_hwnd);
        if(e.legacy_dc&&!ug_release_dc(&e.ug,e.legacy_dc))e.cleanup_error=true;
        if(!ug_unbind_window(&e.ug,e.legacy_hwnd)||wm_destroy(&e.wm,h)!=WM_OK)e.cleanup_error=true;
        release(0,e.legacy_hwnd);e.legacy_hwnd=e.legacy_dc=0;
    }
    if(e.resource_registered&&res_unregister(&e.res,e.p.module)!=W16_OK)e.cleanup_error=true;
    e.resource_registered=false;
    if(e.res.installed&&res_uninstall(&e.res)!=W16_OK)e.cleanup_error=true;
    if(e.file.installed&&w16_file_detach(&e.file)!=W16_OK)e.cleanup_error=true;
    for(unsigned i=0;i<MAX_CLIENTS;++i)if(e.clients[i].hwnd)e.cleanup_error=true;
}
static uint16_t focused(void){
    wm_handle native=wm_get_focus(&e.wm);
    if(native)for(unsigned i=0;i<UM_WINDOWS;++i)if(e.um.wins[i].hwnd&&e.um.wins[i].native==native&&!e.um.wins[i].dying)return e.um.wins[i].hwnd;
    for(unsigned i=0;i<UM_WINDOWS;++i)if(e.um.wins[i].hwnd&&!e.um.wins[i].dying){
        wm_info info;if(wm_query(&e.wm,e.um.wins[i].native,&info)==WM_OK&&(info.flags&WM_VISIBLE))return e.um.wins[i].hwnd;}
    return 0;
}
static void snapshot(void){
    uint16_t h=e.legacy_hwnd?e.legacy_hwnd:focused();wm_rect r,v;
    if(!h)return;
    wm_handle native=ug_native_window(&e.ug,h);
    if(!native||wm_screen_bounds(&e.wm,native,&r,&v)!=WM_OK||wm_render(&e.wm,ug_paint,&e.ug)!=WM_OK)return;
    if(v.l<0||v.t<0||v.r>APP_W||v.b>APP_H||v.l>=v.r||v.t>=v.b)return;
    e.preview_w=(unsigned)(v.r-v.l);e.preview_h=(unsigned)(v.b-v.t);
    e.client_x=v.l-r.l;e.client_y=v.t-r.t;
    for(unsigned y=0;y<e.preview_h;++y)for(unsigned x=0;x<e.preview_w;++x)
        e.preview[y*e.preview_w+x]=e.guest_fb[(y+(unsigned)v.t)*APP_W+x+(unsigned)v.l];
    e.show_preview=true;e.preview_hwnd=h;
}
static bool legacy_setup(void){
    /* Exact original GDITEST fixture alone has documented pre-provided handles. */
    if(e.launch.loaded!=sizeof gdi_normal||memcmp(e.launch.image,gdi_normal,sizeof gdi_normal))return true;
    wm_info info={0,{54,44,174,100},0xf2f1df,WM_FOCUSABLE,0};wm_handle native;
    if(wm_create(&e.wm,&info,&native)!=WM_OK)return false;
    uint16_t h=ug_bind_window(&e.ug,native);if(!h){(void)wm_destroy(&e.wm,native);return false;}
    e.legacy_hwnd=h;wm_surface sf;
    if(!lend(0,h,120,56,&sf)){(void)ug_unbind_window(&e.ug,h);(void)wm_destroy(&e.wm,native);e.legacy_hwnd=0;return false;}
    e.legacy_dc=ug_bind_dc(&e.ug,h,&sf);
    if(!e.legacy_dc||!ug_dc_colors(&e.ug,e.legacy_dc,0x203e46,0x8bc4cf,0x203e46))return false;
    uint8_t bytes[4];wr(bytes,h);wr(bytes+2,e.legacy_dc);
    if(w16_mem_write(&e.p.vm,w16_ptr(e.p.loaded.ds,0),bytes,4)!=W16_OK)return false;
    e.legacy=true;return true;
}
static void close_app_result(const char *why,bool normal){
    copy(e.last,sizeof e.last,e.active);copy(e.status,sizeof e.status,e.last);concat(e.status,sizeof e.status,": ");concat(e.status,sizeof e.status,why);
    bool ok=launch_close(&e.launch)==LAUNCH_OK&&!e.cleanup_error&&!e.wm.count&&e.p.state==APP_EMPTY;
    e.show_menu=false;e.observed_dialog=false;e.mouse_hwnd=0;e.mouse_buttons=0;e.running=e.waiting=e.legacy=false;e.active[0]=0;memset(e.key_owner,0,sizeof e.key_owner);
    m4_finish saved=m4_scratch_finish(&e.storage,normal&&ok);
    if(!ok||saved==M4_FINISH_BROKEN){copy(e.status,sizeof e.status,"Task cleanup/storage failure");logapp("M3 ERROR ",e.last," cleanup");e.want_exit=true;return;}
    if(saved==M4_FINISH_SAVED){m2_log("M4 SNAPSHOT COMMIT PASS\n");concat(e.status,sizeof e.status," / Saved");}
    else if(saved==M4_FINISH_UNSAVED){
        m2_log("M4 SAVE FAILED - RAM RETAINED ");m2_log(persist_status_name(e.storage.reason));m2_log("\n");
        concat(e.status,sizeof e.status," / NOT SAVED");
    }else if(saved==M4_FINISH_RAM)concat(e.status,sizeof e.status," / RAM only");
    else if(saved==M4_FINISH_ROLLBACK){
        m2_log("M4 GUEST CHANGES ROLLED BACK - NO DISK WRITE\n");
        if(normal)concat(e.status,sizeof e.status," / rolled back");
    }
    logapp("M3 RETURN ",e.last," resources released");
    if(!list())copy(e.status,sizeof e.status,"Catalog unavailable");
    render();m3_wait_begin(false);logapp("M3 DESKTOP READY ", e.count?e.files[e.selected].name:"EMPTY","");
}
static void close_app(const char *why){close_app_result(why,false);}
static bool open_selected(void){
    if(e.running||e.launch.active||!e.count||e.selected>=e.count)return false;
    const char*name=e.files[e.selected].name;char path[LAUNCH_PATH_MAX+1u]={0};
    copy(path,sizeof path,e.root);size_t n=strlen(path),m=strlen(name);
    if(n+m+2>sizeof path)return false;
    if(n&&path[n-1]!='/')concat(path,sizeof path,"/");
    concat(path,sizeof path,name);copy(e.active,sizeof e.active,name);
    e.cleanup_error=false;e.show_preview=false;e.preview_hwnd=0;e.retired=0;
    e.legacy=false;e.waiting=false;memset(e.key_owner,0,sizeof e.key_owner);
    if(!m4_scratch_begin(&e.storage)){copy(e.status,sizeof e.status,"Scratch check failed");e.active[0]=0;return false;}
    app_services srv={config,cleanup,0};launch_status r=launch_open(&e.launch,path,&srv);
    if(r!=LAUNCH_OK){if(m4_scratch_finish(&e.storage,false)==M4_FINISH_BROKEN)e.want_exit=true;logapp("M3 REJECT ",name," load failed");copy(e.status,sizeof e.status,"Cannot open selected executable");e.active[0]=0;return false;}
    e.running=true;++e.launches;logapp("M3 LAUNCH ",e.active,"");
    if(res_register(&e.res,e.p.module,&e.p.image)!=W16_OK){close_app("resource setup failed");return false;}
    e.resource_registered=true;e.um.caps_on=e.caps;
    if(!legacy_setup()){close_app("legacy resource setup failed");return false;}
    copy(e.status,sizeof e.status,"Application running");render();return true;
}
static bool exact(const uint8_t*p,size_t n){return e.launch.loaded==n&&!memcmp(e.launch.image,p,n);}
static unsigned get(unsigned off){
    if(e.p.loaded.count<2||off+2>e.p.maps[1].length)return 0;
    const uint8_t*b=e.p.maps[1].bytes+off;return b[0]|((unsigned)b[1]<<8);
}
static void step(void){
    if(!e.running)return;
    bool was_wait=e.waiting;uint32_t used=0;um_result s=um_run(&e.um,BUDGET,&used);
    e.retired+=used;
    const ui_dialog*d=um_active_dialog(&e.um);
    if(d&&!e.observed_dialog){logapp("M4 DIALOG ACTIVE ",d->title,"");e.observed_dialog=true;}
    if(!d&&e.observed_dialog){m2_log("M4 DIALOG CLOSED\n");e.observed_dialog=false;}
    if(s==UM_WAIT){
        e.waiting=true;
        if(!was_wait||used){snapshot();copy(e.status,sizeof e.status,"Application waiting for keyboard");render();}
        if(!was_wait){m3_wait_begin(true);logapp("M3 GUEST WAIT ",e.active,"");if(exact(um_exe,sizeof um_exe)&&e.show_preview&&e.preview_w==18&&e.preview_h==12&&e.preview[2*18+1]==0x332211) m2_log("M3 MSGDEMO REAL PAINT PASS\n");}
        return;
    }
    e.waiting=false;
    if(s==UM_SLICE){if(e.retired>=MAX_RUN)close_app("instruction limit");else snapshot();return;}
    if(s==UM_EXIT){
        snapshot();char status[64]="Exit ",n[16];udec(n,sizeof n,e.p.exit_code);concat(status,sizeof status,n);
        m2_log("M3 EXIT ");m2_log(e.active);m2_log(" ");m2_log(status);m2_log("\n");
        if(exact(um_exe,sizeof um_exe)&&e.p.exit_code==77&&get(12)==1&&get(14)==1&&get(40)==77){
            char hex[]="M3 GUEST WM_CHAR HEX 00\n";const char*d="0123456789ABCDEF";unsigned ch=get(16)&255u;
            hex[21]=d[ch>>4];hex[22]=d[ch&15];m2_log(hex);
        }
        if(exact(notes_exe,sizeof notes_exe)&&e.p.exit_code==0){
            uint8_t bytes[32];size_t n=0;if(w31f_read(&e.volume,"NOTES.TXT",0,bytes,sizeof bytes,&n)==W31F_OK){
               if(n==2&&bytes[0]=='a'&&bytes[1]=='c')m2_log("M4 NOTES SAVED HEX 6163\n");
               else m2_log("M4 NOTES SAVE VERIFIED IN RAM\n");
            }}
        if(exact(fileprobe,sizeof fileprobe)&&e.p.exit_code==42){
            uint8_t b[14];size_t got=0;w31f_entry ent;
            if(w31f_stat(&e.volume,"LOG.TXT",&ent)==W31F_OK&&ent.size==14&&w31f_read(&e.volume,"LOG.TXT",0,b,14,&got)==W31F_OK&&got==14&&!memcmp(b,"ABCDWXYZIJKLMN",14))
               m2_log("M3 FILEPROB RAM LOG VERIFIED\n");
        }
        close_app_result(status,true);return;
    }
    close_app("Guest fault");
}
static bool in(wm_rect r,int x,int y){return x>=r.l&&x<r.r&&y>=r.t&&y<r.b;}
static int clamp(int x,int lo,int hi){return x<lo?lo:x>hi?hi:x;}
static void pointer_event(hid_event *v){
    e.mouse_seen=true;e.mouse_x=clamp(v->x,0,(int)M3_W-1);e.mouse_y=clamp(v->y,0,(int)M3_H-1);
    bool down=v->kind==HID_BUTTON_DOWN,up=v->kind==HID_BUTTON_UP,left=v->button==1;
    int x=e.mouse_x,y=e.mouse_y;uint16_t msg=0x200;
    if(!e.running){
        if(down&&left){
            if(in((wm_rect){12,26,63,38},x,y)){(void)open_selected();}
            else if(in((wm_rect){69,26,118,38},x,y))e.want_exit=true;
            else if(x>=17&&x<145&&y>=63&&y<193&&(y-63)%26<24){
                unsigned i=e.scroll+(unsigned)(y-63)/26;
                if(i<e.count&&i!=e.selected){
                    e.selected=i;e.show_preview=false;copy(e.status,sizeof e.status,"Click Open or press Enter");
                    logapp("M3 SELECT ",e.files[i].name,"");
                }
            }
        }
        render();return;
    }
    const ui_dialog*d=um_active_dialog(&e.um);
    if(d){if(down&&left)for(unsigned i=0;i<d->n;++i)if(d->item[i].kind==0x80&&hit(dlg_control(d,&d->item[i]),x,y)){(void)um_dialog_command(&e.um,d->item[i].id);break;}render();return;}
    if(down&&left&&in((wm_rect){12,26,63,38},x,y)){uint16_t h=focused();if(h)(void)um_post(&e.um,h,UM_CLOSE,0,0);else close_app("Stopped by mouse");return;}
    if(down&&left&&in((wm_rect){126,26,174,38},x,y)){toggle_menu(false);render();return;}
    if(down&&left&&in((wm_rect){180,26,240,38},x,y)){toggle_menu(true);render();return;}
    if(e.show_menu){if(down&&left){const ui_menu*m=current_menu();unsigned i=y>=61?(unsigned)(y-61)/13:999;
        if(x>=40&&x<280&&menu_item_live(m,i))(void)um_menu_command(&e.um,focused(),e.system_menu,i);
        e.show_menu=false;}render();return;}
    uint16_t h=focused();wm_rect r;
    if(!h||h!=e.preview_hwnd||!viewport(&r)){render();return;}
    /* Keep a button's release paired with its down, even when leaving client. */
    unsigned bit=v->button==1?1u:v->button==2?2u:v->button==3?16u:0u;
    if(e.mouse_hwnd!=h){e.mouse_hwnd=h;e.mouse_buttons=0;}
    bool inside=in(r,x,y);
    if((!inside&&!e.mouse_buttons)||(down&&(!inside||!bit))||(up&&!(e.mouse_buttons&bit))){render();return;}
    if(down||up){
        if(down)e.mouse_buttons|=bit;else e.mouse_buttons&=~bit;
        msg=(uint16_t)((left?0x201:v->button==2?0x204:0x207)+(unsigned)up);
    }
    x=clamp(x,r.l,r.r-1);y=clamp(y,r.t,r.b-1);
    unsigned cx=(unsigned)e.client_x+(unsigned)(x-r.l)*e.preview_w/(unsigned)(r.r-r.l);
    unsigned cy=(unsigned)e.client_y+(unsigned)(y-r.t)*e.preview_h/(unsigned)(r.b-r.t);
    uint16_t wp=(uint16_t)e.mouse_buttons;if(v->mods&0x22u)wp|=4;if(v->mods&0x11u)wp|=8;
    if(!um_post(&e.um,h,msg,wp,cx|(cy<<16))){close_app("Pointer queue full");return;}
    m2_log("M3 POINTER ROUTED TO GUEST\n");render();
}
static void route(hid_event *v){
    if(v->kind==HID_MOVE||v->kind==HID_BUTTON_DOWN||v->kind==HID_BUTTON_UP){pointer_event(v);return;}
    if(v->kind!=HID_KEY_DOWN&&v->kind!=HID_KEY_UP)return;
    bool down=v->kind==HID_KEY_DOWN;unsigned k=v->usage;
    if(down&&k==0x39)e.caps=!e.caps;
    if(e.running){
        if(down&&!um_active_dialog(&e.um)&&(k==0x3b||k==0x3c)){toggle_menu(k==0x3c);render();return;}
        if(e.show_menu){
            if(down){const ui_menu*m=current_menu();
                if(k==0x29)e.show_menu=false;
                else if(k==0x28){if(menu_item_live(m,e.menu_index))(void)um_menu_command(&e.um,focused(),e.system_menu,e.menu_index);e.show_menu=false;}
                else if(m&&(k==0x51||k==0x52))for(unsigned n=0;n<m->count;++n){
                    e.menu_index=(e.menu_index+(k==0x51?1:m->count-1))%m->count;if(menu_item_live(m,e.menu_index))break;}
                render();}return;
        }
        if(down&&k==0x29&&!um_active_dialog(&e.um)){close_app("Stopped by Escape");return;}
        uint16_t vk=hid_vk_us(v->usage),h=focused();if(!vk||!h)return;
        if(!down&&!e.key_owner[k])return; /* release of shell's Enter stays with shell */
        if(!um_key(&e.um,h,down,vk,hid_keydata(v))){close_app("Message queue full");return;}
        e.key_owner[k]=(uint8_t)down;
        if(down)m2_log("M3 KEY ROUTED TO GUEST\n");
        /* Reset the waiting flag only on actual new input; step still validates CPU state. */
        return;
    }
    if(!down||v->mods)return;
    if(k==0x43){e.want_exit=true;return;}
    if(!e.count)return;
    unsigned old=e.selected;
    if(k==0x52||k==0x50)e.selected=e.selected?e.selected-1:e.count-1;
    else if(k==0x51||k==0x4f||k==0x2b)e.selected=(e.selected+1)%e.count;
    else if(k>=0x1e&&k<0x1e + e.count)e.selected=k-0x1e;
    else if(k==0x4a)e.selected=0;
    else if(k==0x4d)e.selected=e.count-1;
    else if(k==0x28){if(!open_selected())render();return;}
    else return;
    if(old!=e.selected){
        if(e.selected<e.scroll)e.scroll=e.selected;
        if(e.selected>=e.scroll+5)e.scroll=e.selected-4;
        e.show_preview=false;copy(e.status,sizeof e.status,"Ready - Enter opens selected app");
        render();logapp("M3 SELECT ",e.files[e.selected].name,"");
    }
}
static unsigned shell_stage;
unsigned m3_shell_stage(void){return shell_stage;}
int m4_desktop_run_with_storage(const launch_fs*source,const char*root,const persist_device*device){
    shell_stage=1;memset(&e,0,sizeof e);
    if(!ram_prepare(!source,device))return 0;
    shell_stage=2;if(app_init(&e.p,e.arena,sizeof e.arena,e.heap,sizeof e.heap)!=APP_OK)return 0;
    shell_stage=3;launch_fs f=source?*source:launch_fat_source(&e.volume);
    if(!root)root="/";
    if(strlen(root)>LAUNCH_PATH_MAX)return 0;
    copy(e.root,sizeof e.root,root);
    m2_log(source?"M3 SHELL SOURCE EXTERNAL; SEPARATE FAT SCRATCH\n":"M3 SHELL SOURCE RAM FAT\n");
    shell_stage=4;if(launch_init(&e.launch,&e.p,&f,e.image,sizeof e.image)!=LAUNCH_OK)return 0;
    shell_stage=5;if(!list())return 0;
    shell_stage=6;if(!m23_open_input())return 0;
    shell_stage=7;
    copy(e.status,sizeof e.status,"Select an application. No automatic launch.");
    render();m3_wait_begin(false);logapp("M3 DESKTOP READY ",e.count?e.files[e.selected].name:"EMPTY","");
    for(;;){
        hid_event event;int r=m3_poll_input(&event);
        if(r<0){shell_stage=8;if(e.running)close_app("Input disconnected");(void)m23_close_input();return 0;}
        if(r>0)route(&event);
        if(e.want_exit){shell_stage=9;m2_log("M3 DESKTOP EXIT REQUEST\n");return m23_close_input();}
        if(e.running){step();if(e.running&&e.waiting&&r==0)m3_idle();}
        else if(r==0)m3_idle();
    }
}
int m3_desktop_run_with_source(const launch_fs*source,const char*root){return m4_desktop_run_with_storage(source,root,NULL);}
int m3_desktop_run(void){return m3_desktop_run_with_source(0,"/");}
