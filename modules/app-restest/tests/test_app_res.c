#include "app.h"
#include "resapi.h"
#include "fixtures.h"
#ifdef AARCH64_PROBE
#include "a64_runtime.h"
#define CHECK(e) do{++checks;if(!(e))probe_fail(#e);}while(0)
#else
#include <stdio.h>
#include <stdlib.h>
#define CHECK(e) do{++checks;if(!(e)){fprintf(stderr,"%d: %s (%s phase %d NE %s ABI %s CPU %s RES %s ip %04x)\n",__LINE__,#e,app_status_name(p.diag.status),(int)p.diag.phase,ne_status_name(p.diag.ne.code),w16_error_name(p.diag.abi),x86_result_name(p.diag.cpu),w16_error_name(res_error(&r)),p.cpu.ip);exit(1);}}while(0)
#endif
static app_process p;
static resapi r;
static uint8_t arena[1024],heap[256],pool[16];
static unsigned checks,setup,cleanup,reclaimed;
static w16_err configure(void *ctx,w16_vm *vm){
    CHECK(ctx==&r);++setup;
    w16_err e=res_init(&r,vm,pool,sizeof pool);if(e!=W16_OK)return e;
    return res_install(&r);
}
static void teardown(void *ctx,w16_vm *vm){
    CHECK(ctx==&r&&vm==&p.vm);++cleanup;
    /* In app_unload this hook precedes VM reset. Release outstanding guest
     * references even after faults/early exit; no borrowed NE view survives. */
    for(unsigned i=0;i<RES_MAX_RECORDS;++i)while(r.record[i].refs){
        CHECK(res_free(&r,r.record[i].data)==0);++reclaimed;
    }
    for(unsigned i=0;i<RES_MAX_MODULES;++i)if(r.module[i].module)CHECK(res_unregister(&r,r.module[i].module)==W16_OK);
    CHECK(res_uninstall(&r)==W16_OK);
}
static const app_services services={configure,teardown,&r};
static uint16_t get16(unsigned n){
    uint8_t b[2];CHECK(w16_mem_read(&p.vm,w16_ptr(p.loaded.ds,(uint16_t)n),b,2)==W16_OK);
    return (uint16_t)(b[0]+256u*b[1]);
}
static app_status run(void){
    for(unsigned i=0;i<100;++i){
        uint32_t used=0;app_status e=app_run(&p,3,&used);CHECK(used<=3);
        if(e!=APP_BUDGET)return e;
        CHECK(used==3);
    }
    return APP_E_STATE;
}
static void scenario(const uint8_t *file,size_t n,unsigned mode){
    CHECK(app_load(&p,file,n,"RESCHECK",&services)==APP_OK);
    CHECK(p.import_count==5&&p.image.resource_count==1&&p.module);
    CHECK(res_register(&r,p.module,&p.image)==W16_OK);
    uint16_t initial_sp=p.cpu.r[X86_SP];CHECK(initial_sp>32);
    app_status result=run();
    if(mode==1){
        CHECK(result==APP_FAULT&&p.diag.cpu==X86_MEMORY&&p.diag.fault.access==X86_READ);
    }else CHECK(result==APP_STOP&&p.exit_code==42);
    CHECK(p.cpu.r[X86_SP]==initial_sp);
    CHECK(get16(0)!=0&&get16(2)==4&&get16(4)==0);
    uint16_t a=get16(6),b=get16(8);CHECK(a&&a==b);
    CHECK(get16(10)==0&&get16(12)!=0);
    CHECK(get16(14)==0x4f52&&get16(16)==0x214b&&get16(18)==0&&get16(20)==0x4f52);
    w16_far address=w16_ptr(get16(12),get16(10));
    if(mode==2){
        CHECK(p.api_calls==6&&res_lock(&r,a)==address&&w16_mem_map(&p.vm,address,4,W16_SEG_READ)!=0);
    }else{
        CHECK(p.api_calls==7&&get16(22)==0&&!res_lock(&r,a));
        CHECK(w16_mem_map(&p.vm,address,1,W16_SEG_READ)==0);
        if(mode==1)CHECK(p.diag.fault.selector==w16_sel(address));
    }
    CHECK(w16_mem_map(&p.vm,address,1,W16_SEG_WRITE)==0);
    CHECK(app_unload(&p)==APP_OK&&p.state==APP_EMPTY);
    CHECK(w16_mem_map(&p.vm,address,1,W16_SEG_READ)==0);
    CHECK(!r.installed&&!r.module[0].module);
}
int main(void){
    CHECK(app_init(&p,arena,sizeof arena,heap,sizeof heap)==APP_OK);
    scenario(res_normal,sizeof res_normal,0);
    scenario(res_stale,sizeof res_stale,1);
    scenario(res_leak,sizeof res_leak,2);
    CHECK(setup==3&&cleanup==3&&reclaimed==1);
#ifdef AARCH64_PROBE
    probe_log("ARM64 NE RESOURCE APP PASS: real guest far calls, ES:BX data, stale pointer fault, unload cleanup\n");
    probe_done(0);
#else
    printf("PASS NE resource app: %u assertions, normal/stale/leak fixtures\n",checks);
    return 0;
#endif
}
