/* Launch the assembled NE through the real reusable Win16 process entrypoint.
   This test deliberately has no knowledge of the bit-op implementation. */
#include "app.h"
#include "bits_image.h"
#ifdef X86_TEST_FREESTANDING
#include "aarch64_semihost/minic.h"
#else
#include <stdio.h>
#endif
static app_process proc;
static uint8_t arena[4096],heap[65536];
static unsigned long checks;
#define CHECK(x) do{++checks;if(!(x)){printf("BITS FAIL line %d: %s (%s/%s/%s ip %04x)\n", \
 __LINE__,#x,app_status_name(proc.diag.status),ne_status_name(proc.diag.ne.code), \
 x86_result_name(proc.diag.cpu),(unsigned)proc.diag.fault.ip);return 1;}}while(0)
#ifndef EXPECT_OLD_REJECT
static uint16_t word(const uint8_t *d,unsigned i){return (uint16_t)(d[i]+256u*d[i+1]);}
#endif
int main(void){
    app_status status; unsigned calls=0;uint32_t used=0;uint16_t sp;
    CHECK(app_init(&proc,arena,sizeof arena,heap,sizeof heap)==APP_OK);
    CHECK(app_load(&proc,fixture,sizeof fixture,"BITS",0)==APP_OK);
    CHECK(proc.import_count==1u && proc.loaded.count==2u);
    sp=proc.cpu.r[X86_SP];
    do{status=app_run(&proc,3,&used);CHECK(used<=3 && ++calls<100);}while(status==APP_BUDGET);
#ifdef EXPECT_OLD_REJECT
    CHECK(status==APP_FAULT && proc.diag.cpu==X86_UNSUPPORTED && proc.diag.fault.ip==6u);
    CHECK(proc.instructions==2 && !proc.api_calls && proc.cpu.r[X86_SP]==sp);
    printf("Baseline BITS.EXE: stopped at expected missing BTS, offset 0006, before any API calls.\n");
#else
    CHECK(status==APP_STOP && proc.state==APP_EXITED && proc.exit_code==73u);
    CHECK(proc.api_calls==1 && proc.cpu.r[X86_SP]==sp);
    const uint8_t *d=proc.maps[1].bytes;
    CHECK(word(d,0x22)==0x8000 && !word(d,0x24) && word(d,0x26)==2);
    CHECK(word(d,0x28)==0xc72a && word(d,0x2a)==0xdc72);
    CHECK((word(d,0x2c)|((uint32_t)word(d,0x2e)<<16))==w16_version(&proc.vm));
    printf("BITS.EXE: %lu x86 instructions, %u bounded slices, %lu KERNEL.GetVersion call, exit %u, words %04x:%04x:%04x / %04x:%04x.\n",
           (unsigned long)proc.instructions,calls,(unsigned long)proc.api_calls,(unsigned)proc.exit_code,
           (unsigned)word(d,0x22),(unsigned)word(d,0x24),(unsigned)word(d,0x26),
           (unsigned)word(d,0x28),(unsigned)word(d,0x2a));
#endif
    CHECK(app_unload(&proc)==APP_OK && proc.state==APP_EMPTY);
    printf("%lu application-entry assertions passed.\n",checks);
    return 0;
}
