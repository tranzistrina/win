/* M2.1: original guest EXEs loaded from RAM FAT using the reusable app runner. */
#include "app.h"
#include "wm.h"
#include "usergdi.h"
#include "w16file.h"
#include "w31fat_ram.h"
#include "resapi.h"
#include "fixture.h"
#include "fileprobe_data.h"
#include "guest.h"
#include "m23_input.h"
#include "boot_demo.h"
#include "msgdemo_data.h"
#include "mini_runtime.h"

typedef uint8_t u8;
#include "test_font.h"
#define CHECK(x) do { if(!(x)) { m2_log("M2 CHECK FAIL: " #x "\n"); return 0; } } while(0)
enum { DW=120,DH=56,DX=54,DY=44,DSK=256*512 };
typedef struct {
 app_process p;
 uint8_t arena[16384],heap[65536],disk[DSK],staging[4096],pool[4096],exe[4096];
 w31f_volume volume;struct w31f_ram ram;
 w16_file_state files;resapi resources;ug_state ug;
 wm_state window;wm_handle native;uint16_t hwnd,hdc;
 uint32_t fb[M2_FW*M2_FH],dc[DW*DH];unsigned cleanup_error;uint8_t resource_registered;
} env;
static env e;
static uint32_t msgshot[UM_DEMO_W*UM_DEMO_H];
static unsigned lew(const uint8_t *p){return (unsigned)p[0]+((unsigned)p[1]<<8);}
static uint32_t led(const uint8_t *p){return (uint32_t)lew(p)|((uint32_t)lew(p+2)<<16);}
static void wr(uint8_t *p,unsigned n){p[0]=(uint8_t)n;p[1]=(uint8_t)(n>>8);}
static void num(uint64_t n){char b[21];unsigned p=20;b[p]=0;do{b[--p]=(char)('0'+n%10);n/=10;}while(n);m2_log(b+p);}
static bool glyph_fn(void *unused,uint32_t cp,wm_glyph *g){
 (void)unused;if(cp<32||cp>126)return false;g->w=5;g->h=7;g->advance=6;
 for(int y=0;y<7;y++){uint32_t r=0;for(int x=0;x<5;x++)if(font[cp-32][y]&(1u<<(4-x)))r|=1u<<x;g->rows[y]=r;}return true;
}
static void label(wm_canvas *c,int x,int y,const char *s,uint32_t rgb){
 uint32_t cp[40];size_t n=0;while(n<40&&s[n]){cp[n]=(uint8_t)s[n];n++;}
 wm_text(c,x,y,cp,n,glyph_fn,0,rgb);
}
static int fat_prepare(void){
 memset(e.disk,0,sizeof e.disk);wr(e.disk+11,512);e.disk[13]=1;wr(e.disk+14,1);e.disk[16]=2;
 wr(e.disk+17,32);wr(e.disk+19,256);e.disk[21]=0xf0;wr(e.disk+22,1);wr(e.disk+510,0xaa55);
 e.disk[512]=0xf0;e.disk[513]=0xff;e.disk[514]=0xff;memcpy(e.disk+1024,e.disk+512,3);
 CHECK(w31f_ram_mount(&e.volume,&e.ram,e.disk,sizeof e.disk,-1,1)==W31F_OK);
 CHECK(e.volume.bits==12);
 CHECK(w31f_put(&e.volume,"GDITEST.EXE",gdi_normal,sizeof gdi_normal,W31F_CREATE)==W31F_OK);
 CHECK(w31f_put(&e.volume,"FILEPROB.EXE",fileprobe,sizeof fileprobe,W31F_CREATE)==W31F_OK);
 CHECK(w31f_put(&e.volume,"MSGDEMO.EXE",um_exe,sizeof um_exe,W31F_CREATE)==W31F_OK);
 CHECK(w31f_check(&e.volume)==W31F_OK);
 m2_log("M21 RAM FAT12 MOUNT AND FILES PASS (VOLATILE)\n");return 1;
}
static size_t read_exe(const char *path,const uint8_t *expected,size_t expected_n){
 w31f_entry ent;size_t n=0;
 if(w31f_stat(&e.volume,path,&ent)!=W31F_OK || ent.size!=expected_n ||
    ent.size>sizeof e.exe || w31f_read(&e.volume,path,0,e.exe,sizeof e.exe,&n)!=W31F_OK ||
    n!=expected_n || memcmp(e.exe,expected,n))return 0;
 return n;
}
static int finished(uint8_t code){
 for(unsigned i=0;i<512;i++){
  uint32_t used=0;app_status s=app_run(&e.p,3,&used);
  CHECK(used<=3);
  if(s==APP_BUDGET){CHECK(used==3);continue;}
  if(s!=APP_STOP){m2_log("M21 RUNTIME: ");m2_log(app_status_name(s));m2_log(" / ");m2_log(x86_result_name(e.p.diag.cpu));m2_log(" / ");m2_log(w16_error_name(e.p.diag.abi));m2_log("\n");return 0;}
  CHECK(e.p.exit_code==code && e.p.state==APP_EXITED && e.p.cpu.r[X86_SP]==e.p.loaded.stack.offset);
  m2_log("M21 APP EXIT ");num(code);m2_log(" INSTRUCTIONS ");num(e.p.instructions);
  m2_log(" SLICES ");num(e.p.slices);m2_log(" API CALLS ");num(e.p.api_calls);m2_log("\n");return 1;
 }
 return 0;
}
static w16_err files_setup(void *ctx,w16_vm *vm){
 (void)ctx;return w16_file_attach(&e.files,vm,&e.volume,e.staging,sizeof e.staging);
}
static void files_cleanup(void *ctx,w16_vm *vm){
 (void)ctx;if(e.files.installed && (e.files.vm!=vm || w16_file_detach(&e.files)!=W16_OK))e.cleanup_error=1;
}
static int file_test(void){
 size_t n=read_exe("FILEPROB.EXE",fileprobe,sizeof fileprobe);CHECK(n);
 app_services c={files_setup,files_cleanup,0};
 CHECK(app_load(&e.p,e.exe,n,"FILEPROBE",&c)==APP_OK);
 CHECK(e.p.import_count==6);CHECK(finished(42));CHECK(e.p.api_calls==10);
 uint8_t *d=e.p.maps[1].bytes;
 CHECK(lew(d)==5&&lew(d+2)==14&&led(d+4)==4&&lew(d+8)==4&&lew(d+10)==0);
 CHECK(lew(d+12)==6&&lew(d+14)==14&&lew(d+16)==65535&&lew(d+18)==0&&lew(d+20)==7);
 CHECK(!memcmp(d+0xc0,"ABCDWXYZIJKLMN",14));
 CHECK(app_unload(&e.p)==APP_OK&&!e.cleanup_error&&!e.files.installed);
 for(unsigned i=0;i<W16F_HANDLES;i++) CHECK(!e.files.handles[i].id);
 uint8_t buf[16];size_t got=0;w31f_entry ent;
 CHECK(w31f_stat(&e.volume,"LOG.TXT",&ent)==W31F_OK&&ent.size==14);
 CHECK(w31f_read(&e.volume,"LOG.TXT",0,buf,sizeof buf,&got)==W31F_OK&&got==14&&!memcmp(buf,"ABCDWXYZIJKLMN",14));
 CHECK(w31f_check(&e.volume)==W31F_OK);
 m2_log("M21 FILE API RAM FAT LOG.TXT=ABCDWXYZIJKLMN PASS\n");
 return 1;
}
static w16_err ui_setup(void *ctx,w16_vm *vm){
 (void)ctx;
 if(!ug_init(&e.ug,vm,&e.window))return W16_E_ARGUMENT;
 uint16_t u=w16_module_add(vm,"USER"),g=w16_module_add(vm,"GDI");
 if(!u||!g)return w16_last_error(vm);
 w16_err r=ug_install(&e.ug,u,g);if(r!=W16_OK)return r;
 r=res_init(&e.resources,vm,e.pool,sizeof e.pool);if(r!=W16_OK)return r;
 r=res_install(&e.resources);if(r!=W16_OK)return r;
 ug_set_font(&e.ug,glyph_fn,0);ug_set_ticks(&e.ug,0x12345678);
 return W16_OK;
}
static void ui_cleanup(void *ctx,w16_vm *vm){
 (void)ctx;(void)vm;
 if(e.resource_registered){
  if(res_unregister(&e.resources,e.p.module)!=W16_OK)e.cleanup_error=1;
  e.resource_registered=0;
 }
 if(e.resources.installed && res_uninstall(&e.resources)!=W16_OK)e.cleanup_error=1;
 memset(&e.ug,0,sizeof e.ug);
}
static int ui_test(size_t n){
 wm_surface sf={e.fb,M2_FW*M2_FH,M2_FW,M2_FW,M2_FH};CHECK(wm_init(&e.window,&sf,0x0080A580)==WM_OK);
 app_services c={ui_setup,ui_cleanup,0};
 app_status st=app_load(&e.p,e.exe,n,"GDITEST",&c);
 if(st!=APP_OK){
  m2_log("M21 APP LOAD REJECT: ");m2_log(app_status_name(st));m2_log(" / ");m2_log(ne_status_name(e.p.diag.ne.code));m2_log(" / ");m2_log(w16_error_name(e.p.diag.abi));m2_log("\n");
  if(e.p.state==APP_EMPTY && !e.p.import_count && !e.p.instructions && !e.p.api_calls &&
     !w16_mem_map(&e.p.vm,w16_ptr(APP_FIRST_SEL,0),1,W16_SEG_READ))
   m2_log("M21 APP ROLLBACK PASS (NO EXECUTION)\n");
  return 0;
 }
 CHECK(res_register(&e.resources,e.p.module,&e.p.image)==W16_OK);e.resource_registered=1;
 /* Until CreateWindow/GetDC are implemented, initialized resources are
    explicitly provided by the trusted application host. All drawing below
    must come from guest calls through usergdi. */
 wm_info in={.parent=WM_DESKTOP,.bounds={DX,DY,DX+DW,DY+DH},.color=0xf2f1df,.flags=WM_FOCUSABLE,.tag=1};
 CHECK(wm_create(&e.window,&in,&e.native)==WM_OK);
 e.hwnd=ug_bind_window(&e.ug,e.native);CHECK(e.hwnd);
 for(unsigned i=0;i<DW*DH;i++)e.dc[i]=0xf2f1df;
 wm_surface dc={e.dc,DW*DH,DW,DW,DH};e.hdc=ug_bind_dc(&e.ug,e.hwnd,&dc);CHECK(e.hdc);
 CHECK(ug_dc_colors(&e.ug,e.hdc,0x00203e46,0x008bc4cf,0x00203e46));
 uint8_t handles[4];wr(handles,e.hwnd);wr(handles+2,e.hdc);
 CHECK(w16_mem_write(&e.p.vm,w16_ptr(e.p.loaded.ds,0),handles,4)==W16_OK);
 m2_log("M21 APP LOAD PASS: RAM FAT NE -> app runtime\n");
 CHECK(finished(37));CHECK(e.p.api_calls==18&&e.p.import_count==17);
 const uint8_t *d=e.p.maps[1].bytes;
 CHECK(lew(d+4)==0&&lew(d+6)==0&&lew(d+8)==DW&&lew(d+10)==DH);
 CHECK(led(d+12)==0x12345678&&lew(d+16)==0&&lew(d+18)==1&&led(d+20)==0);
 CHECK(lew(d+24)==1&&lew(d+26)==1&&lew(d+28)==1&&led(d+30)==0x00112233&&lew(d+34)==1);
 CHECK(led(d+36)==w16_version(&e.p.vm)&&lew(d+40)!=0&&led(d+42)==6&&lew(d+46)!=0&&lew(d+50)!=0);
 CHECK(lew(d+52)==0x4b4f&&lew(d+54)==0&&!w16_mem_map(&e.p.vm,w16_ptr(lew(d+50),0),1,W16_SEG_READ));
 CHECK(!strcmp(ug_title(&e.ug,e.hwnd),"Original GDI app"));
 uint16_t quit=0;CHECK(ug_take_quit(&e.ug,e.p.guest_task,&quit)&&quit==0x49);
 CHECK(wm_get_focus(&e.window)==e.native&&wm_at(&e.window,DX+1,DY+1)==e.native);
 CHECK(e.dc[3*DW+2]==0x203e46&&e.dc[5*DW+14]==0x203e46);
 CHECK(e.dc[7*DW+20]==0x203e46&&e.dc[8*DW+22]==0x8bc4cf&&e.dc[4*DW+30]==0x332211);
 CHECK(wm_render(&e.window,ug_paint,&e.ug)==WM_OK);
 CHECK(e.fb[(DY+4)*M2_FW+DX+30]==0x332211&&e.fb[(DY+8)*M2_FW+DX+22]==0x8bc4cf);
 /* Status and guest-provided title outside the guest DC. */
 wm_canvas cv;CHECK(wm_canvas_for(&cv,&sf));
 label(&cv,8,7,"FAT12 / THREE WIN16 APPS / ARM64",0x203e46);
 label(&cv,182,32,"MSGDEMO",0x203e46);
 for(unsigned my=0;my<UM_DEMO_H;++my)for(unsigned mx=0;mx<UM_DEMO_W;++mx)
   wm_fill(&cv,(wm_rect){181+(int)mx*3,45+(int)my*3,184+(int)mx*3,48+(int)my*3},msgshot[my*UM_DEMO_W+mx]);
 label(&cv,182,86,"WM_PAINT",0x203e46);
 label(&cv,DX,27,ug_title(&e.ug,e.hwnd),0x203e46);
 label(&cv,8,113,"GUEST HWND / WM_PAINT / WM_CHAR",0x203e46);
 char stamp[]="USB WM_CHAR ? / EXIT 77"; stamp[12]=(char)m23_guest_char();label(&cv,8,124,stamp,0x203e46);
 CHECK(app_unload(&e.p)==APP_OK&&!e.cleanup_error&&!e.resources.installed&&!e.p.loaded.maps);
 CHECK(!w16_mem_map(&e.p.vm,w16_ptr(APP_FIRST_SEL,0),1,W16_SEG_READ));
 m2_log("M21 KERNEL VERSION AND RCDATA FIND/LOAD/LOCK/FREE PASS\n");
 m2_log("M21 USER/GDI CALLS AND COMPOSITOR PIXELS PASS\nM21 APP UNLOAD PASS\n");return 1;
}
int m2_guest_run(void){
 CHECK(app_init(&e.p,e.arena,sizeof e.arena,e.heap,sizeof e.heap)==APP_OK);
 CHECK(fat_prepare());
#if !defined(M2_BAD_NE) || M2_BAD_NE != 1
 CHECK(file_test());
 CHECK(um_boot_demo(&e.volume,msgshot,m2_log));
#else
 /* Refer to the complete file test in the negative build; never execute it. */
 (void)file_test;
#endif
 size_t n=read_exe("GDITEST.EXE",gdi_normal,sizeof gdi_normal);CHECK(n);
#if defined(M2_BAD_NE) && M2_BAD_NE == 1
 e.exe[0]='X';
#endif
 return ui_test(n);
}
const uint32_t *m2_guest_pixels(void){return e.fb;}
