#include "boot_demo.h"
#include "user_msg.h"
static struct {
    app_process p; wm_state wm; ug_state ug; um_state um;
    uint8_t arena[8192],heap[4096],image[4096]; launch_context launcher;
    uint32_t fb[32*24],client[18*12];
    uint16_t hwnd;
} demo;
static bool lend(void *ctx,uint16_t hwnd,int16_t width,int16_t height,wm_surface *sf){
    (void)ctx;
    if(demo.hwnd||!hwnd||width!=18||height!=12)return false;
    demo.hwnd=hwnd;*sf=(wm_surface){demo.client,18*12,18,18,12};return true;
}
static void release(void *ctx,uint16_t hwnd){(void)ctx;if(demo.hwnd==hwnd)demo.hwnd=0;}
static w16_err config(void *ctx,w16_vm *vm){
    (void)ctx;wm_surface sf={demo.fb,32*24,32,32,24};
    if(wm_init(&demo.wm,&sf,0x151515u)!=WM_OK||!ug_init(&demo.ug,vm,&demo.wm))return W16_E_ARGUMENT;
    uint16_t user=w16_module_add(vm,"USER"),gdi=w16_module_add(vm,"GDI");
    if(!user||!gdi)return w16_last_error(vm);
    w16_err e=ug_install(&demo.ug,user,gdi);if(e!=W16_OK)return e;
    return um_install(&demo.um,&demo.p,&demo.ug,(um_surfaces){lend,release,0});
}
static void clean(void *ctx,w16_vm *vm){(void)ctx;(void)vm;um_cleanup(&demo.um);}
static uint16_t get(unsigned off){const uint8_t *b=demo.p.maps[1].bytes+off;return (uint16_t)(b[0]|((uint16_t)b[1]<<8));}
int um_boot_demo(w31f_volume *volume,uint32_t snapshot[UM_DEMO_W*UM_DEMO_H],void (*log)(const char *)){
    if(!log||!volume||!snapshot||demo.hwnd)return 0;
    for(unsigned i=0;i<18*12;++i)demo.client[i]=0x123456u;
    if(app_init(&demo.p,demo.arena,sizeof demo.arena,demo.heap,sizeof demo.heap)!=APP_OK)return 0;
    app_services srv={config,clean,0};
    launch_fs fs=launch_fat_source(volume);
    if(launch_init(&demo.launcher,&demo.p,&fs,demo.image,sizeof demo.image)!=LAUNCH_OK)return 0;
    launch_entry files[8];size_t n=0,total=0;
    if(launch_list(&demo.launcher,"/",files,8,&n,&total)!=LAUNCH_OK||total!=3||n!=3)return 0;
    bool found=false;const char expected[]="MSGDEMO.EXE";
    for(size_t i=0;i<n;++i){unsigned k=0;
        while(k<sizeof expected && files[i].name[k]==expected[k])++k;
        if(k==sizeof expected&&files[i].size)found=true;
    }
    if(!found || launch_open(&demo.launcher,"/MSGDEMO.EXE",&srv)!=LAUNCH_OK)return 0;
    /* Guest layout is used below exclusively to check the original fixture's
       published result slots, not to supply an HWND or call its WndProc. */
    int result=0;
    if(demo.p.loaded.count!=2||demo.p.maps[1].length<44)goto done;
    if(demo.hwnd||demo.wm.count||demo.um.wins[0].hwnd||get(4))goto done;
    log("M22 FAT LAUNCHER: MSGDEMO.EXE OPEN, ZERO PREBOUND WINDOWS/HWND PASS\n");
    uint32_t used=0;um_result r=um_run(&demo.um,4096,&used);
    if(r!=UM_WAIT||!used||!demo.um.waiting||!demo.hwnd||!demo.wm.count||
       get(4)!=demo.hwnd||get(6)!=1||get(8)!=1||get(10)!=1||get(20)!=0xbeef||get(22)!=0xc0de||
       get(24)!=18||get(26)!=0xabcd||get(36)!=1)goto done;
    if(wm_render(&demo.wm,ug_paint,&demo.ug)!=WM_OK||demo.fb[7*32+4]!=0x332211u)goto done;
    if(demo.fb[(5+1)*32+(3+2)]!=0||demo.fb[(5+2)*32+(3+3)]!=0xffffffu)goto done;
    for(unsigned y=0;y<UM_DEMO_H;++y)for(unsigned x=0;x<UM_DEMO_W;++x)
        snapshot[y*UM_DEMO_W+x]=demo.fb[(5+y)*32+3+x];
    if(um_run(&demo.um,4096,&used)!=UM_WAIT||used)goto done;
    log("USERMSG GUEST CREATED WINDOW, PAINTED PIXEL 332211, BLOCKED GETMESSAGE PASS\n");
    /* Deterministic keyboard stimulus, not a physical USB-controller claim. */
    log("M22 TEST INPUT: SYNTHETIC VK_A (NOT USB HARDWARE)\n");
    if(!um_key(&demo.um,demo.hwnd,true,'A',0x1e0001u))goto done;
    if(um_run(&demo.um,4096,&used)!=UM_EXIT||!used||demo.p.exit_code!=77||
       demo.p.cpu.r[X86_SP]!=demo.p.loaded.stack.offset||demo.hwnd||demo.wm.count||
       get(12)!=1||get(14)!=1||get(16)!='a'||get(38)!=1||get(40)!=77||
       demo.um.callbacks!=11)goto done;
    log("USERMSG ORIGINAL NE: 11 GUEST CALLBACKS, WM_CHAR a, EXIT 77 PASS\n");result=1;
done:
    if(launch_close(&demo.launcher)!=LAUNCH_OK||demo.p.state!=APP_EMPTY||demo.launcher.active||demo.launcher.loaded||demo.hwnd||demo.wm.count)return 0;
    if(result)log("M22 FAT LAUNCHER: CLOSE, GUEST RESOURCES RELEASED PASS\n");
    return result;
}
