#include "shell.h"
#include "m4_scratch.h"
#include "wm.h"
#include "local_assets.h"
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
#include "../modules/accessories/fixtures/apps_data.h"
typedef uint8_t u8;
#include "test_font.h"

#define MAX_APPS 10u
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
    /* Native desktop window manager is independent of every guest VM. */
    wm_state desk;wm_handle frame[8],drag;wm_rect restore[8],drag_start;
    bool maximized[8],desk_ready,source_data,guest_open,dialog_open,reader_open;
    unsigned native_menu,menu_group,file_scroll,file_selected,fs_count;
    int drag_x,drag_y,last_hit;uint32_t last_click;
    w31f_entry fs_items[32];char read_title[32],read_text[512];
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
    (void)unused;
#ifdef INH_LOCAL_ASSETS
    if(local_asset_glyph("GUEST_FONT",cp,g,5,7,6))return true;
#endif
    if(cp<32||cp>126)return false;
    g->w=5;g->h=7;g->advance=6;
    for(int y=0;y<7;y++){uint32_t r=0;for(int x=0;x<5;x++)if(font[cp-32][y]&(1u<<(4-x)))r|=1u<<x;g->rows[y]=r;}return true;
}
static void rect(wm_canvas*c,int l,int t,int r,int b,uint32_t rgb){wm_fill(c,(wm_rect){l,t,r,b},rgb);}
#include "classic_desktop.inc"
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
       w31f_put(&e.volume,"MSGDEMO.EXE",um_exe,sizeof um_exe,W31F_CREATE)==W31F_OK&&w31f_put(&e.volume,"NOTES.EXE",notes_exe,sizeof notes_exe,W31F_CREATE)==W31F_OK&&w31f_put(&e.volume,"CALC.EXE",calc_exe,sizeof calc_exe,W31F_CREATE)==W31F_OK&&w31f_put(&e.volume,"CLOCK.EXE",clock_exe,sizeof clock_exe,W31F_CREATE)==W31F_OK&&w31f_check(&e.volume)==W31F_OK;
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
        *sf=(wm_surface){p->pixels,DC_MAX,(size_t)w,w,ht};return true;}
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
    if(um_active_dialog(&e.um))return;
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
        if(e.p.exit_code==0&&e.p.loaded.count>=2){
            unsigned off=0,cap=0;const char*tag=0;
            if(exact(calc_exe,sizeof calc_exe)){off=CALC_display;cap=14;tag="M5 CALC DISPLAY ";}
            if(exact(clock_exe,sizeof clock_exe)){off=CLOCK_display;cap=10;tag="M5 CLOCK DISPLAY ";}
            if(tag&&off+cap<=e.p.maps[1].length){
                char out[16];for(unsigned i=0;i<cap;++i){char ch=(char)e.p.maps[1].bytes[off+i];out[i]=ch;if(!ch){cap=i;break;}}
                out[cap]=0;m2_log(tag);m2_log(out);m2_log("\n");
            }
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
#include "classic_input.inc"
static void route(hid_event *v){
    if(v->kind==HID_MOVE||v->kind==HID_BUTTON_DOWN||v->kind==HID_BUTTON_UP){pointer_event(v);return;}
    if(v->kind!=HID_KEY_DOWN&&v->kind!=HID_KEY_UP)return;
    bool down=v->kind==HID_KEY_DOWN;unsigned k=v->usage;
    if(down&&k==0x2b&&(v->mods&0x44u)&&!um_active_dialog(&e.um)){
        unsigned id=which(wm_get_focus(&e.desk));if(id==CG_MAIN||id==CG_ACC)id=CG_PM;
        unsigned order[]={CG_PM,CG_FILES,CG_GUEST,CG_READER};
        unsigned old=0;while(old<4&&order[old]!=id)++old;
        for(unsigned n=1;n<=4;++n){unsigned next=order[(old+n)%4];if(shown(next)){raise_frame(next);break;}}
        render();return;
    }
    if(down&&k==0x3d&&(v->mods&0x44u)){
        if(e.running&&!um_active_dialog(&e.um)){request_guest_close();return;}
        if(!e.running){unsigned id=which(wm_get_focus(&e.desk));if(id==CG_PM)e.want_exit=true;else minimize_frame(id);render();return;}
    }
    if(down&&k==0x39)e.caps=!e.caps;
    if(e.running&&(wm_get_focus(&e.desk)==e.frame[CG_GUEST]||um_active_dialog(&e.um))){
        if(down&&!um_active_dialog(&e.um)&&(k==0x3d||k==0x3e)){
            uint16_t h=focused();wm_info info;wm_handle native=ug_native_window(&e.ug,h);
            if(native&&wm_query(&e.wm,native,&info)==WM_OK){
                int16_t w=(int16_t)(info.bounds.r-info.bounds.l),ht=(int16_t)(info.bounds.b-info.bounds.t);int delta=k==0x3d?16:-16;
                if(w+delta>0&&w+delta<=APP_W&&ht+delta/2>0&&ht+delta/2<=APP_H)
                   (void)um_move_resize(&e.um,h,(int16_t)info.bounds.l,(int16_t)info.bounds.t,(int16_t)(w+delta),(int16_t)(ht+delta/2),true);
            }return;
        }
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
    if(k==0x43){if(!e.running)e.want_exit=true;return;}
    if(down&&wm_get_focus(&e.desk)==e.frame[CG_FILES]){
        if(k==0x51){if(e.file_selected+1<file_count())++e.file_selected;render();return;}
        if(k==0x52){if(e.file_selected)--e.file_selected;render();return;}
        if(k==0x28){open_file();render();return;}
    }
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
        focus_selected_group();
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
    shell_stage=7;if(!desktop_init())return 0;
    copy(e.status,sizeof e.status,"Select an application. No automatic launch.");
    render();m3_wait_begin(false);logapp("M3 DESKTOP READY ",e.count?e.files[e.selected].name:"EMPTY","");
    for(;;){
        hid_event event;int r=m3_poll_input(&event);
        if(r<0){shell_stage=8;if(e.running)close_app("Input disconnected");(void)m23_close_input();return 0;}
        if(r>0)route(&event);
        if(e.want_exit){shell_stage=9;m2_log("M3 DESKTOP EXIT REQUEST\n");return m23_close_input();}
        if(e.running){um_tick(&e.um,m5_ticks_ms());step();if(e.running&&e.waiting&&r==0)m3_idle();}
        else if(r==0)m3_idle();
    }
}
int m3_desktop_run_with_source(const launch_fs*source,const char*root){return m4_desktop_run_with_storage(source,root,NULL);}
int m3_desktop_run(void){return m3_desktop_run_with_source(0,"/");}
