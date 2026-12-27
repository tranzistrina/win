#include "xhci_boot.h"
#include <stddef.h>
#define TR(t) ((uint32_t)(t)<<10)
#define IOC (UINT32_C(1)<<5)
#define TIMEOUT 1000u
_Static_assert(sizeof(xh_trb)==16 && XH_RING==32,"xHCI ring ABI");
_Static_assert(offsetof(xh_dma,cmds)%512==0 && offsetof(xh_dma,events)%512==0,"ring alignment");
static void zb(volatile void*p,size_t n){volatile uint8_t*b=p;while(n--)*b++=0;}
static void tr(xh_host*h,const char*s,uint32_t n){if(h->bus.trace)h->bus.trace(h->bus.ctx,s,n);}
static uint32_t rd(xh_host*h,uint32_t off){return h->bus.read32(h->bus.ctx,off);}
static void wr(xh_host*h,uint32_t off,uint32_t v){h->bus.write32(h->bus.ctx,off,v);}
static void fence(xh_host*h){h->bus.barrier(h->bus.ctx);}
static void w64(xh_host*h,uint32_t off,uint64_t p){wr(h,off,(uint32_t)p);wr(h,off+4,(uint32_t)(p>>32));}
static uint64_t dma(xh_host*h,const volatile void*p){return h->pa+(uintptr_t)p-(uintptr_t)h->dma;}
static bool within(xh_host*h,uint32_t base,uint64_t size){return size<=h->bus.span && base<=h->bus.span-size;}
static xh_result waitbit(xh_host*h,uint32_t reg,uint32_t mask,uint32_t val){
 uint64_t start=h->bus.ms(h->bus.ctx);
 for(unsigned i=0;i<3000000u;++i){
  if((rd(h,reg)&mask)==val)return XH_OK;
  if((i&31)==0 && h->bus.ms(h->bus.ctx)-start>=TIMEOUT)break;
 }
 return XH_TIMEOUT;
}
static void put(xh_host*h,xh_trb*d,uint64_t p,uint32_t st,uint32_t f,unsigned cycle){
 d->d[0]=(uint32_t)p;d->d[1]=(uint32_t)(p>>32);d->d[2]=st;fence(h);d->d[3]=f|(uint32_t)cycle;fence(h);
}
static uint64_t push(xh_host*h,xh_trb*r,xh_ring_state*s,uint64_t p,uint32_t st,uint32_t f){
 xh_trb*d=&r[s->pos];put(h,d,p,st,f,s->cycle);
 if(++s->pos==XH_RING-1){put(h,&r[s->pos],dma(h,r),0,TR(6)|2,s->cycle);s->pos=0;s->cycle^=1;}
 return dma(h,d);
}
typedef struct { uint64_t p;uint32_t s,c; } evt;
static bool pop(xh_host*h,evt*e){
 xh_trb*t=&h->dma->events[h->er];uint32_t c=t->d[3];if((c&1)!=h->ec)return false;fence(h);
 e->c=c;e->p=t->d[0]|((uint64_t)t->d[1]<<32);e->s=t->d[2];
 if(++h->er==XH_RING){h->er=0;h->ec^=1;}
 fence(h);w64(h,h->ir+0x18,dma(h,&h->dma->events[h->er])|8);
 return true;
}
static unsigned etype(const evt*e){return (e->c>>10)&63;}
static xh_result done(xh_host*h,uint64_t ptr,unsigned type,unsigned epid,unsigned*slot){
 uint64_t start=h->bus.ms(h->bus.ctx);
 for(unsigned i=0;i<10000000u;++i){
  evt e;if(pop(h,&e)){
   if(etype(&e)==34)continue; /* root port status change */
   if(etype(&e)!=type||e.p!=ptr){tr(h,"unexpected-event",etype(&e));return XH_PROTOCOL;}
   h->last_cc=(uint8_t)(e.s>>24);
   if(h->last_cc!=1){tr(h,"completion-code",h->last_cc);return XH_HARDWARE;}
   if(type==32 && ((e.c>>16)&31)!=epid)return XH_PROTOCOL;
   if(slot)*slot=e.c>>24;
   return XH_OK;
  }
  if((i&127)==0 && h->bus.ms(h->bus.ctx)-start>=TIMEOUT)break;
 }
 return XH_TIMEOUT;
}
static xh_result cmd(xh_host*h,unsigned type,uint64_t p,unsigned slot,unsigned*out){
 uint64_t ptr=push(h,h->dma->cmds,&h->c,p,0,TR(type)|((uint32_t)slot<<24));
 wr(h,h->db,0);return done(h,ptr,33,0,out);
}
static xh_result ctrl(xh_host*h,uint8_t rt,uint8_t req,uint16_t value,uint16_t ix,uint16_t len){
 if(len>sizeof h->dma->ctrl)return XH_BAD_ARG;
 const bool in=(rt&0x80)!=0;
 uint64_t setup=rt|((uint64_t)req<<8)|((uint64_t)value<<16)|((uint64_t)ix<<32)|((uint64_t)len<<48);
 push(h,h->dma->ep0,&h->zero,setup,8,TR(2)|(1u<<6)|(len?((in?3u:2u)<<16):0));
 if(len)push(h,h->dma->ep0,&h->zero,dma(h,h->dma->ctrl),len,TR(3)|(in?(1u<<16):0));
 uint64_t p=push(h,h->dma->ep0,&h->zero,0,0,TR(4)|IOC|((!len||!in)?(1u<<16):0));
 wr(h,h->db+4*h->slot,1);return done(h,p,32,1,NULL);
}
static volatile uint32_t* ictx(xh_host*h,unsigned i){return h->dma->in_ctx+i*h->ctxwords;}
static volatile uint32_t* octx(xh_host*h,unsigned i){return h->dma->out_ctx+i*h->ctxwords;}
static void slotcopy(xh_host*h){
 volatile uint32_t*d=ictx(h,1),*s=octx(h,0);
 /* Preserve defined input fields, not hardware-owned address or Slot State. */
 d[0]=s[0];d[1]=s[1];d[2]=s[2];d[3]=0;
}
static void ep(xh_host*h,volatile uint32_t*c,unsigned type,unsigned max,unsigned interval,xh_trb*r){
 uint64_t p=dma(h,r);c[0]=(uint32_t)interval<<16;c[1]=(3u<<1)|(type<<3)|(max<<16);
 c[2]=(uint32_t)p|1;c[3]=(uint32_t)(p>>32);
 c[4]=type==4?8:((uint32_t)max|((uint32_t)max<<16)); /* Avg TRB, ESIT payload */
}
static void arm(xh_host*h){
 h->wait_ptr=push(h,h->dma->intr,&h->epi,dma(h,h->dma->report),h->pipe.max_packet,TR(1)|IOC|(1u<<2));
 h->pending=true;wr(h,h->db+4*h->slot,h->ep_id);
}
static xh_result descriptors(xh_host*h){
 xh_result r;volatile uint8_t*b=h->dma->ctrl;
 if((r=ctrl(h,0x80,6,0x0100,0,8))!=XH_OK)return r;
 unsigned m=b[7];if(b[0]!=18||b[1]!=1||(m!=8&&m!=16&&m!=32&&m!=64)||
   (h->speed==2 && m!=8)||(h->speed==3 && m!=64))return XH_PROTOCOL;
 if(h->speed==1 && m!=8){
   zb(h->dma->in_ctx,sizeof h->dma->in_ctx);ictx(h,0)[1]=2;
   /* Evaluate-context Max Packet Size field for the default control endpoint. */
   ictx(h,2)[1]=m<<16;
   if((r=cmd(h,13,dma(h,h->dma->in_ctx),h->slot,NULL))!=XH_OK)return r;
 }
 if((r=ctrl(h,0x80,6,0x0100,0,18))!=XH_OK)return r;
 if(b[0]!=18||b[1]!=1||b[7]!=m||b[17]==0)return XH_PROTOCOL;
 return XH_OK;
}
static xh_result setup_device(xh_host*h,unsigned want){
 xh_result r;unsigned slot=0;
 h->stage=5;if((r=cmd(h,9,0,0,&slot))!=XH_OK)return r;
 if(slot!=1)return XH_PROTOCOL;
 h->slot=slot;h->dma->dcbaa[slot]=dma(h,h->dma->out_ctx);
 ictx(h,0)[1]=3;ictx(h,1)[0]=(1u<<27)|(h->speed<<20);ictx(h,1)[1]=h->port<<16;
 ep(h,ictx(h,2),4,h->speed==3?64:8,0,h->dma->ep0);
 h->stage=6;if((r=cmd(h,11,dma(h,h->dma->in_ctx),slot,NULL))!=XH_OK)return r;
 h->stage=7;if((r=descriptors(h))!=XH_OK)return r;
 h->stage=8;if((r=ctrl(h,0x80,6,0x0200,0,9))!=XH_OK)return r;
 volatile uint8_t*b=h->dma->ctrl;uint16_t size=(uint16_t)(b[2]|((unsigned)b[3]<<8));
 if(b[0]!=9||b[1]!=2||size<9||size>sizeof h->dma->ctrl)return XH_PROTOCOL;
 if((r=ctrl(h,0x80,6,0x0200,0,size))!=XH_OK)return r;
 uint8_t cfg[sizeof h->dma->ctrl];for(unsigned i=0;i<size;++i)cfg[i]=b[i];
 if(!hid_find_pipe(cfg,size,want,&h->pipe))return XH_UNSUPPORTED;
 unsigned interval=h->pipe.interval;
 if(h->speed==3){if(interval>16)return XH_UNSUPPORTED;interval--;}
 else {unsigned n=3;while(interval>1){++n;interval>>=1;}interval=n;}
 if(h->speed==2 && h->pipe.max_packet>8)return XH_PROTOCOL;
 h->ep_id=(h->pipe.address&15)*2+1;
 zb(h->dma->in_ctx,sizeof h->dma->in_ctx);ictx(h,0)[1]=1u|(1u<<h->ep_id);
 slotcopy(h);ictx(h,1)[0]=(ictx(h,1)[0]&~(31u<<27))|(h->ep_id<<27);
 ep(h,ictx(h,1+h->ep_id),7,h->pipe.max_packet,interval,h->dma->intr);
 h->stage=9;if((r=cmd(h,12,dma(h,h->dma->in_ctx),slot,NULL))!=XH_OK)return r;
 h->stage=10;if((r=ctrl(h,0,9,h->pipe.config,0,0))!=XH_OK)return r;
 h->stage=11;if((r=ctrl(h,0x21,0x0b,0,h->pipe.iface,0))!=XH_OK)return r;
 h->stage=12;h->ready=true;arm(h);return XH_OK;
}
xh_result xh_start(xh_host*h,const xh_bus*b,xh_dma*d,uint64_t pa,unsigned port,unsigned want){
 if(!h||!b||!d||!b->read32||!b->write32||!b->barrier||!b->ms||b->span<64||want>2||
   ((uintptr_t)d&4095)||(pa&4095)||!pa||pa>UINT64_MAX-sizeof(*d))return XH_BAD_ARG;
 zb(h,sizeof *h);h->bus=*b;h->dma=d;h->pa=pa;h->stage=1;
 uint32_t v=rd(h,0),cap=rd(h,0x10),s1=rd(h,4),s2=rd(h,8);
 h->op=v&255;uint32_t db=rd(h,0x14)&~3u,rt=rd(h,0x18)&~31u;
 unsigned ports=s1>>24;
 if((v>>16)<0x0096||(v>>16)>0x0120||h->op<0x20||!ports||!(s1&255)||
    (s2&0xfbe00000u)||(!(cap&1)&&pa+sizeof(*d)-1>UINT32_MAX)||port>ports||
    !within(h,h->op,0x400+16u*ports)||db<h->op||rt<h->op||
    !within(h,db,8)||!within(h,rt,0x40))return XH_UNSUPPORTED;
 /* Bound capability-list walks and never seize a BIOS-owned device. */
 uint32_t ext=(cap>>16)*4u;
 for(unsigned i=0;ext;){
  if(++i>128||!within(h,ext,4))return XH_PROTOCOL;
  uint32_t x=rd(h,ext);if((x&255)==1 && (x&(1u<<16)))return XH_UNSUPPORTED;
  uint32_t n=((x>>8)&255)*4u;if(!n)break;ext+=n;
 }
 h->db=db;h->ir=rt+32;h->ctxwords=(cap&4)?16:8;
 h->stage=2;wr(h,h->op,rd(h,h->op)&~1u);
 xh_result r=waitbit(h,h->op+4,1,1);if(r!=XH_OK)return r;
 wr(h,h->op,2u);if((r=waitbit(h,h->op,2,0))!=XH_OK)return r;
 if((r=waitbit(h,h->op+4,1u<<11,0))!=XH_OK)return r;
 if(!(rd(h,h->op+8)&1))return XH_UNSUPPORTED;
 zb(d,sizeof *d);h->er=0;h->ec=h->c.cycle=h->zero.cycle=h->epi.cycle=1;
 d->erst[0]=dma(h,d->events);d->erst[1]=XH_RING;fence(h);
 w64(h,h->op+0x30,dma(h,d->dcbaa));w64(h,h->op+0x18,dma(h,d->cmds)|1u);
 wr(h,h->ir+8,1);w64(h,h->ir+0x10,dma(h,d->erst));w64(h,h->ir+0x18,dma(h,d->events));
 wr(h,h->op+0x38,1);h->stage=3;h->started=true;wr(h,h->op,1);
 if((r=waitbit(h,h->op+4,1,0))!=XH_OK)return r;
 for(unsigned i=1;i<=ports;++i)if((!port||port==i)&&(rd(h,h->op+0x400+(i-1)*16)&1)){h->port=i;break;}
 if(!h->port)return XH_DISCONNECTED;
 uint32_t ps=h->op+0x400+(h->port-1)*16;uint32_t pv=rd(h,ps);
 h->speed=(pv>>10)&15;if(h->speed<1||h->speed>3)return XH_UNSUPPORTED;
 h->stage=4;
 /* Do NOT echo W1C PED/change bits. Preserve PP, indicator and wake policy. */
 wr(h,ps,(pv&0x0e00c200u)|(1u<<4));
 if((r=waitbit(h,ps,(1u<<4)|3,3))!=XH_OK)return r;
 return setup_device(h,want);
}
xh_result xh_poll(xh_host*h,hid_state*s){
 if(!h||!s||!h->ready)return XH_BAD_ARG;
 if(!(rd(h,h->op+0x400+(h->port-1)*16)&1)){
  if(hid_disconnect(s,h->pipe.proto)==HID_FULL)return XH_BACKPRESSURE;
  h->detached=true;h->ready=false;return XH_DISCONNECTED;
 }
 if(!h->held){
  evt e;if(!pop(h,&e))return XH_IDLE;
  if(etype(&e)==34)return XH_IDLE;
  if(etype(&e)!=32 || !h->pending || (e.c&(1u<<2)) || e.p!=h->wait_ptr ||
      ((e.c>>16)&31)!=h->ep_id || (e.c>>24)!=h->slot){h->ready=false;return XH_PROTOCOL;}
  h->pending=false;h->last_cc=(uint8_t)(e.s>>24);uint32_t resid=e.s&0xffffff;
  if((h->last_cc!=1&&h->last_cc!=13)||resid>h->pipe.max_packet){h->ready=false;return XH_HARDWARE;}
  h->actual=h->pipe.max_packet-resid;for(unsigned i=0;i<h->actual;++i)h->saved[i]=h->dma->report[i];h->held=true;
 }
 enum hid_status r=hid_interrupt_in(s,h->pipe.proto,h->saved,h->actual);
 if(r==HID_FULL)return XH_BACKPRESSURE;
 h->held=false;arm(h);return r==HID_OK?XH_OK:XH_BAD_PACKET;
}
xh_result xh_stop(xh_host*h){
 if(!h||!h->bus.read32)return XH_BAD_ARG;
 if(!h->started)return XH_OK;
 h->ready=false;wr(h,h->op,rd(h,h->op)&~1u);xh_result r=waitbit(h,h->op+4,1,1);
 if(r==XH_OK){h->started=false;h->pending=h->held=false;}
 return r;
}
