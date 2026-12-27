#include "m4_mouse_probe.h"
#include "shell.h"
#include "m23_input.h"
#include "wm.h"
#include "efi.h"
#include "font.h"
static uint32_t px[M3_W*M3_H];
static wm_canvas canvas;
static char text[64];static size_t used;
static void reset(void){used=0;text[0]=0;}
static void add(const char*s){while(*s&&used+1<sizeof text)text[used++]=*s++;text[used]=0;}
static void hex(unsigned v,unsigned digits){static const char d[]="0123456789ABCDEF";while(digits&&used+1<sizeof text){--digits;text[used++]=d[(v>>(digits*4u))&15u];}text[used]=0;}
static void draw(unsigned x,unsigned y,const char*s,uint32_t color){
 for(;*s&&x+5<M3_W;x+=6){unsigned c=(uint8_t)*s++;if(c<32||c>126)c='?';
  for(unsigned j=0;j<7;++j)for(unsigned i=0;i<5;++i)if(font[c-32][j]&(1u<<(4-i)))wm_pixel(&canvas,(int)(x+i),(int)(y+j),color);}
}
static void row(unsigned y){draw(5,y,text,0xeee9cf);reset();}
static void rawrow(unsigned y,const uint8_t*p,unsigned n){
 for(unsigned i=0;i<n;++i){hex(p[i],2);add(" ");}
 row(y);
}
static unsigned page;
static unsigned config_pages(const m4_mouse_snapshot*d){unsigned n=(d->config_length+95)/96;return n>3?3:n?n:1;}
static void present(const m4_mouse_snapshot*d){
 wm_surface surf={px,M3_W*M3_H,M3_W,M3_W,M3_H};wm_canvas_for(&canvas,&surf);
 wm_fill(&canvas,(wm_rect){0,0,M3_W,M3_H},0x172b3b);
 wm_fill(&canvas,(wm_rect){3,3,M3_W-3,17},0x163b66);
 draw(8,6,"M4 MOUSE PROBE2   F9 PAGE / F10 CLOSE",0xffffff);
 reset();add("VID:PID ");hex(d->vid,4);add(":");hex(d->pid,4);add("  PORT ");hex(d->port,2);add(" SLOT ");hex(d->slot,2);row(21);
 add("ACTIVE ");add(d->active?"YES":"NO");add("  MODE ");add(d->report?"REPORT":"BOOT / NONE");
 add("  FOUND ");add(d->found?"YES":"NO");row(31);
 add("IF ");hex(d->iface,2);add(" EP ");hex(d->ep,2);add(" INT ");hex(d->interval,2);
 add(" PKT ");hex(d->max_packet,2);row(41);
 if(page>0){
  unsigned pg=page-1,cp=config_pages(d);
  if(pg<cp){
    add("CONFIG LEN ");hex(d->config_length,4);add("  LOOKUP ");hex(d->config_flags,2);add(" STAGE ");hex(d->stage,2);row(51);
    add("BOOT BIT1 REPORT BIT2 CHOSEN BIT4  PAGE ");hex(pg,1);row(61);
    unsigned start=pg*96,end=d->config_length;if(end>sizeof d->config)end=sizeof d->config;
    if(end>start+96)end=start+96;
    draw(5,73,"CONFIGURATION DESCRIPTOR RAW:",0x8dd9e4);
    for(unsigned j=start;j<end;j+=16)rawrow(83+(j-start)/16*10,d->config+j,end-j>16?16:end-j);
  }else{
   unsigned k=pg-cp;
   if(k<d->candidates&&k<HR_PIPES){
    const hr_pipe*q=&d->candidate[k];
    add("CANDIDATE ");hex(k,1);add(" IF ");hex(q->iface,2);add(" EP ");hex(q->address,2);add(" PARSE ");hex(d->candidate_result[k],3);row(51);
    add("REPORT DESC LEN ");hex(q->report_length,4);add(" CHOSEN ");add(d->active&&d->selected==k?"YES":"NO");row(61);
    draw(5,73,"REPORT DESCRIPTOR RAW FIRST 96 BYTES:",0x8dd9e4);
    unsigned end=q->report_length;if(end>96)end=96;
    for(unsigned j=0;j<end;j+=16)rawrow(83+j/16*10,d->candidate_desc[k]+j,end-j>16?16:end-j);
   }
  }
  add("CANDIDATES ");hex(d->candidates,1);add(" CHOSEN ");hex(d->selected,1);add(" REPORTS ");hex(d->received,8);row(150);
  add("CURSOR ");hex((unsigned)d->x,3);add("/");hex((unsigned)d->y,3);add(" BTNS ");hex(d->buttons,2);row(164);
  draw(5,181,"F9 NEXT PAGE; F10 SAFE SHUTDOWN",0xffffff);
  m3_present(px,M3_W,M3_H);return;
 }
 add("DESC LEN ");hex(d->descriptor_length,4);add("  PARSE ");hex(d->parser_result,3);row(51);
 for(unsigned i=0;i<d->layout.count&&i<HR_IDS;++i)if(d->layout.ids[i].x.width){
  const hr_id*q=&d->layout.ids[i];add("ID ");hex(q->id,2);add(q->x.relative?" REL ":" ABS ");
  add("X ");hex(q->x.bit,3);add("/");hex(q->x.width,2);add(" Y ");hex(q->y.bit,3);add("/");hex(q->y.width,2);row(61);break;}
 draw(5,73,"EP COUNT DOWN UP BTN RESULT",0x8dd9e4);
 for(unsigned i=0;i<d->candidates&&i<HR_PIPES;++i){
  hex(d->candidate[i].address,2);add(" ");hex(d->reports[i],8);add(" ");hex(d->down[i],4);add(" ");hex(d->up[i],4);add(" ");hex(d->buttons_by[i],2);add(" ");hex(d->packet_result[i],2);row(83+i*20);
  unsigned n=d->packet_len[i]>8?8:d->packet_len[i];rawrow(93+i*20,d->packet[i],n);}

 add("MOUSE REPORTS ");hex(d->received,8);add("  RESULT ");hex(d->result,2);row(116);
 add("LATEST RAW ");hex(d->raw_length,2);add(" BYTES:");row(126);
 unsigned m=d->raw_length>16?16:d->raw_length;rawrow(136,d->raw,m);
 add("CURSOR X ");hex((unsigned)d->x,4);add(" Y ");hex((unsigned)d->y,4);add(" BUTTONS ");hex(d->buttons,2);row(148);
 wm_fill(&canvas,(wm_rect){7,161,313,232},0x304b56);
 wm_frame(&canvas,(wm_rect){7,161,313,232},0xf4bc6a);
 if(d->active){
  int x=9+d->x*300/(M3_W-1),y=163+d->y*66/(M3_H-1);
  uint32_t c=d->buttons?0xffcc00:0xffffff;
  wm_line(&canvas,x-4,y,x+4,y,c);wm_line(&canvas,x,y-4,x,y+4,c);
 }
 m3_present(px,M3_W,M3_H);
}
static void log_report(const m4_mouse_snapshot*d){
 reset();add("M4 MOUSE REPORTS ");hex(d->received,8);add(" X ");hex((unsigned)d->x,4);add(" Y ");hex((unsigned)d->y,4);add(" BTN ");hex(d->buttons,2);add("\n");m2_log(text);
}
int m4_mouse_probe(void){
 m4_mouse_snapshot s;m4_get_mouse_snapshot(&s);page=s.active?0:1;present(&s);m2_log("M4 MOUSE PROBE READY\n");
 reset();add("M4 MOUSE ACTIVE ");add(s.active?"YES":"NO");add(s.report?" REPORT\n":" BOOT/NONE\n");m2_log(text);
 uint32_t seen=s.received;uint64_t freq;__asm__ volatile("mrs %0,cntfrq_el0":"=r"(freq));
 uint64_t stamp=0;
 for(;;){
   hid_event e;int r=m3_poll_input(&e);if(r<0){(void)m23_close_input();return 0;}
   if(r>0&&e.kind==HID_KEY_DOWN&&e.usage==0x42u){
     m4_get_mouse_snapshot(&s);unsigned pages=1+config_pages(&s)+s.candidates;
     page=(page+1)%pages;present(&s);
   }
   if(r>0&&e.kind==HID_KEY_DOWN&&e.usage==0x43u){m2_log("M4 MOUSE PROBE EXIT\n");return m23_close_input();}
   uint64_t now;__asm__ volatile("isb; mrs %0,cntvct_el0":"=r"(now));
   if(now-stamp>=freq/10u){stamp=now;m4_get_mouse_snapshot(&s);
     if(seen!=s.received){seen=s.received;log_report(&s);present(&s);}}
   if(!r)m3_idle();
 }
}
