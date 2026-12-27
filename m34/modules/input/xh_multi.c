#include "xh_multi.h"
#include <stddef.h>
#define TR(t) ((uint32_t)(t)<<10)
#define IOC (UINT32_C(1)<<5)
#define TIMEOUT 1000u
_Static_assert(sizeof(xm_trb)==16 && XM_RING==32,"xHCI ring ABI");
_Static_assert(offsetof(xm_dma,cmds)%512==0 && offsetof(xm_dma,events)%512==0,"ring alignment");
static void zb(volatile void*p,size_t n){volatile uint8_t*b=p;while(n--)*b++=0;}
static void tr(xm_host*h,const char*s,uint32_t n){if(h->bus.trace)h->bus.trace(h->bus.ctx,s,n);}
static uint32_t rd(xm_host*h,uint32_t off){return h->bus.read32(h->bus.ctx,off);}
static void wr(xm_host*h,uint32_t off,uint32_t v){h->bus.write32(h->bus.ctx,off,v);}
static void fence(xm_host*h){h->bus.barrier(h->bus.ctx);}
static void w64(xm_host*h,uint32_t off,uint64_t p){wr(h,off,(uint32_t)p);wr(h,off+4,(uint32_t)(p>>32));}
static uint64_t dma(xm_host*h,const volatile void*p){return h->pa+(uintptr_t)p-(uintptr_t)h->dma;}
static bool within(xm_host*h,uint32_t base,uint64_t size){return size<=h->bus.span && base<=h->bus.span-size;}
static xm_result waitbit(xm_host*h,uint32_t reg,uint32_t mask,uint32_t val){
 uint64_t start=h->bus.ms(h->bus.ctx);
 for(unsigned i=0;i<3000000u;++i){
  if((rd(h,reg)&mask)==val)return XM_OK;
  if((i&31)==0 && h->bus.ms(h->bus.ctx)-start>=TIMEOUT)break;
 }
 return XM_TIMEOUT;
}
static void put(xm_host*h,xm_trb*d,uint64_t p,uint32_t st,uint32_t f,unsigned cycle){
 d->d[0]=(uint32_t)p;d->d[1]=(uint32_t)(p>>32);d->d[2]=st;fence(h);d->d[3]=f|(uint32_t)cycle;fence(h);
}
static uint64_t push(xm_host*h,xm_trb*r,xm_ring*s,uint64_t p,uint32_t st,uint32_t f){
 xm_trb*d=&r[s->pos];put(h,d,p,st,f,s->cycle);
 if(++s->pos==XM_RING-1){put(h,&r[s->pos],dma(h,r),0,TR(6)|2,s->cycle);s->pos=0;s->cycle^=1;}
 return dma(h,d);
}
typedef struct { uint64_t p;uint32_t s,c; } evt;
static bool pop(xm_host*h,evt*e){
 xm_trb*t=&h->dma->events[h->er];uint32_t c=t->d[3];if((c&1)!=h->ec)return false;fence(h);
 e->c=c;e->p=t->d[0]|((uint64_t)t->d[1]<<32);e->s=t->d[2];
 if(++h->er==XM_RING){h->er=0;h->ec^=1;}
 fence(h);w64(h,h->ir+0x18,dma(h,&h->dma->events[h->er])|8);
 return true;
}
static unsigned etype(const evt*e){return (e->c>>10)&63;}
static xm_result done(xm_host*h,uint64_t ptr,unsigned type,unsigned epid,unsigned*slot){
 uint64_t start=h->bus.ms(h->bus.ctx);
 for(unsigned i=0;i<10000000u;++i){
  evt e;if(pop(h,&e)){
   if(etype(&e)==34)continue; /* root port status change */
   if(etype(&e)!=type||e.p!=ptr){tr(h,"unexpected-event",etype(&e));return XM_PROTOCOL;}
   h->last_cc=(uint8_t)(e.s>>24);
   if(h->last_cc!=1){tr(h,"completion-code",h->last_cc);return XM_HARDWARE;}
   if(type==32 && ((e.c>>16)&31)!=epid)return XM_PROTOCOL;
   if(slot)*slot=e.c>>24;
   return XM_OK;
  }
  if((i&127)==0 && h->bus.ms(h->bus.ctx)-start>=TIMEOUT)break;
 }
 return XM_TIMEOUT;
}
static xm_result cmd(xm_host*h,unsigned type,uint64_t p,unsigned slot,unsigned*out){
 uint64_t ptr=push(h,h->dma->cmds,&h->c,p,0,TR(type)|((uint32_t)slot<<24));
 wr(h,h->db,0);return done(h,ptr,33,0,out);
}
static xm_result ctrl(xm_host*h,xm_device*d,uint8_t rt,uint8_t req,uint16_t value,uint16_t ix,uint16_t len){
 if(len>sizeof d->mem->ctrl)return XM_BAD_ARG;
 const bool in=(rt&0x80)!=0;
 uint64_t setup=rt|((uint64_t)req<<8)|((uint64_t)value<<16)|((uint64_t)ix<<32)|((uint64_t)len<<48);
 push(h,d->mem->ep0,&d->zero,setup,8,TR(2)|(1u<<6)|(len?((in?3u:2u)<<16):0));
 if(len)push(h,d->mem->ep0,&d->zero,dma(h,d->mem->ctrl),len,TR(3)|(in?(1u<<16):0));
 uint64_t p=push(h,d->mem->ep0,&d->zero,0,0,TR(4)|IOC|((!len||!in)?(1u<<16):0));
 wr(h,h->db+4*d->slot,1);return done(h,p,32,1,NULL);
}
static volatile uint32_t* ictx(xm_host*h,xm_device*d,unsigned i){(void)d;return h->dma->in_ctx+i*h->ctxwords;}
static volatile uint32_t* octx(xm_host*h,xm_device*d,unsigned i){return d->mem->out_ctx+i*h->ctxwords;}
static void slotcopy(xm_host*h,xm_device*d){
 volatile uint32_t*a=ictx(h,d,1),*s=octx(h,d,0);
 /* Preserve defined input fields, not hardware-owned address or Slot State. */
 a[0]=s[0];a[1]=s[1];a[2]=s[2];a[3]=0;
}
static void ep(xm_host*h,volatile uint32_t*c,unsigned type,unsigned max,unsigned interval,xm_trb*r){
 uint64_t p=dma(h,r);c[0]=(uint32_t)interval<<16;c[1]=(3u<<1)|(type<<3)|(max<<16);
 c[2]=(uint32_t)p|1;c[3]=(uint32_t)(p>>32);
 c[4]=type==4?8:((uint32_t)max|((uint32_t)max<<16)); /* Avg TRB, ESIT payload */
}
static void arm(xm_host*h,xm_device*d){
 d->wait_ptr=push(h,d->mem->intr,&d->epi,dma(h,d->mem->report),d->pipe.max_packet,TR(1)|IOC|(1u<<2));
 d->pending=true;wr(h,h->db+4*d->slot,d->ep_id);
}
static xm_result descriptors(xm_host*h,xm_device*d){
 xm_result r;volatile uint8_t*b=d->mem->ctrl;
 if((r=ctrl(h,d,0x80,6,0x0100,0,8))!=XM_OK)return r;
 unsigned m=b[7];if(b[0]!=18||b[1]!=1||(m!=8&&m!=16&&m!=32&&m!=64)||
   (d->speed==2 && m!=8)||(d->speed==3 && m!=64))return XM_PROTOCOL;
 if(d->speed==1 && m!=8){
   zb(h->dma->in_ctx,sizeof h->dma->in_ctx);ictx(h,d,0)[1]=2;
   /* Evaluate-context Max Packet Size field for the default control endpoint. */
   ictx(h,d,2)[1]=m<<16;
   if((r=cmd(h,13,dma(h,h->dma->in_ctx),d->slot,NULL))!=XM_OK)return r;
 }
 if((r=ctrl(h,d,0x80,6,0x0100,0,18))!=XM_OK)return r;
 if(b[0]!=18||b[1]!=1||b[7]!=m||b[17]==0)return XM_PROTOCOL;
 return XM_OK;
}
static xm_result address_device(xm_host*h,xm_device*d){
 xm_result r;unsigned slot=0;
 h->stage=5;if((r=cmd(h,9,0,0,&slot))!=XM_OK)return r;
 if(!slot||slot>h->ndev||h->dma->dcbaa[slot])return XM_PROTOCOL;
 d->slot=slot;h->dma->dcbaa[slot]=dma(h,d->mem->out_ctx);zb(h->dma->in_ctx,sizeof h->dma->in_ctx);
 ictx(h,d,0)[1]=3;ictx(h,d,1)[0]=(1u<<27)|(d->speed<<20);ictx(h,d,1)[1]=d->port<<16;
 ep(h,ictx(h,d,2),4,d->speed==3?64:8,0,d->mem->ep0);
 h->stage=6;if((r=cmd(h,11,dma(h,h->dma->in_ctx),slot,NULL))!=XM_OK)return r;
 h->stage=7;if((r=descriptors(h,d))!=XM_OK)return r;
 volatile uint8_t*desc=d->mem->ctrl;
 unsigned vid=desc[8]|((unsigned)desc[9]<<8),pid=desc[10]|((unsigned)desc[11]<<8);
 tr(h,"USB-VID-PID",vid|(pid<<16));
 if(h->fusion){
   if(vid!=0x0e0f)return XM_PROTOCOL;
   unsigned bit=0;
   if(pid==2&&d->speed==1)bit=1;else if(pid==2&&d->speed==3)bit=2;
   else if(pid==3&&d->speed==1){bit=4;d->wanted=2;}
   else if(pid==6&&d->speed==1){bit=8;d->wanted=1;}
   else return XM_PROTOCOL;
   if(h->fusion_seen&bit)return XM_PROTOCOL;
   h->fusion_seen|=bit;d->vid=(uint16_t)vid;d->pid=(uint16_t)pid;
 }else if(vid!=d->vid||pid!=d->pid)return XM_PROTOCOL;
 return XM_OK;
}
static xm_result configure_device(xm_host*h,xm_device*d){
 unsigned slot=d->slot;xm_result r;unsigned want=d->wanted;
 if(!want){tr(h,"skip-virtual-hub",d->port);return cmd(h,10,0,slot,NULL);}
 h->stage=8;if((r=ctrl(h,d,0x80,6,0x0200,0,9))!=XM_OK)return r;
 volatile uint8_t*b=d->mem->ctrl;uint16_t size=(uint16_t)(b[2]|((unsigned)b[3]<<8));
 if(b[0]!=9||b[1]!=2||size<9||size>sizeof d->mem->ctrl)return XM_PROTOCOL;
 if((r=ctrl(h,d,0x80,6,0x0200,0,size))!=XM_OK)return r;
 uint8_t cfg[sizeof d->mem->ctrl];for(unsigned i=0;i<size;++i)cfg[i]=b[i];
 if(!hid_find_pipe(cfg,size,want,&d->pipe)){
  /* Fusion's builtin absolute mouse may expose only report protocol. Do not guess its ABI.
     Disable its slot; keep the verified boot keyboard. */
  if(h->fusion&&want==2){tr(h,"skip-nonboot-mouse",d->port);return cmd(h,10,0,slot,NULL);}
  return XM_UNSUPPORTED;
 }
 unsigned interval=d->pipe.interval;
 if(d->speed==3){if(interval>16)return XM_UNSUPPORTED;interval--;}
 else {unsigned n=3;while(interval>1){++n;interval>>=1;}interval=n;}
 if(d->speed==2 && d->pipe.max_packet>8)return XM_PROTOCOL;
 d->ep_id=(d->pipe.address&15)*2+1;
 zb(h->dma->in_ctx,sizeof h->dma->in_ctx);ictx(h,d,0)[1]=1u|(1u<<d->ep_id);
 slotcopy(h,d);ictx(h,d,1)[0]=(ictx(h,d,1)[0]&~(31u<<27))|(d->ep_id<<27);
 ep(h,ictx(h,d,1+d->ep_id),7,d->pipe.max_packet,interval,d->mem->intr);
 h->stage=9;if((r=cmd(h,12,dma(h,h->dma->in_ctx),slot,NULL))!=XM_OK)return r;
 h->stage=10;if((r=ctrl(h,d,0,9,d->pipe.config,0,0))!=XM_OK)return r;
 h->stage=11;if((r=ctrl(h,d,0x21,0x0b,0,d->pipe.iface,0))!=XM_OK)return r;
 h->stage=12;d->active=true;return XM_OK;
}
static uint64_t ports_mask(xm_host *h,unsigned n){
 uint64_t mask=0;for(unsigned i=0;i<n;++i)if(rd(h,h->op+0x400+16*i)&1)mask|=UINT64_C(1)<<i;return mask;
}
/* USB2 may report undefined speed until reset has negotiated a link. Never
   interpret the pre-reset Speed field; caller has already checked protocol
   capability, exact connected set and isolated ownership. */
