#include "app.h"
#include "probe_data.h"
#ifdef AARCH64_PROBE
#include "a64_runtime.h"
#define CHECK(e) do{++checks;if(!(e))probe_fail(#e);}while(0)
#else
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(e) do{++checks;if(!(e)){fprintf(stderr,"FAIL line %d: %s (%s phase %d NE %s ABI %s CPU %s)\n",__LINE__,#e,app_status_name(p.diag.status),(int)p.diag.phase,ne_status_name(p.diag.ne.code),w16_error_name(p.diag.abi),x86_result_name(p.diag.cpu));exit(1);}}while(0)
#endif
static app_process p;
static uint8_t arena[4096],heap[65536],image[1024],dummy[16];
static unsigned checks,setup_count,cleanup_count,called,mode;
static uint16_t user;
static void word(uint8_t *d,unsigned x){d[0]=(uint8_t)x;d[1]=(uint8_t)(x>>8);}
static unsigned get16(const uint8_t *b){return b[0]+256u*b[1];}
static void farfix(uint8_t *b,unsigned kind,unsigned pos,unsigned mod,unsigned ref){
    b[0]=3;b[1]=(uint8_t)kind;word(b+2,pos);word(b+4,mod);word(b+6,ref);
}
enum { B_H=0x40,B_CODE=0x200,B_DATA=0x300,B_REL=0x240,B_SIZE=0x380 };
static void own_fixture(void) {
    /* Independent hand-written program: GetVersion by name AND ordinal
       -> one deduplicated thunk; USER.MessageBox by name -> another thunk.
       The Pascal-call frame is created by actual guest instructions. */
    const uint8_t program[]={
       0x9a,0xff,0xff,0,0,                 /* name */
       0xa3,0,0, 0x89,0x16,2,0,           /* store DX:AX */
       0x9a,0xff,0xff,0,0,                 /* ordinal alias */
       0xa3,4,0,
       0x6a,0,0x1e,0x68,0x20,0,           /* hwnd, far text */
       0x1e,0x68,0x30,0,0x6a,0,           /* far caption, MB_OK */
       0x9a,0xff,0xff,0,0,                 /* USER.MessageBox */
       0xa3,6,0,
       0xb8,0x2a,0x4c,0xcd,0x21          /* exit 42 */
    };
    memset(image,0,sizeof image);image[0]='M';image[1]='Z';word(image+60,B_H);
    uint8_t *h=image+B_H;h[0]='N';h[1]='E';h[2]=5;h[54]=2;
    word(h+4,0x78);word(h+6,1);word(h+12,2);word(h+14,2);word(h+16,64);
    word(h+18,128);word(h+22,1);word(h+26,2);word(h+28,2);word(h+30,2);
    word(h+34,0x40);word(h+36,0x50);word(h+38,0x50);word(h+40,0x50);
    word(h+42,0x54);word(h+50,4);
    uint8_t *s=h+0x40;
    word(s,0x20);word(s+2,0x3e);word(s+4,0x100);word(s+6,0x3e);
    word(s+8,0x30);word(s+10,64);word(s+12,1);word(s+14,128);
    word(s+16,1);word(s+18,8);
    const uint8_t imports[]={0,6,'K','E','R','N','E','L',4,'U','S','E','R',
        10,'G','e','t','V','e','r','s','i','o','n',
        10,'M','e','s','s','a','g','e','B','o','x'};
    memcpy(h+0x54,imports,sizeof imports);
    memcpy(image+B_CODE,program,sizeof program);
    word(image+B_REL-2,3);
    farfix(image+B_REL,2,1,1,13);farfix(image+B_REL+8,1,13,1,3);
    farfix(image+B_REL+16,2,33,2,24);
    memcpy(image+B_DATA+32,"hello",6);memcpy(image+B_DATA+48,"title",6);
}
static w16_err box(void *ctx,w16_vm *vm,const w16_call *call,uint32_t *value) {
    (void)ctx;
    CHECK(app_unload(&p)==APP_E_STATE);
    CHECK(call->argc==4 && !call->value[0] && !call->value[3]);
    char text[6],caption[6];
    CHECK(w16_mem_read(vm,call->value[1],text,sizeof text)==W16_OK && !memcmp(text,"hello",6));
    CHECK(w16_mem_read(vm,call->value[2],caption,sizeof caption)==W16_OK && !memcmp(caption,"title",6));
    called++;
    if(mode==3)return W16_E_UNSUPPORTED;
    *value=1;return W16_OK;
}
static w16_err configure(void *ctx,w16_vm *vm) {
    (void)ctx;setup_count++;CHECK(app_unload(&p)==APP_E_STATE);
    user=w16_module_add(vm,"USER");if(!user)return w16_last_error(vm);
    w16_err e=w16_hook_known(vm,user,1,box,0);if(e!=W16_OK)return e;
    if(mode==1)return W16_E_ARGUMENT;
    if(mode==2)return w16_seg_bind_at(vm,APP_FIRST_SEL,dummy,sizeof dummy,W16_SEG_READ);
    return W16_OK;
}
static void teardown(void *ctx,w16_vm *vm) {
    (void)ctx;(void)vm;cleanup_count++;CHECK(app_unload(&p)==APP_E_STATE);
}
static const app_services services={configure,teardown,0};
static void empty(void) {
    CHECK(p.state==APP_EMPTY && p.import_count==0 && !p.task && !p.loaded.maps);
    CHECK(w16_mem_map(&p.vm,w16_ptr(APP_FIRST_SEL,0),1,W16_SEG_READ)==0);
    CHECK(w16_mem_map(&p.vm,w16_ptr(APP_THUNK_SEL,0),1,W16_SEG_READ)==0);
    CHECK(!w16_module_find(&p.vm,"USER"));
    CHECK(!w16_module_find(&p.vm,"PROBE"));
    CHECK(!w16_module_find(&p.vm,"GUEST"));
    CHECK(w16_module_find(&p.vm,"KERNEL")==p.vm.kernel && !p.vm.current);
}
static app_status finish(uint32_t quantum) {
    unsigned slices=0;
    for(;;) {
        uint32_t used=0;app_status s=app_run(&p,quantum,&used);
        CHECK(used<=quantum);
        if(s!=APP_BUDGET)return s;
        CHECK(used==quantum && ++slices<64);
    }
}
static void probe_test(void) {
    CHECK(app_load(&p,probe_data,sizeof probe_data,"PROBE",0)==APP_OK);
    CHECK(p.import_count==1 && p.loaded.count==2);
    CHECK(p.cpu.s[X86_CS]==APP_FIRST_SEL && p.cpu.s[X86_DS]==APP_FIRST_SEL+8u);
    CHECK(p.cpu.r[X86_SP]==160 && p.cpu.s[X86_SS]==p.cpu.s[X86_DS]);
    uint32_t used=77;
    CHECK(app_run(&p,0,&used)==APP_BUDGET && !used && !p.instructions);
    CHECK(app_run(&p,1,&used)==APP_BUDGET && used==1 && p.cpu.s[X86_CS]==APP_THUNK_SEL);
    CHECK(app_load(&p,probe_data,sizeof probe_data,"PROBE",0)==APP_E_STATE);
    CHECK(finish(2)==APP_STOP && p.exit_code==0 && p.api_calls==1 && p.instructions==6);
    CHECK(p.state==APP_EXITED && p.cpu.r[X86_SP]==160);
    uint8_t *data=p.maps[1].bytes;
    uint32_t version=get16(data)|(get16(data+2)<<16);CHECK(version==w16_version(&p.vm));
    CHECK(app_run(&p,20,&used)==APP_E_STATE);
    CHECK(app_unload(&p)==APP_OK);empty();
}
static void two_imports(void) {
    own_fixture();mode=0;
    CHECK(app_load(&p,image,B_SIZE,"GUEST",&services)==APP_OK);
    CHECK(p.import_count==2 && setup_count==1);
    uint8_t *code=p.maps[0].bytes,*data=p.maps[1].bytes;
    CHECK(get16(code+1)==0 && get16(code+3)==APP_THUNK_SEL);
    CHECK(get16(code+13)==0 && get16(code+15)==APP_THUNK_SEL);
    CHECK(get16(code+33)==2 && get16(code+35)==APP_THUNK_SEL);
    CHECK(w16_mem_map(&p.vm,w16_ptr(APP_FIRST_SEL,0),1,W16_SEG_WRITE)==0);
    CHECK(w16_mem_map(&p.vm,w16_ptr(APP_FIRST_SEL+8u,0),1,W16_SEG_EXEC)==0);
    CHECK(w16_mem_map(&p.vm,w16_ptr(APP_THUNK_SEL,0),1,W16_SEG_WRITE)==0);
    uint16_t sp=p.cpu.r[X86_SP];CHECK(sp==256);
    /* Heap lives beyond stack; test teardown clears live local/global handles. */
    w16_handle local=w16_local_alloc(&p.vm,p.loaded.ds,0,8),global=w16_global_alloc(&p.vm,0,8);
    CHECK(local>=256 && global && w16_global_size(&p.vm,global)==8);
    CHECK(finish(3)==APP_STOP && p.exit_code==42 && p.api_calls==3 && called==1);
    CHECK(get16(data)==(w16_version(&p.vm)&65535u) && get16(data+2)==w16_version(&p.vm)>>16);
    CHECK(get16(data+4)==get16(data) && get16(data+6)==1 && p.cpu.r[X86_SP]==sp);
    uint16_t gs=w16_sel(w16_global_lock(&p.vm,global));
    CHECK(gs && w16_mem_map(&p.vm,w16_ptr(gs,0),1,W16_SEG_READ));
    CHECK(app_unload(&p)==APP_OK && cleanup_count==1);
    CHECK(!w16_mem_map(&p.vm,w16_ptr(gs,0),1,W16_SEG_READ));empty();
}
static void bad_loads(void) {
    own_fixture();CHECK(app_load(&p,image,B_SIZE,"GUEST",0)==APP_E_IMPORTS);
    CHECK(p.diag.ne.code==NE_E_IMPORT && p.diag.abi==W16_E_NOT_FOUND && !strcmp(p.diag.import_module,"USER"));
    empty();mode=0;word(image+B_REL+6,0x7ffe);
    CHECK(app_load(&p,image,B_SIZE,"GUEST",&services)==APP_E_NE && p.diag.ne.code==NE_E_LAYOUT);empty();
    own_fixture();word(image+B_REL+8+6,999);
    CHECK(app_load(&p,image,B_SIZE,"GUEST",&services)==APP_E_IMPORTS && p.diag.abi==W16_E_UNSUPPORTED);
    CHECK(setup_count==2 && cleanup_count==2);empty();
    own_fixture();mode=1;
    CHECK(app_load(&p,image,B_SIZE,"GUEST",&services)==APP_E_ABI && p.diag.abi==W16_E_ARGUMENT);empty();
    mode=2;
    CHECK(app_load(&p,image,B_SIZE,"GUEST",&services)==APP_E_ABI && p.diag.abi==W16_E_DUPLICATE);empty();
    mode=0;
    CHECK(app_load(&p,image,B_SIZE,"KERNEL",&services)==APP_E_ABI && p.diag.phase==APP_PHASE_TASK);empty();
    CHECK(setup_count==5 && cleanup_count==5);
    CHECK(app_load(&p,image,20,"GUEST",0)==APP_E_NE);empty();
    own_fixture();word(image+B_H+24,2);
    CHECK(app_load(&p,image,B_SIZE,"GUEST",&services)==APP_E_LAYOUT);empty();
    own_fixture();word(image+B_H+24,0);word(image+B_H+14,0);
    CHECK(app_load(&p,image,B_SIZE,"GUEST",0)==APP_E_LAYOUT);empty();
    CHECK(app_load(&p,arena,8,"GUEST",0)==APP_E_ARGUMENT);
    CHECK(app_init(&p,arena,sizeof arena,arena,100)==APP_E_ARGUMENT);
}
static void runtime_faults(void) {
    own_fixture();mode=0;
    CHECK(app_load(&p,image,B_SIZE,"GUEST",&services)==APP_OK);
    /* Simulate malicious guest code via trusted harness edits before execution. */
    uint8_t *c=p.maps[0].bytes;c[0]=0xcd;c[1]=0x80;
    CHECK(app_run(&p,1,0)==APP_FAULT && p.diag.cpu==X86_INTERRUPT && !p.api_calls);
    CHECK(p.diag.fault.cs==APP_FIRST_SEL && p.diag.fault.vector==0x80);
    CHECK(app_unload(&p)==APP_OK);empty();
    CHECK(app_load(&p,image,B_SIZE,"GUEST",&services)==APP_OK);
    c=p.maps[0].bytes;c[0]=0xea;word(c+1,1);word(c+3,APP_THUNK_SEL);
    CHECK(finish(8)==APP_FAULT && p.diag.cpu==X86_MEMORY && !p.api_calls);
    CHECK(p.diag.fault.selector==APP_THUNK_SEL && p.diag.fault.offset==1);
    CHECK(app_unload(&p)==APP_OK);
    CHECK(app_load(&p,image,B_SIZE,"GUEST",&services)==APP_OK);
    /* Jump outside populated thunk slots. */
    c=p.maps[0].bytes;c[0]=0xea;word(c+1,4);word(c+3,APP_THUNK_SEL);
    CHECK(finish(8)==APP_FAULT && p.diag.cpu==X86_MEMORY && !p.api_calls);
    CHECK(app_unload(&p)==APP_OK);
    CHECK(app_load(&p,image,B_SIZE,"GUEST",&services)==APP_OK);
    /* Guest attempts a far write into RX thunk. */
    c=p.maps[0].bytes;const uint8_t write[]={0xb8,0x07,0x50,0x8e,0xc0,0x26,0xc6,0x06,0,0,0x90};
    memcpy(c,write,sizeof write);
    CHECK(finish(8)==APP_FAULT && p.diag.cpu==X86_MEMORY && p.diag.fault.access==X86_WRITE);
    CHECK(p.diag.fault.selector==APP_THUNK_SEL && p.thunk[0]==0xcd);
    CHECK(app_unload(&p)==APP_OK);
    CHECK(app_load(&p,image,B_SIZE,"GUEST",&services)==APP_OK);
    c=p.maps[0].bytes;c[0]=0xeb;c[1]=0xfe; /* infinite short jump */
    for(unsigned i=0;i<8;i++){uint32_t used=0;CHECK(app_run(&p,17,&used)==APP_BUDGET && used==17);}
    CHECK(p.state==APP_RUNNABLE && p.instructions==136 && p.cpu.ip==0);
    CHECK(app_unload(&p)==APP_OK);
    mode=3;CHECK(app_load(&p,image,B_SIZE,"GUEST",&services)==APP_OK);
    CHECK(finish(8)==APP_FAULT && p.diag.abi==W16_E_UNSUPPORTED && p.api_calls==2);
    CHECK(app_unload(&p)==APP_OK && setup_count==cleanup_count);empty();
}
int main(void) {
    CHECK(app_init(&p,arena,sizeof arena,heap,sizeof heap)==APP_OK);
    empty();probe_test();two_imports();bad_loads();runtime_faults();
#ifdef AARCH64_PROBE
    probe_log("ARM64 app runtime PASS: PROBE, NE named/ordinal import dedup, Pascal calls, RX mapping, rollback, traps and budgets\n");
#else
    printf("Win16 app runtime: %u checks, %u native configure/cleanup pairs, 2 original executable fixtures\n",checks,cleanup_count);
#endif
    return 0;
}
