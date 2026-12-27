/* White-box USB2 reset ordering test. Uses only synthetic MMIO, never hardware. */
#include "../modules/input/xh_multi.c"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define PS (0x20+0x400+4*16)
typedef struct {uint32_t r[4096];uint32_t after;uint64_t clock;unsigned writes,pr_reads;bool reset;} mock;
static xm_host h;static xm_dma storage;
static uint32_t mr(void*c,size_t o){
 mock*m=c;assert(o%4==0&&o<sizeof m->r);
 if(o==PS&&m->reset&&m->pr_reads++>3)m->r[o/4]=m->after;
 return m->r[o/4];
}
static void mw(void*c,size_t o,uint32_t v){
 mock*m=c;assert(o%4==0&&o<sizeof m->r);++m->writes;
 if(o==PS){assert((v&(1u<<4))!=0);assert(!(v&((1u<<1)|(0x7fu<<17))));m->reset=true;}
 m->r[o/4]=v;
}
static uint64_t ticks(void*c){return ((mock*)c)->clock++;}
static void mb(void*c){(void)c;}
static void init(mock*m){
 memset(m,0,sizeof *m);
 h.bus=(xm_bus){m,sizeof m->r,mr,mw,ticks,mb,NULL};h.op=0x20;
 m->r[PS/4]=0x000202e1; /* exact observed Fusion after HCRST before PR */
}
static void port_cases(void){
 mock m;xm_device d={0};d.port=5;
 for(unsigned speed=1;speed<=3;++speed){
  init(&m);m.after=0x203u|(speed<<10);
  assert(reset_usb2_port(&h,&d)==XM_OK&&m.writes==1&&d.speed==speed&&h.stage==4&&m.pr_reads>3);
 }
 init(&m);m.after=0x203;assert(reset_usb2_port(&h,&d)==XM_UNSUPPORTED&&m.writes==1);
 init(&m);m.after=0x1203;assert(reset_usb2_port(&h,&d)==XM_UNSUPPORTED&&m.writes==1);
 init(&m);m.after=0x211;assert(reset_usb2_port(&h,&d)==XM_TIMEOUT&&m.writes==1);
 init(&m);m.r[PS/4]=0x200;assert(reset_usb2_port(&h,&d)==XM_DISCONNECTED&&!m.writes);
}
static void ctrl_init(mock*m){
 init(m);m->r[0]=0x01200020;m->r[1]=0x08001f7f;m->r[2]=0x0000007f;m->r[4]=1|(0x40<<16);
 m->r[5]=0x820;m->r[6]=0xa20;
 for(unsigned i=4;i<8;++i)m->r[(0x420+16*i)/4]=1;
}
static xm_result run(mock*m){xm_bus b={m,sizeof m->r,mr,mw,ticks,mb,NULL};return xm_start_fusion(&h,&b,&storage,4096);}
static void range_cases(void){
 mock m;ctrl_init(&m);m.r[0x40]=0x03000002;m.r[0x42]=0x0405;
 assert(run(&m)==XM_UNSUPPORTED&&!m.writes); /* explicit USB3-only */
 ctrl_init(&m);m.r[0x40]=0x02000002;m.r[0x42]=0x0305;
 assert(run(&m)==XM_UNSUPPORTED&&!m.writes); /* missing USB2 port 8 */
 ctrl_init(&m);m.r[0x40]=0x02000402;m.r[0x42]=0x0405;m.r[0x44]=0x03000002;m.r[0x46]=0x0108;
 assert(run(&m)==XM_PROTOCOL&&!m.writes); /* overlapping protocol ranges */
 ctrl_init(&m);m.r[0x40]=0x02000002;m.r[0x42]=0x0405;
 assert(run(&m)==XM_TIMEOUT&&m.writes==1&&!h.started); /* allowed range -> bounded controller halt, mock cannot complete */
}
int main(void){port_cases();range_cases();puts("PASS speed=0 pre-reset -> negotiated FS/LS/HS; invalid post-reset speed, timeout, unplug; USB3/missing/overlap no writes; verified USB2 reaches bounded halt");}
