/* White-box fusion endpoint merge; tests independent report snapshots and
   transactional pointer delivery on the exact descriptor shapes. */
#include "../modules/input/xh_multi.c"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static const uint8_t absd[]={5,1,9,2,0xa1,1,9,1,0xa1,0,5,9,0x19,1,0x29,16,0x15,0,0x25,1,0x75,1,0x95,16,0x81,2,5,1,9,0x30,9,0x31,0x15,0,0x27,0xff,0x7f,0,0,0x75,16,0x95,2,0x81,2,9,0x38,0x15,0x81,0x25,0x7f,0x75,8,0x95,1,0x81,6,5,0xc,0xa,0x38,2,0x81,6,0xc0,0xc0};
static const uint8_t reld[]={5,1,9,2,0xa1,1,9,1,0xa1,0,5,9,0x19,1,0x29,16,0x15,0,0x25,1,0x75,1,0x95,16,0x81,2,5,1,9,0x30,9,0x31,0x16,1,0x80,0x26,0xff,0x7f,0x75,16,0x95,2,0x81,6,9,0x38,0x15,0x81,0x25,0x7f,0x75,8,0x95,1,0x81,6,5,0xc,0xa,0x38,2,0x81,6,0xc0,0xc0};
static xm_host h;static hid_state s;
static void drain(void){while(hid_peek(&s))hid_pop(&s);}
static unsigned count(enum hid_kind k){unsigned n=0;while(hid_peek(&s)){if(hid_peek(&s)->kind==k)++n;hid_pop(&s);}return n;}
static enum hid_status report(unsigned j,uint8_t buttons,uint16_t x,uint16_t y){
 uint8_t p[]={buttons,0,(uint8_t)x,(uint8_t)(x>>8),(uint8_t)y,(uint8_t)(y>>8),0,0};
 memcpy(h.saved,p,8);h.actual=8;return merge_report(&h,&h.dev[0],j,&s);
}
int main(void){
 xm_device*d=&h.dev[0];d->candidate_count=2;d->selected_candidate=0;
 assert(hr_parse(&d->candidates[0].layout,absd,sizeof absd,8)==HR_OK);
 assert(hr_parse(&d->candidates[1].layout,reld,sizeof reld,8)==HR_OK);
 assert(hid_init(&s,320,240));
 assert(xm_viewport(&h,800,600,80,60,2,320,240));assert(!xm_viewport(&h,800,600,300,60,2,320,240));
 assert(report(0,0,16384,8192)==HID_OK&&s.x==159&&s.y==44);drain();
 /* Relative interface carries click only, not movement; absolute endpoint may
    report a redundant zero button snapshot while other source still held. */
 assert(report(1,1,20,20)==HID_OK&&s.x==159&&s.y==44&&s.buttons==1&&count(HID_BUTTON_DOWN)==1);
 assert(report(0,0,16384,8192)==HID_OK&&s.buttons==1&&!s.count);
 assert(report(1,0,0,0)==HID_OK&&s.buttons==0&&count(HID_BUTTON_UP)==1);
 /* Mirrored transitions deduplicate; release only once both snapshots zero. */
 assert(report(0,1,16384,8192)==HID_OK&&report(1,1,0,0)==HID_OK&&count(HID_BUTTON_DOWN)==1);
 assert(report(0,0,16384,8192)==HID_OK&&s.buttons==1&&!s.count);
 assert(report(1,0,0,0)==HID_OK&&s.buttons==0&&count(HID_BUTTON_UP)==1);
 assert(d->candidates[0].down==1&&d->candidates[0].up==1&&d->candidates[1].down==2&&d->candidates[1].up==2);
 for(unsigned i=0;i<HID_QUEUE;++i)assert(hid_pointer(&s,1,(int)(i&1),0)==HID_OK);
 assert(report(1,1,0,0)==HID_FULL&&d->candidates[1].buttons==0&&d->candidates[1].down==2&&s.buttons==0);
 drain();assert(report(1,1,0,0)==HID_OK&&d->candidates[1].buttons==1&&d->candidates[1].down==3&&count(HID_BUTTON_DOWN)==1);
 assert(report(1,0,0,0)==HID_OK);drain();
 assert(report(0,0,0,0)==HID_OK&&s.x==0&&s.y==0);
 assert(report(0,0,32767,32767)==HID_OK&&s.x==319&&s.y==239);
 puts("PASS two endpoint snapshots: relative-only button, duplicate press/release, no phantom release, queue atomicity, centered GOP clipping/scale");
}
