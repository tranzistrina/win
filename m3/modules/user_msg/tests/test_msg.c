#include "user_msg.h"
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
#define CHECK(e) do{++checks;if(!(e)){fprintf(stderr,"%s:%d: %s (%s abi:%s cpu:%s pc:%04x:%04x prev:%04x:%04x opcode:%02x)\n",__FILE__,__LINE__,#e,app_status_name(p.diag.status),w16_error_name(p.diag.abi),x86_result_name(p.diag.cpu),p.cpu.s[X86_CS],p.cpu.ip,p.diag.fault.cs,p.diag.fault.ip,p.diag.fault.opcode);exit(1);}}while(0)
#endif
static app_process p;
static ug_state ug;
static wm_state wm;
static um_state u;
static uint32_t fb[32*24],client[18*12+2];
static uint8_t arena[8192],heap[4096];
static unsigned checks,lent,released;
static uint16_t loan;
static bool lend(void *ctx,uint16_t hwnd,int16_t width,int16_t height,wm_surface *s){
    (void)ctx;CHECK(hwnd&&!loan&&width==18&&height==12);
    *s=(wm_surface){client+1,18*12,18,18,12};
    loan=hwnd;++lent;return true;
}
static void giveback(void *ctx,uint16_t hwnd){(void)ctx;CHECK(hwnd&&loan==hwnd);loan=0;++released;}
static w16_err configure(void *ctx,w16_vm *vm){
    (void)ctx;CHECK(wm_init(&wm,&(wm_surface){fb,32*24,32,32,24},0x151515)==WM_OK);
    CHECK(ug_init(&ug,vm,&wm));uint16_t user=w16_module_add(vm,"USER"),gdi=w16_module_add(vm,"GDI");
    CHECK(user&&gdi&&ug_install(&ug,user,gdi)==W16_OK);
    ug_set_ticks(&ug,0x76543210u);
    return um_install(&u,&p,&ug,(um_surfaces){lend,giveback,0});
}
static void cleanup(void *ctx,w16_vm *vm){(void)ctx;(void)vm;um_cleanup(&u);}
static const app_services services={configure,cleanup,0};
static void load(const uint8_t *b,size_t n){
    memset(fb,0,sizeof fb);memset(client,0,sizeof client);client[0]=client[18*12+1]=0xdeadcafeu;
    CHECK(!loan);lent=released=0;
    CHECK(app_init(&p,arena,sizeof arena,heap,sizeof heap)==APP_OK);
    CHECK(app_load(&p,b,n,"MSGDEMO",&services)==APP_OK);
}
static uint16_t word(uint16_t off){
    uint8_t b[2];CHECK(w16_mem_read(&p.vm,w16_ptr(p.loaded.ds,off),b,2)==W16_OK);
    return (uint16_t)(b[0]|((uint16_t)b[1]<<8));
}
static um_result run(unsigned quantum){
    um_result s=UM_SLICE;
    for(unsigned i=0;i<10000&&s==UM_SLICE;++i){uint32_t n=999;s=um_run(&u,quantum,&n);CHECK(n<=quantum);}
    return s;
}
static void finish(void){
    CHECK(app_unload(&p)==APP_OK);CHECK(!wm.count&&!loan&&lent==released);
    CHECK(client[0]==0xdeadcafeu&&client[18*12+1]==0xdeadcafeu);
}
static void normal(void){
    load(fx_MSGDEMO,sizeof fx_MSGDEMO);CHECK(run(17)==UM_WAIT);
    uint16_t h=word(4);CHECK(h&&h==loan&&w16_current_task(&p.vm)==p.guest_task);
    CHECK(word(2)==0xc000&&word(6)==1&&word(8)==1&&word(10)==1&&word(12)==0&&word(14)==0);
    CHECK(word(18)==1&&word(20)==0xbeef&&word(22)==0xc0de&&word(24)==18&&word(26)==0xabcd);
    CHECK(word(28)==0x3456&&word(30)==0x789a&&word(32)==1&&word(34)==1&&word(36)==1);
    CHECK(word(0x84)==0&&word(0x86)==0&&word(0x88)==18&&word(0x8a)==12);
    CHECK(u.count==0&&u.depth==0&&u.waiting);
    CHECK(wm.count==1&&wm_at(&wm,4,7)==ug_native_window(&ug,h)&&strcmp(ug_title(&ug,h),"Original guest")==0);
    CHECK(client[1+2*18+1]==0x332211u);
    CHECK(wm_render(&wm,ug_paint,&ug)==WM_OK&&fb[(5+2)*32+(3+1)]==0x332211u);
    CHECK(fb[0]==0x151515u);
    uint64_t before=p.instructions;uint32_t used=999;
    CHECK(um_run(&u,100000,&used)==UM_WAIT&&!used&&p.instructions==before);
    CHECK(!um_post(&u,0xbeef,0x444,0,0)&&!um_invalidate(&u,0xbeef));
    CHECK(um_key(&u,h,true,'A',0x1e0001));CHECK(run(3)==UM_EXIT);
    CHECK(p.exit_code==77&&word(12)==1&&word(14)==1&&word(16)=='a'&&word(38)==1&&word(40)==77&&word(42)==1);
    CHECK(!wm.count&&released==1&&!ug_native_window(&ug,h)&&!um_post(&u,h,1,1,1));
    CHECK(p.cpu.r[X86_SP]==p.loaded.stack.offset&&u.depth==0);
#ifndef AARCH64_PROBE
    printf("guest metrics: %llu x86 instructions, %llu imports dispatched, %u callbacks\n",
           (unsigned long long)p.instructions,(unsigned long long)p.api_calls,u.callbacks);
#endif
    finish();OUTPUT("PASS MSGDEMO guest window / draw / wait / keyboard / nested send / quit\n");
}
static void invalid(const unsigned char *b,size_t n,w16_err e,unsigned loans){
    load(b,n);CHECK(run(4)==UM_FAULT&&p.diag.abi==e&&lent==loans);finish();
}
static void refuse(const unsigned char *b,size_t n,bool created){
    load(b,n);CHECK(run(9)==UM_EXIT&&p.exit_code==33&&word(4)==0&&word(6)==1);
    CHECK(word(8)==(unsigned)created&&word(12)==(unsigned)created&&word(14)==1);
    CHECK(!wm.count&&lent==1&&released==1&&p.cpu.r[X86_SP]==p.loaded.stack.offset);
    finish();
}
static void capacity(void){
    load(fx_MSGDEMO,sizeof fx_MSGDEMO);CHECK(run(16)==UM_WAIT);uint16_t h=word(4);
    for(unsigned i=0;i<UM_QUEUE;++i)CHECK(um_post(&u,h,0x777,(uint16_t)i,0));
    CHECK(!um_post(&u,h,0x777,70,0));um_post_quit(&u,56);
    CHECK(run(100)==UM_EXIT&&p.exit_code==56&&u.count==0);finish();
}
int main(void){
    normal();
    invalid(fx_BADCLASS,sizeof fx_BADCLASS,W16_E_BOUNDS,0);OUTPUT("PASS far WNDCLASS span rejected\n");
    invalid(fx_BADPROC,sizeof fx_BADPROC,W16_E_ACCESS,0);OUTPUT("PASS data callback selector rejected\n");
    invalid(fx_BADMSG,sizeof fx_BADMSG,W16_E_BOUNDS,1);OUTPUT("PASS far MSG span rejected\n");
    invalid(fx_BADRETF,sizeof fx_BADRETF,W16_E_RETURN,1);OUTPUT("PASS wrong callback stack cleanup rejected\n");
    refuse(fx_REJECTNC,sizeof fx_REJECTNC,false);OUTPUT("PASS rejected WM_NCCREATE cleanup and zero HWND\n");
    refuse(fx_REJECTCREATE,sizeof fx_REJECTCREATE,true);OUTPUT("PASS rejected WM_CREATE cleanup and zero HWND\n");
    capacity();OUTPUT("PASS queue capacity, independent quit, teardown\n");
    OUTPUT("USERMSG_PASS 8 groups\n");return 0;
}
