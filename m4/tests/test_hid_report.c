#include "hid_report.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
/* Independently authored descriptor fixtures, not a reconstruction of VMware
   descriptors. Same grammar as USB HID 1.11 short items. */
static const uint8_t abs5[]={
 0x05,1,0x09,2,0xa1,1,0x09,1,0xa1,0,0x85,5,
 0x05,9,0x19,1,0x29,3,0x15,0,0x25,1,0x75,1,0x95,3,0x81,2,
 0x75,5,0x95,1,0x81,3,
 0x05,1,0x09,0x30,0x09,0x31,0x15,0,0x26,0xff,0xff,0x75,16,0x95,2,0x81,2,
 0xc0,0xc0
};
static const uint8_t rel12[]={
 0x05,1,0x09,2,0xa1,1,0x09,1,0xa1,0,0x85,3,
 0x05,9,0x19,1,0x29,3,0x15,0,0x25,1,0x75,1,0x95,3,0x81,2,
 0x05,1,0x09,0x30,0x09,0x31,0x16,0x00,0xf8,0x26,0xff,0x07,0x75,12,0x95,2,0x81,6,
 0x75,5,0x95,1,0x81,3,0xc0,0xc0
};
static const uint8_t separated[]={
 0x05,1,0x09,2,0xa1,1,0x09,1,0xa1,0,0x85,1,
 0x09,0x30,0x09,0x31,0x16,0x00,0x80,0x26,0xff,0x7f,0x75,16,0x95,2,0x81,2,
 0x85,2,0x05,9,0x19,1,0x29,3,0x15,0,0x25,1,0x75,1,0x95,3,0x81,2,
 0x75,5,0x95,1,0x81,3,0xc0,0xc0
};
static void drain(hid_state*s){while(hid_peek(s))hid_pop(s);}
static hid_event take(hid_state*s,enum hid_kind kind){const hid_event*p=hid_peek(s);assert(p&&p->kind==kind);hid_event e=*p;hid_pop(s);return e;}
static void valid(void){
 hr_mouse m;hid_state s={0};assert(hid_init(&s,320,240));
 assert(hr_parse(&m,abs5,sizeof abs5,6)==HR_OK&&m.numbered&&m.count==1&&m.ids[0].x.width==16);
 uint8_t a[]={5,1,0xff,0xff,0x00,0x80};
 assert(hr_feed(&m,&s,a,sizeof a)==HID_OK);
 hid_event e=take(&s,HID_MOVE);assert(e.x==319&&e.y==119);assert(take(&s,HID_BUTTON_DOWN).button==1);
 assert(hr_feed(&m,&s,a,sizeof a)==HID_OK&&!s.count);a[1]=0;
 assert(hr_feed(&m,&s,a,sizeof a)==HID_OK&&take(&s,HID_BUTTON_UP).button==1);
 assert(hr_feed(&m,&s,a,5)==HID_BAD);a[0]=6;assert(hr_feed(&m,&s,a,6)==HID_BAD&&s.x==319);
 assert(hr_parse(&m,rel12,sizeof rel12,5)==HR_OK);assert(hid_init(&s,320,240));
 assert(hid_pointer(&s,100,100,0)==HID_OK);drain(&s);
 /* Report ID, 3 buttons, 12 signed X (-10), 12 signed Y (+29), 5 pad. */
 uint32_t bits=2u|((0xff6u)<<3)|(29u<<15);
 uint8_t r[]={3,(uint8_t)bits,(uint8_t)(bits>>8),(uint8_t)(bits>>16),(uint8_t)(bits>>24)};
 assert(hr_feed(&m,&s,r,sizeof r)==HID_OK);
 e=take(&s,HID_MOVE);assert(e.x==90&&e.y==129);assert(take(&s,HID_BUTTON_DOWN).button==2);
 assert(hr_parse(&m,separated,sizeof separated,5)==HR_OK);assert(hid_init(&s,320,240));
 uint8_t button[]={2,1},xy[]={1,0,0x80,0xff,0x7f};
 assert(hr_feed(&m,&s,button,sizeof button)==HID_OK&&s.buttons==1);drain(&s);
 assert(hr_feed(&m,&s,xy,sizeof xy)==HID_OK&&s.x==0&&s.y==239&&s.buttons==1);
 assert(take(&s,HID_MOVE).y==239&&!s.count);button[1]=0;
 assert(hr_feed(&m,&s,button,sizeof button)==HID_OK&&take(&s,HID_BUTTON_UP).button==1);
}
static void backpressure(void){
 hr_mouse m;hid_state s={0};assert(hr_parse(&m,abs5,sizeof abs5,6)==HR_OK);assert(hid_init(&s,320,240));
 for(unsigned i=0;i<HID_QUEUE;++i)assert(hid_pointer(&s,0,(int32_t)(i%2+1),0)==HID_OK);
 assert(s.count==HID_QUEUE);uint8_t p[]={5,7,0xff,0xff,0xff,0xff};
 int32_t x=s.x,y=s.y;assert(hr_feed(&m,&s,p,sizeof p)==HID_FULL&&s.x==x&&s.y==y&&s.buttons==0);
 drain(&s);assert(hr_feed(&m,&s,p,sizeof p)==HID_OK);assert(take(&s,HID_MOVE).x==319);
 for(unsigned i=1;i<=3;++i)assert(take(&s,HID_BUTTON_DOWN).button==i);
}
static void composite(void){
 /* Actual 59-byte standard descriptor observed in the isolated Fusion diagnostic.
    This is device-provided interface metadata, not reconstructed report bytes. */
 const uint8_t cfg[]={0x09,0x02,0x3B,0x00,0x02,0x01,0x01,0xC0,0x00,
 0x09,0x04,0x00,0x00,0x01,0x03,0x00,0x00,0x01,0x09,0x21,0x10,0x01,0x00,0x01,0x22,0x42,0x00,0x07,0x05,0x81,0x03,0x08,0x00,0x01,
 0x09,0x04,0x01,0x00,0x01,0x03,0x00,0x00,0x01,0x09,0x21,0x10,0x01,0x00,0x01,0x22,0x41,0x00,0x07,0x05,0x82,0x03,0x08,0x00,0x01};
 hr_pipe p[HR_PIPES];assert(sizeof cfg==59&&hr_find_pipes(cfg,sizeof cfg,p)==2);
 assert(p[0].iface==0&&p[0].address==0x81&&p[0].report_length==0x42&&p[0].max_packet==8);
 assert(p[1].iface==1&&p[1].address==0x82&&p[1].report_length==0x41&&p[1].max_packet==8);
 uint8_t bad[sizeof cfg];memcpy(bad,cfg,sizeof cfg);bad[54]=0x81;
 assert(hr_find_pipes(bad,sizeof bad,p)==0); /* duplicate endpoint address */
 puts("PASS real Fusion 59-byte configuration metadata -> 2 distinct report interfaces, endpoints 81/82, lengths 42/41");
}
static const uint8_t fusion_abs[]={ 0x05,0x01,0x09,0x02,0xa1,0x01,0x09,0x01,0xa1,0x00,0x05,0x09,0x19,0x01,0x29,0x10,0x15,0x00,0x25,0x01,0x75,0x01,0x95,0x10,0x81,0x02,0x05,0x01,0x09,0x30,0x09,0x31,0x15,0x00,0x27,0xff,0x7f,0x00,0x00,0x75,0x10,0x95,0x02,0x81,0x02,0x09,0x38,0x15,0x81,0x25,0x7f,0x75,0x08,0x95,0x01,0x81,0x06,0x05,0x0c,0x0a,0x38,0x02,0x81,0x06,0xc0,0xc0 };
static const uint8_t fusion_rel[]={ 0x05,0x01,0x09,0x02,0xa1,0x01,0x09,0x01,0xa1,0x00,0x05,0x09,0x19,0x01,0x29,0x10,0x15,0x00,0x25,0x01,0x75,0x01,0x95,0x10,0x81,0x02,0x05,0x01,0x09,0x30,0x09,0x31,0x16,0x01,0x80,0x26,0xff,0x7f,0x75,0x10,0x95,0x02,0x81,0x06,0x09,0x38,0x15,0x81,0x25,0x7f,0x75,0x08,0x95,0x01,0x81,0x06,0x05,0x0c,0x0a,0x38,0x02,0x81,0x06,0xc0,0xc0 };
static void actual_fusion(void){
 /* Exact hardware report-descriptor bytes and one 8-byte raw report captured
    from the user's isolated VMware virtual device 0e0f:0003; no guessed ABI. */
 hr_mouse m;hid_state s={0};assert(hid_init(&s,320,240));
 assert(sizeof fusion_abs==66&&hr_parse(&m,fusion_abs,sizeof fusion_abs,8)==HR_OK&&!m.numbered&&m.count==1);
 assert(m.ids[0].x.width==16&&m.ids[0].x.bit==16&&!m.ids[0].x.relative&&m.ids[0].y.bit==32);
 uint8_t trace[]={0,0,0x7a,0x2a,0xa9,0x62,0,0};
 assert(hr_feed(&m,&s,trace,sizeof trace)==HID_OK);
 hid_event e=take(&s,HID_MOVE);assert(e.x==105&&e.y==184&&!s.count);
 trace[0]=1;trace[1]=0x80; /* extra button 16 deliberately not mapped */
 assert(hr_feed(&m,&s,trace,sizeof trace)==HID_OK&&s.buttons==1&&take(&s,HID_BUTTON_DOWN).button==1);
 trace[0]=0;assert(hr_feed(&m,&s,trace,sizeof trace)==HID_OK&&take(&s,HID_BUTTON_UP).button==1);
 assert(sizeof fusion_rel==65&&hr_parse(&m,fusion_rel,sizeof fusion_rel,8)==HR_OK&&!m.numbered&&m.ids[0].x.relative&&m.ids[0].y.relative);
 assert(hid_init(&s,320,240)&&hid_pointer(&s,100,100,0)==HID_OK);drain(&s);
 uint8_t move[]={3,0,0xf6,0xff,20,0,0,0};
 assert(hr_feed(&m,&s,move,sizeof move)==HID_OK);
 e=take(&s,HID_MOVE);assert(e.x==90&&e.y==120);
 assert(take(&s,HID_BUTTON_DOWN).button==1&&take(&s,HID_BUTTON_DOWN).button==2&&!s.count);
 puts("PASS exact VMware 66-byte absolute/65-byte relative descriptors + actual raw 8-byte report -> x105 y184");
}
static void malformed(void){
 hr_mouse m={0};assert(hr_parse(&m,abs5,sizeof abs5,5)==HR_LIMIT);
 assert(hr_parse(&m,abs5,sizeof abs5-1,6)==HR_BAD);
 uint8_t bad[]={0xfe,1,2,3};assert(hr_parse(&m,bad,sizeof bad,6)==HR_UNSUPPORTED);
 uint8_t onlykey[]={5,1,9,6,0xa1,1,0xc0};assert(hr_parse(&m,onlykey,sizeof onlykey,6)==HR_NO_POINTER);
 uint8_t cfg[]={9,2,34,0,1,1,0,0x80,20,9,4,0,0,1,3,0,0,0,9,0x21,0x11,1,0,1,0x22,sizeof abs5,0,7,5,0x81,3,6,0,10};
 hr_pipe p;assert(hr_find_pipe(cfg,sizeof cfg,&p)&&p.report_length==sizeof abs5&&p.max_packet==6&&p.proto==0);
 for(size_t n=0;n<sizeof cfg;++n)assert(!hr_find_pipe(cfg,n,&p));
 cfg[20]=0;cfg[23]=2;assert(!hr_find_pipe(cfg,sizeof cfg,&p));
}
static uint32_t seed=0x5f12ca37;
static uint32_t rng(void){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;}
static void fuzz(void){
 unsigned good=0,bad=0;
 for(unsigned i=0;i<200000;++i){
  uint8_t p[100];size_t n=sizeof abs5;memcpy(p,abs5,n);
  if(i%4==0){n=rng()%sizeof p;for(size_t j=0;j<n;++j)p[j]=(uint8_t)rng();}
  else for(unsigned k=0;k<i%4;++k)p[rng()%n]=(uint8_t)rng();
  hr_mouse m={0};enum hr_result r=hr_parse(&m,p,n,(rng()%64)+1);
  if(r!=HR_OK){++bad;continue;}++good;
  hid_state s={0};assert(hid_init(&s,320,240));
  for(unsigned j=0;j<4;++j){
   uint8_t b[64];for(unsigned k=0;k<64;++k)b[k]=(uint8_t)rng();
   unsigned len=rng()%65;enum hid_status e=hr_feed(&m,&s,b,len);
   assert(s.count<=HID_QUEUE&&s.x>=0&&s.x<320&&s.y>=0&&s.y<240);
   if(e!=HID_OK)assert(e==HID_BAD||e==HID_FULL);
  }
 }
 assert(good>1000&&bad>1000);printf("PASS 200000 mutated HID descriptors (valid=%u rejected=%u) and bounded report reads\n",good,bad);
}
int main(void){actual_fusion();composite();valid();backpressure();malformed();fuzz();puts("PASS HID report ID, unsigned absolute, signed non-byte relative, split buttons, descriptor bounds, transactional queue");}
