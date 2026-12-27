#include "hid_win16.h"
#include "hid_wm.h"
#include "usb_boot.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void flush(hid_state*s){while(hid_peek(s))hid_pop(s);}
static hid_event take(hid_state*s,enum hid_kind k){assert(hid_peek(s));hid_event e=*hid_peek(s);assert(e.kind==k);hid_pop(s);return e;}
static enum hid_status kb(hid_state*s,int m,int a,int b){const uint8_t r[]={m,0,a,b,0,0,0,0};return hid_interrupt_in(s,1,r,sizeof r);}
static void core(void){
 hid_state s={0};assert(hid_init(&s,40,30));assert(!hid_init(NULL,2,2));assert(!hid_init(&s,0,9));
 assert(kb(&s,2,4,4)==HID_OK);assert(s.count==3);assert(take(&s,HID_KEY_DOWN).scan==0x2a);
 assert(take(&s,HID_KEY_DOWN).usage==4);assert(take(&s,HID_CHAR).ch=='A');assert(kb(&s,2,4,0)==HID_OK&&!s.count);
 assert(kb(&s,0,1,1)==HID_ROLLOVER&&s.mods==2&&s.keys[0]==4&&!s.count);
 assert(kb(&s,0,2,0)==HID_ROLLOVER);assert(kb(&s,0,3,0)==HID_ROLLOVER);assert(kb(&s,0,0xe1,0)==HID_BAD);
 assert(kb(&s,0,4,0x39)==HID_OK);assert(s.caps);flush(&s);
 assert(kb(&s,2,5,0)==HID_OK);take(&s,HID_KEY_UP);take(&s,HID_KEY_UP);take(&s,HID_KEY_DOWN);
 take(&s,HID_KEY_DOWN);assert(take(&s,HID_CHAR).ch=='b');assert(!s.count);
 assert(kb(&s,1,6,0)==HID_OK);while(hid_peek(&s)){assert(hid_peek(&s)->kind!=HID_CHAR);hid_pop(&s);}
 assert(hid_disconnect(&s,1)==HID_OK&&!s.caps&&!s.mods&&!s.keys[0]);flush(&s);
 assert(hid_scan1(0x52)==0xe048&&hid_scan1(0xe4)==0xe01d&&hid_scan1(0x47)==0);
 assert(hid_ascii_us(0x27,2,false)==')'&&hid_ascii_us(0x2e,0,false)=='=');
 uint8_t report[]={5,127,254,45};assert(hid_interrupt_in(&s,2,report,sizeof report)==HID_OK);
 assert(take(&s,HID_MOVE).x==39);assert(take(&s,HID_BUTTON_DOWN).button==1);assert(take(&s,HID_BUTTON_DOWN).button==3);
 assert(s.y==0&&s.x==39);assert(hid_disconnect(&s,2)==HID_OK);take(&s,HID_BUTTON_UP);take(&s,HID_BUTTON_UP);
 assert(!s.count);assert(hid_interrupt_in(&s,1,report,3)==HID_BAD);
 /* Full queue: rejected keyboard report may be retried after consumers drain. */
 assert(kb(&s,0,4,0)==HID_OK);unsigned n=1;
 while(s.count<HID_QUEUE){report[0]=(n++&1)?1:0;report[1]=report[2]=0;assert(hid_interrupt_in(&s,2,report,3)==HID_OK);}
 assert(kb(&s,0,5,0)==HID_FULL&&s.keys[0]==4&&s.count==HID_QUEUE);
 flush(&s);assert(kb(&s,0,5,0)==HID_OK);assert(take(&s,HID_KEY_UP).usage==4);
 assert(take(&s,HID_KEY_DOWN).usage==5);assert(take(&s,HID_CHAR).ch=='b');
}
static void integration(void){
 uint32_t px[30*30]={0};wm_surface surf={px,900,30,30,30};wm_state w;wm_handle target;
 assert(wm_init(&w,&surf,0)==WM_OK);
 wm_info p={WM_DESKTOP,{5,3,25,24},0,WM_VISIBLE|WM_FOCUSABLE,0};assert(wm_create(&w,&p,&target)==WM_OK);
 hid_state s;assert(hid_init(&s,30,30));wm_message m;while(wm_poll(&w,&m)==WM_OK){}
 assert(kb(&s,0,4,0)==HID_OK);assert(hid_wm_one(&s,&w)==WM_NO_TARGET);assert(hid_wm_one(&s,&w)==WM_NO_TARGET);
 assert(hid_disconnect(&s,1)==HID_OK);assert(hid_wm_one(&s,&w)==WM_NO_TARGET);
 uint8_t click[]={1,8,7};assert(hid_interrupt_in(&s,2,click,sizeof click)==HID_OK);
 assert(hid_wm_one(&s,&w)==WM_OK&&hid_wm_one(&s,&w)==WM_OK);assert(wm_get_focus(&w)==target);
 bool seen=false;while(wm_poll(&w,&m)==WM_OK)if(m.kind==WM_EV_BUTTON_DOWN){seen=true;assert(m.target==target&&m.x==3&&m.y==4&&m.a==1);}
 assert(seen);for(unsigned i=0;i<WM_QUEUE_CAPACITY;++i)assert(wm_post(&w,target,0,0)==WM_OK);
 assert(kb(&s,2,4,0)==HID_OK);assert(hid_wm_one(&s,&w)==WM_FULL&&s.count==3);while(wm_poll(&w,&m)==WM_OK){}
 while(hid_peek(&s))assert(hid_wm_one(&s,&w)==WM_OK);
 assert(wm_poll(&w,&m)==WM_OK&&m.kind==WM_EV_KEY_DOWN&&m.target==target&&m.a==0xe1);
 assert(wm_poll(&w,&m)==WM_OK&&m.kind==WM_EV_KEY_DOWN&&m.a==4&&m.b==2);
 assert(wm_poll(&w,&m)==WM_OK&&m.kind==WM_EV_TEXT&&m.a=='A'&&m.b==2&&m.target==target);
 assert(hid_wm_one(&s,&w)==WM_EMPTY);
}
static const uint8_t config[]={9,2,25,0,1,1,0,0x80,10,9,4,3,0,1,3,1,1,0,7,5,0x81,3,8,0,8};
static void desc(void){
 hid_pipe q={0};assert(hid_find_pipe(config,sizeof config,1,&q)&&q.iface==3&&q.address==0x81&&q.max_packet==8);
 assert(!hid_find_pipe(config,sizeof config,2,&q));for(size_t n=0;n<sizeof config;++n)assert(!hid_find_pipe(config,n,0,&q));
 uint8_t b[sizeof config+4]={0};memcpy(b,config,sizeof config);b[2]=sizeof config+2;b[25]=0;
 assert(!hid_find_pipe(b,sizeof b,0,&q));b[25]=2;b[26]=0xff;assert(hid_find_pipe(b,sizeof b,0,&q));
 b[20]|=0x40;assert(!hid_find_pipe(b,sizeof b,0,&q));b[20]=0x81;b[22]=7;assert(!hid_find_pipe(b,sizeof b,0,&q));
}
static uint32_t rng=0x3a41c677;
static uint32_t rnd(void){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;}
static void soak(void){
 hid_state s={0};hid_pipe pipe;assert(hid_init(&s,640,480));unsigned total[5]={0};
 for(unsigned i=0;i<200000;++i){uint8_t p[48];for(unsigned j=0;j<sizeof p;++j)p[j]=(uint8_t)rnd();
    if(!(i%3))memcpy(p,config,sizeof config);
    p[rnd()%sizeof p]=(uint8_t)rnd();
    (void)hid_find_pipe(p,rnd()%49,rnd()%4,&pipe);
    hid_state before=s;unsigned op=rnd()%8;
    enum hid_status r=op<2?hid_disconnect(&s,(rnd()&1)+1):hid_interrupt_in(&s,(rnd()&1)+1,p,rnd()%10);
    ++total[r];if(r!=HID_OK){assert(before.count==s.count&&before.first==s.first&&before.mods==s.mods&&
        before.buttons==s.buttons&&before.caps==s.caps&&before.x==s.x&&before.y==s.y&&!memcmp(before.keys,s.keys,6));}
    if(!(rnd()%9))flush(&s);
    assert(s.count<=HID_QUEUE&&s.first<HID_QUEUE&&s.x>=0&&s.x<640&&s.y>=0&&s.y<480);
    for(unsigned a=0;a<6;++a)for(unsigned b=a+1;b<6;++b)assert(!s.keys[a]||s.keys[a]!=s.keys[b]);
 }
 for(unsigned i=0;i<4;++i)assert(total[i]>0);
 printf("PASS deterministic 200000-report and descriptor soak (ok=%u malformed=%u rollover=%u backpressure=%u)\n",total[0],total[1],total[2],total[3]);
}
static void keydata(void){
 hid_state s={0};assert(hid_init(&s,1,1));kb(&s,4,0x52,0);
 hid_event a=take(&s,HID_KEY_DOWN),k=take(&s,HID_KEY_DOWN);
 assert(hid_vk_us(a.usage)==0x12&&hid_keydata(&a)==0x00380001);
 assert(hid_vk_us(k.usage)==0x26&&hid_keydata(&k)==0x21480001);
 assert(!hid_peek(&s));assert(hid_disconnect(&s,1)==HID_OK);
 k=take(&s,HID_KEY_UP);assert(hid_keydata(&k)==0xe1480001);
 a=take(&s,HID_KEY_UP);assert(hid_keydata(&a)==0xe0380001);
 assert(hid_vk_us(4)=='A'&&hid_vk_us(0x27)=='0'&&hid_vk_us(0xff)==0&&hid_vk_us(0x3a)==0x70);
 assert(!hid_keydata(NULL));
}
int main(void){keydata();core();integration();desc();soak();puts("PASS HID transitions, caps, rollover, detach, atomic backpressure, bounds, descriptors and focused WM delivery");}