static xm_result reset_usb2_port(xm_host*h,xm_device*d){
 uint32_t ps=h->op+0x400+(d->port-1)*16,pv=rd(h,ps);
 if(!(pv&1))return XM_DISCONNECTED;
 tr(h,"selected-port",d->port);tr(h,"PORTSC before reset",pv);h->stage=4;
 /* Do NOT echo W1C PED/change bits. Preserve PP, indicator and wake policy. */
 wr(h,ps,(pv&0x0e00c200u)|(1u<<4));
 xm_result r=waitbit(h,ps,(1u<<4)|3,3);if(r!=XM_OK)return r;
 pv=rd(h,ps);tr(h,"PORTSC after reset",pv);
 if(!(pv&1))return XM_DISCONNECTED;
 if((pv&((1u<<4)|3))!=3)return XM_HARDWARE;
 d->speed=(pv>>10)&15;
 if(d->speed<1||d->speed>3)return XM_UNSUPPORTED;
 return XM_OK;
}
static xm_result start(xm_host*h,const xm_bus*b,xm_dma*d,uint64_t pa,uint64_t connected,const xm_target*t,unsigned count,bool fusion){
 if(!h||!b||!d||!t||!count||count>XM_DEVICES||(!fusion&&count>2)||!connected||!b->read32||!b->write32||!b->barrier||!b->ms||b->span<64||
   ((uintptr_t)d&4095)||(pa&4095)||!pa||pa>UINT64_MAX-sizeof(*d))return XM_BAD_ARG;
 zb(h,sizeof *h);h->bus=*b;h->dma=d;h->pa=pa;h->stage=1;h->ndev=count;h->connected=connected;h->fusion=fusion;
 uint32_t v=rd(h,0),cap=rd(h,0x10),s1=rd(h,4),s2=rd(h,8);
 h->op=v&255;uint32_t db=rd(h,0x14)&~3u,rt=rd(h,0x18)&~31u;
 unsigned ports=s1>>24;
 if((v>>16)<0x0096||(v>>16)>0x0120||h->op<0x20||!ports||ports>64||(s1&255)<count||
    (s2&0xfbe00000u)||(!(cap&1)&&pa+sizeof(*d)-1>UINT32_MAX)||
    !within(h,h->op,0x400+16u*ports)||db<h->op||rt<h->op||
    !within(h,db,4*(count+1))||!within(h,rt,0x40))return XM_UNSUPPORTED;
 unsigned protos=0;uint64_t selected=0;
 for(unsigned i=0;i<count;++i){
  if(!t[i].port||t[i].port>ports||(!fusion&&(!t[i].proto||t[i].proto>2||!t[i].vid||!t[i].pid)))return XM_BAD_ARG;
  uint64_t bit=UINT64_C(1)<<(t[i].port-1);
  unsigned proto=1u<<t[i].proto;
  if((selected&bit)||(!fusion&&(protos&proto))||!(connected&bit))return XM_BAD_ARG;
  selected|=bit;protos|=proto;xm_device*x=&h->dev[i];
  x->mem=&d->slots[i];x->port=t[i].port;x->vid=t[i].vid;x->pid=t[i].pid;x->wanted=t[i].proto;x->zero.cycle=x->epi.cycle=1;
 }
 if(ports_mask(h,ports)!=connected)return XM_DISCONNECTED;
 /* Refuse legacy ownership rather than seizing a BIOS-owned device. */
 uint32_t ext=(cap>>16)*4u;uint64_t usb2=0,other=0;
 for(unsigned i=0;ext;){
  if(++i>128||!within(h,ext,4))return XM_PROTOCOL;
  uint32_t x=rd(h,ext);if((x&255)==1 && (x&(1u<<16)))return XM_UNSUPPORTED;
  if((x&255)==2){
    if(!within(h,ext,16))return XM_PROTOCOL;
    uint32_t portinfo=rd(h,ext+8);unsigned first=portinfo&255,nports=(portinfo>>8)&255;
    if(!first||!nports||first>ports||nports>ports-first+1)return XM_PROTOCOL;
    uint64_t bits=0;for(unsigned j=0;j<nports;++j)bits|=UINT64_C(1)<<(first-1+j);
    if((usb2|other)&bits)return XM_PROTOCOL;
    if((x>>24)==2)usb2|=bits;else other|=bits;
  }
  uint32_t n=((x>>8)&255)*4u;if(!n)break;ext+=n;
 }
 /* A USB3-only/unknown protocol port must not receive the USB2 reset command.
    Supported Protocol capabilities are immutable across controller reset. */
 if((selected&usb2)!=selected)return XM_UNSUPPORTED;
 tr(h,"USB2 protocol mask low",(uint32_t)usb2);
 h->db=db;h->ir=rt+32;h->ctxwords=(cap&4)?16:8;
 h->stage=2;wr(h,h->op,rd(h,h->op)&~1u);
 xm_result r=waitbit(h,h->op+4,1,1);if(r!=XM_OK)return r;
 wr(h,h->op,2u);if((r=waitbit(h,h->op,2,0))!=XM_OK)return r;
 if((r=waitbit(h,h->op+4,1u<<11,0))!=XM_OK)return r;
 if(!(rd(h,h->op+8)&1))return XM_UNSUPPORTED;
 zb(d,sizeof *d);h->er=0;h->ec=h->c.cycle=1;
 d->erst[0]=dma(h,d->events);d->erst[1]=XM_RING;fence(h);
 w64(h,h->op+0x30,dma(h,d->dcbaa));w64(h,h->op+0x18,dma(h,d->cmds)|1u);
 wr(h,h->ir+8,1);w64(h,h->ir+0x10,dma(h,d->erst));w64(h,h->ir+0x18,dma(h,d->events));
 wr(h,h->op+0x38,count);h->stage=3;h->started=true;wr(h,h->op,1);
 if((r=waitbit(h,h->op+4,1,0))!=XM_OK)return r;
 if(ports_mask(h,ports)!=connected)return XM_DISCONNECTED;
 for(unsigned i=0;i<count;++i){
  xm_device*x=&h->dev[i];
  if((r=reset_usb2_port(h,x))!=XM_OK)return r;
  if((r=address_device(h,x))!=XM_OK)return r;
 }
 if(ports_mask(h,ports)!=connected)return XM_DISCONNECTED;
 if(fusion&&h->fusion_seen!=15)return XM_PROTOCOL;
 for(unsigned i=0;i<count;++i)if((r=configure_device(h,&h->dev[i]))!=XM_OK)return r;
 fence(h);for(unsigned i=0;i<count;++i)if(h->dev[i].active)arm(h,&h->dev[i]);
 h->ready=true;return XM_OK;
}
xm_result xm_start(xm_host*h,const xm_bus*b,xm_dma*d,uint64_t pa,uint64_t mask,const xm_target*t,unsigned count){
 return start(h,b,d,pa,mask,t,count,false);
}
xm_result xm_start_fusion(xm_host*h,const xm_bus*b,xm_dma*d,uint64_t pa){
 static const xm_target ports[4]={{5,0,0,0},{6,0,0,0},{7,0,0,0},{8,0,0,0}};
 return start(h,b,d,pa,UINT64_C(0xf0),ports,4,true);
}
xm_result xm_poll(xm_host*h,hid_state*s){
 if(!h||!s||!h->ready)return XM_BAD_ARG;
 for(unsigned i=0;i<h->ndev;++i)if(!(rd(h,h->op+0x400+(h->dev[i].port-1)*16)&1)){
  if(hid_disconnect(s,HID_KBD_BOOT)==HID_FULL||hid_disconnect(s,HID_MOUSE_BOOT)==HID_FULL)return XM_BACKPRESSURE;
  h->ready=false;return XM_DISCONNECTED;
 }
 if(!h->held){
  evt e;if(!pop(h,&e))return XM_IDLE;
  if(etype(&e)==34)return XM_IDLE;
  if(etype(&e)!=32 || (e.c&(1u<<2))){h->ready=false;return XM_PROTOCOL;}
  unsigned i;for(i=0;i<h->ndev;++i)if(h->dev[i].active&&h->dev[i].slot==(e.c>>24))break;
  if(i==h->ndev){h->ready=false;return XM_PROTOCOL;}
  xm_device*d=&h->dev[i];
  if(!d->pending||e.p!=d->wait_ptr||((e.c>>16)&31)!=d->ep_id){h->ready=false;return XM_PROTOCOL;}
  d->pending=false;h->last_cc=(uint8_t)(e.s>>24);uint32_t resid=e.s&0xffffff;
  if((h->last_cc!=1&&h->last_cc!=13)||resid>d->pipe.max_packet){h->ready=false;return XM_HARDWARE;}
  h->actual=d->pipe.max_packet-resid;for(unsigned j=0;j<h->actual;++j)h->saved[j]=d->mem->report[j];h->held=i+1;
 }
 xm_device*d=&h->dev[h->held-1];enum hid_status r=hid_interrupt_in(s,d->pipe.proto,h->saved,h->actual);
 if(r==HID_FULL)return XM_BACKPRESSURE;
 h->held=0;arm(h,d);return r==HID_OK?XM_OK:XM_BAD_PACKET;
}
xm_result xm_stop(xm_host*h){
 if(!h||!h->bus.read32)return XM_BAD_ARG;
 if(!h->started)return XM_OK;
 h->ready=false;wr(h,h->op,rd(h,h->op)&~1u);xm_result r=waitbit(h,h->op+4,1,1);
 if(r==XM_OK){h->started=false;h->held=0;for(unsigned i=0;i<h->ndev;++i)h->dev[i].pending=false;}
 return r;
}
