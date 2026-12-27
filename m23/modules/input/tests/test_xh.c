#include "xhci_boot.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static xh_dma mem;static xh_host h;
struct sim{uint32_t r[4096];unsigned writes;uint64_t clock;};
static uint32_t rd(void*c,size_t o){struct sim*s=c;assert(o%4==0&&o<sizeof s->r);return s->r[o/4];}
static void wr(void*c,size_t o,uint32_t v){struct sim*s=c;assert(o%4==0&&o<sizeof s->r);++s->writes;s->r[o/4]=v;}
static void fence(void*c){(void)c;}
static uint64_t ms(void*c){return ((struct sim*)c)->clock++;}
static void mk(struct sim*s){memset(s,0,sizeof *s);s->r[0]=0x1000040;s->r[1]=(1u<<24)|8;
 s->r[4]=1;s->r[5]=0x2000;s->r[6]=0x1000;}
static xh_result start(struct sim*s,size_t n,uint64_t pa){
 xh_bus b={s,n,rd,wr,ms,fence,NULL};return xh_start(&h,&b,&mem,pa,0,0);
}
int main(void){
 struct sim s;mk(&s);assert(start(&s,64,4096)==XH_UNSUPPORTED&&!s.writes);
 mk(&s);s.r[4]=0;assert(start(&s,16384,UINT64_C(0x100000000))==XH_UNSUPPORTED&&!s.writes);
 mk(&s);s.r[5]=0xfffffff0;assert(start(&s,16384,4096)==XH_UNSUPPORTED&&!s.writes);
 mk(&s);assert(start(&s,16384,1234)==XH_BAD_ARG&&!s.writes);
 mk(&s);s.r[2]=1u<<27;assert(start(&s,16384,4096)==XH_UNSUPPORTED&&!s.writes);
 mk(&s);s.r[4]|=(0x20u<<16);s.r[0x20]=1u|(1u<<16);
 assert(start(&s,16384,4096)==XH_UNSUPPORTED&&!s.writes);
 mk(&s);assert(start(&s,16384,4096)==XH_TIMEOUT&&s.writes==1);
 mk(&s);s.r[(0x40+4)/4]=1;assert(start(&s,16384,4096)==XH_TIMEOUT&&s.writes==2);
 puts("PASS xHCI fail-closed invalid BAR, aperture, low32 DMA, alignment, scratchpads, legacy ownership, halt and reset timeouts");
}
