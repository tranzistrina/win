/* Exercise M3.4 production parser/NE loader + real installed USER adapters.
   Do not register dummy imports or call into native x86 code. */
#include "app.h"
#include "user_msg.h"
#include "resapi.h"
#include "w16file.h"
#include "w31fat_ram.h"
#include "upstream_exe.h"
#ifdef INTERACTIVE_TEST
#include "legacy_exes.h"
#endif
#ifdef ARM_PROBE
static void emit(const char *s){register unsigned long x0 __asm__("x0")=4;register const char *x1 __asm__("x1")=s;__asm__ volatile("hlt #0xf000":"+r"(x0),"+r"(x1)::"memory");}
#else
#include <stdio.h>
static void emit(const char *s){fputs(s,stdout);}
#endif
static void num(uint32_t n){char b[9];const char x[]="0123456789ABCDEF";b[8]=0;for(unsigned i=0;i<8;i++)b[i]=x[(n>>(28-4*i))&15u];emit(b);}
static void wr(uint8_t *d,unsigned x){d[0]=(uint8_t)x;d[1]=(uint8_t)(x>>8);}
static app_process p;
static ne_image im;
static ne_error diag;
static uint8_t segarena[32768],heap[65536],pool[32768],disk[128*1024],stage[8192];
static uint32_t fb[640*480],pix[640*480];
static wm_state wm;
static ug_state ug;
static um_state um;
static resapi resources;
static w16_file_state fs;
static w31f_volume vol;
static struct w31f_ram ram;
static uint16_t surface_owner;
static bool lend(void *ctx,uint16_t hwnd,int16_t width,int16_t height,wm_surface *surface){
    (void)ctx;
    if(surface_owner || width<1||height<1||width>640||height>480)return false;
    surface_owner=hwnd;*surface=(wm_surface){pix,640u*480u,(size_t)width,width,height};return true;
}
static void release(void *ctx,uint16_t hwnd){(void)ctx;if(hwnd==surface_owner)surface_owner=0;}
static w16_err config(void *ctx,w16_vm *vm){
    (void)ctx;
    wm_surface sf={fb,sizeof fb/sizeof fb[0],640,640,480};
    if(wm_init(&wm,&sf,0x666666)!=WM_OK||!ug_init(&ug,vm,&wm))return W16_E_ARGUMENT;
    w16_handle user=w16_module_add(vm,"USER"),gdi=w16_module_add(vm,"GDI");
    if(!user||!gdi)return w16_last_error(vm);
    w16_err z=ug_install(&ug,user,gdi);if(z)return z;
    z=w16_file_attach(&fs,vm,&vol,stage,sizeof stage);if(z)return z;
    z=res_init(&resources,vm,pool,sizeof pool);if(z)return z;
    z=res_install(&resources);if(z)return z;
    return um_install(&um,&p,&ug,(um_surfaces){lend,release,0});
}
static void cleanup(void *ctx,w16_vm *vm){(void)ctx;(void)vm;um_cleanup(&um);if(resources.installed)res_uninstall(&resources);if(fs.installed)w16_file_detach(&fs);}
static void show(void){
    emit("app: ");emit(app_status_name(p.diag.status));emit(" phase ");num(p.diag.phase);emit(" NE ");emit(ne_status_name(p.diag.ne.code));emit(" fileoff ");num((uint32_t)p.diag.ne.file_off);
    emit(" ABI ");emit(w16_error_name(p.diag.abi));emit(" CPU ");emit(x86_result_name(p.diag.cpu));emit(" import ");emit(p.diag.import_module);emit(".");emit(p.diag.import_name);emit(" #");num(p.diag.import_ordinal);
    emit(" IP ");num(p.diag.fault.ip);emit(" OP ");num(p.diag.fault.opcode);emit(" seg/offset ");num(p.diag.fault.selector);emit("/");num(p.diag.fault.offset);emit(" insns ");num((uint32_t)p.instructions);emit(" API calls ");num((uint32_t)p.api_calls);emit("\n");
}
#ifdef INTERACTIVE_TEST
#define REQUIRE(x) do{if(!(x)){emit("INTERACTIVE FAIL: " #x "\n");show();return 5;}}while(0)
static um_result pump(void){
    for(unsigned i=0;i<4096;i++){
        uint32_t used=0;um_result s=um_run(&um,16,&used);
        if(s!=UM_SLICE)return s;
    }
    emit("pump budget exhausted\n");return UM_FAULT;
}
static uint8_t sms_code[3]={0x0f,0x01,0xe0};
static uint8_t *sms_map(void *ctx,uint16_t sel,uint16_t off,uint32_t n,x86_access access){
    (void)ctx;
    return sel==8&&access==X86_EXEC&&(uint32_t)off+n<=sizeof sms_code?sms_code+off:0;
}
static int same_cpu(const x86_cpu *a,const x86_cpu *b){
    for(unsigned i=0;i<8;i++)if(a->r[i]!=b->r[i])return 0;
    for(unsigned i=0;i<4;i++)if(a->s[i]!=b->s[i])return 0;
    return a->ip==b->ip&&a->flags==b->flags;
}
static int smsw_guard(void){
    x86_cpu x,old; x86_fault f;
    x86_bus b={0,sms_map,0,&f};
    for(unsigned i=0;i<8;i++){
        x86_reset(&x);x.s[X86_CS]=8;x.flags=0x8d7u;
        for(unsigned j=0;j<8;j++)x.r[j]=(uint16_t)(0x100u+j);
        old=x;sms_code[2]=(uint8_t)(0xe0u+i);
        REQUIRE(x86_step(&x,&b)==X86_OK);old.r[i]=1;old.ip=3;REQUIRE(same_cpu(&x,&old));
    }
    static const uint8_t denied[]={0x20,0xe8,0xf0,0x10};
    for(unsigned i=0;i<sizeof denied;i++){
        x86_reset(&x);x.s[X86_CS]=8;old=x;sms_code[2]=denied[i];
        REQUIRE(x86_step(&x,&b)==X86_UNSUPPORTED&&same_cpu(&x,&old));
    }
    emit("All 8 SMSW r16 report virtual PE only; memory/group privileged aliases declined transactionally.\n");
    return 0;
}
static int legacy_app(const unsigned char *data,size_t sz,const char *name,unsigned code){
    REQUIRE(app_load(&p,data,sz,name,0)==APP_OK && !p.startup_sel && !p.startup_stage);
    for(unsigned i=0;i<W16_MAX_HOOKS;i++)REQUIRE(!p.vm.hooks[i].module);
    for(unsigned i=0;i<100;i++){
       uint32_t used=0;app_status z=app_run(&p,3,&used);
       REQUIRE(used<=3 && (z==APP_BUDGET||z==APP_STOP));
       if(z==APP_STOP){REQUIRE(p.exit_code==code);REQUIRE(app_unload(&p)==APP_OK);return 0;}
    }
    return 7;
}
static int repeated_init_guard(void){
    /* Targeted diagnostic against the actual startup thunk; not an app run.
       Save the guest's current CPU and scratch stack bytes, forge a valid
       frame after InitTask has already completed, verify rollback and restore. */
    unsigned idx=0;while(idx<p.import_count&&(p.imports[idx].module!=p.vm.kernel||p.imports[idx].ordinal!=91))idx++;
    REQUIRE(idx<p.import_count && p.startup_stage==2);
    x86_cpu saved=p.cpu;
    uint16_t at=(uint16_t)(p.loaded.stack.offset-4u);
    uint8_t *q=w16_mem_map(&p.vm,w16_ptr(p.loaded.ds,at),4,W16_SEG_WRITE);REQUIRE(q!=0);
    uint8_t old[4]={q[0],q[1],q[2],q[3]};
    wr(q,p.loaded.entry.offset);wr(q+2,p.loaded.entry.selector);
    p.cpu.s[X86_CS]=APP_THUNK_SEL;p.cpu.ip=(uint16_t)(idx*2);
    p.cpu.r[X86_SP]=at;p.cpu.s[X86_SS]=p.loaded.ds;p.cpu.s[X86_DS]=p.loaded.ds;
    x86_cpu attempt=p.cpu;uint64_t calls=p.api_calls;
    REQUIRE(x86_step(&p.cpu,&p.bus)==X86_INTERRUPT&&same_cpu(&p.cpu,&attempt)&&p.api_calls==calls);
    REQUIRE(p.startup_stage==2);
    for(unsigned i=0;i<4;i++)q[i]=old[i];
    p.cpu=saved;
    emit("Repeated InitTask rejected even with a valid forged return frame; CPU and API count unchanged.\n");
    REQUIRE(w16_mem_map(&p.vm,w16_ptr(p.startup_sel,0x81),1,W16_SEG_READ)!=0);
    REQUIRE(w16_mem_map(&p.vm,w16_ptr(p.startup_sel,0),1,W16_SEG_WRITE)==0);
    REQUIRE(w16_mem_map(&p.vm,w16_ptr(p.startup_sel,0),1,W16_SEG_EXEC)==0);
    REQUIRE(w16_mem_map(&p.vm,w16_ptr(p.startup_sel,0xff),2,W16_SEG_READ)==0);
    emit("PSP read-only/nonexecuting, exact 256-byte bounds PASS.\n");
    return 0;
}
static int interactive(void){
    REQUIRE(pump()==UM_WAIT && um.waiting && !um_active_dialog(&um));
    uint16_t hwnd=0;
    for(unsigned i=0;i<UM_WINDOWS;i++)if(um.wins[i].hwnd){
        REQUIRE(!hwnd);hwnd=um.wins[i].hwnd;
        REQUIRE(um.wins[i].width==320 && um.wins[i].height==200);
        REQUIRE(um.wins[i].minw==220 && um.wins[i].minh==110);
    }
    REQUIRE(hwnd && p.startup_stage==2);
    REQUIRE(repeated_init_guard()==0);
    const ui_menu *mainmenu=um_window_menu(&um,hwnd,false);
    const ui_menu *sysmenu=um_window_menu(&um,hwnd,true);
    REQUIRE(mainmenu && sysmenu && um.accel_count==1 && um.accel[0].id==40002);
    unsigned about=UI_ITEMS,exit=UI_ITEMS;
    for(unsigned i=0;i<mainmenu->count;i++){
        if(mainmenu->items[i].id==40002)about=i;
        if(mainmenu->items[i].id==40001)exit=i;
    }
    REQUIRE(about<UI_ITEMS && exit<UI_ITEMS);
    char const *title=ug_title(&ug,hwnd);REQUIRE(title!=0);
    emit("Actual main window title: ");emit(title);emit(" / geometry 320x200, MINMAX 220x110, menus+accelerator present.\n");
    emit("Instruction/API counts at initial wait: ");num((uint32_t)p.instructions);emit("/");num((uint32_t)p.api_calls);emit("\n");
    REQUIRE(um_menu_command(&um,hwnd,false,about));
    REQUIRE(pump()==UM_WAIT);
    const ui_dialog *dlg=um_active_dialog(&um);
    REQUIRE(dlg && !dlg->box && dlg->owner==hwnd && dlg->n==4);
    emit("Original guest menu command -> real modal resource: ");emit(dlg->title);emit("\n");
    REQUIRE(um_dialog_command(&um,1));
    REQUIRE(pump()==UM_WAIT && um.waiting && !um_active_dialog(&um));
    emit("Original dialog callback handled OK and returned to GetMessage.\n");
    /* Actual Win16 message-loop TranslateAccelerator with queued key input.
       Do not create the dialog by host code or synthesize the dialog callback. */
    REQUIRE(um_key(&um,hwnd,true,0x12,0));REQUIRE(um_key(&um,hwnd,true,'A',0));
    REQUIRE(pump()==UM_WAIT);
    dlg=um_active_dialog(&um);REQUIRE(dlg && !dlg->box && dlg->owner==hwnd);
    emit("Original Alt+A accelerator reopened real modal dialog.\n");
    REQUIRE(um_key(&um,dlg->hwnd,true,0x1b,0));
    REQUIRE(pump()==UM_WAIT && um.waiting && !um_active_dialog(&um));
    REQUIRE(um_key(&um,hwnd,false,0x12,0));REQUIRE(um_key(&um,hwnd,false,'A',0));
    REQUIRE(um_menu_command(&um,hwnd,false,exit));
    REQUIRE(pump()==UM_EXIT && p.state==APP_EXITED && p.exit_code==0);
    for(unsigned i=0;i<UM_WINDOWS;i++)REQUIRE(!um.wins[i].hwnd);
    REQUIRE(!surface_owner);
    emit("Original guest exit via File menu -> WM_DESTROY -> PostQuitMessage -> DOS exit 0.\n");
    emit("Final instruction/API/callback counts: ");num((uint32_t)p.instructions);emit("/");num((uint32_t)p.api_calls);emit("/");num(um.callbacks);emit("\n");
    REQUIRE(res_unregister(&resources,p.module)==W16_OK);
    REQUIRE(app_unload(&p)==APP_OK && p.state==APP_EMPTY && p.startup_sel==0 && p.startup_stage==0);
    emit("Original EXE COMPLETE interaction sequence PASS.\n");
    REQUIRE(smsw_guard()==0);
    REQUIRE(legacy_app(bits_exe,sizeof bits_exe,"BITS",73)==0);
    REQUIRE(legacy_app(deci_exe,sizeof deci_exe,"DECI",74)==0);
    emit("Existing BITS/DECI NE fixtures return 73/74; no synthetic startup hooks or PSP allocated.\n");
    return 0;
}
#endif
int main(void){
    ne_status n=ne_parse(&im,upstream_exe,sizeof upstream_exe,&diag);
    emit("NE parse ");emit(ne_status_name(n));emit(" fileoff ");num((uint32_t)diag.file_off);emit(" segment ");num(diag.segment);emit("\n");
    if(n==NE_OK){
        emit("resources ");num(im.resource_count);emit(" bytes_needed ");num((uint32_t)im.bytes_needed);emit("\n");
        for(unsigned i=0;i<im.resource_count;i++){
            ne_resource r;
            if(ne_resource_at(&im,(uint16_t)i,&r)!=NE_OK)return 1;
            emit("resource ");num(r.type.number);emit("/");num(r.id.number);emit(" bytes ");num((uint32_t)r.bytes.n);emit("\n");
        }
    }
    wr(disk+11,512);disk[13]=1;wr(disk+14,1);disk[16]=2;
    wr(disk+17,32);wr(disk+19,256);disk[21]=0xf0;wr(disk+22,1);wr(disk+510,0xaa55);
    disk[512]=disk[1024]=0xf0;disk[513]=disk[514]=disk[1025]=disk[1026]=0xff;
    if(w31f_ram_mount(&vol,&ram,disk,sizeof disk,-1,1)!=W31F_OK)return 2;
    if(app_init(&p,segarena,sizeof segarena,heap,sizeof heap)!=APP_OK)return 3;
    app_services services={config,cleanup,0};
    app_status app=app_load(&p,upstream_exe,sizeof upstream_exe,"WIN16APP",&services);
    show();
    if(app!=APP_OK){
       /* This is an observed blocked load, not a loaded program success. */
       return 0;
    }
    if(res_register(&resources,p.module,&p.image)!=W16_OK)return 4;
#ifdef INTERACTIVE_TEST
    return interactive();
#else
    for(unsigned i=0;i<2000;i++){
        uint32_t used=0;um_result s=um_run(&um,8,&used);
        if(s==UM_WAIT){emit("GUEST REACHED MESSAGE WAIT\n");show();return 0;}
        if(s==UM_EXIT||s==UM_FAULT){emit(s==UM_EXIT?"GUEST EXIT\n":"GUEST FAULT\n");show();return 0;}
    }
    emit("GUEST BUDGET exhausted\n");show();return 0;
#endif
}
