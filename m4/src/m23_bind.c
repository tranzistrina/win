/* Original bounded virtual-controller binding: QEMU or observed VMware Fusion 077a only.
 * No firmware services after ExitBootServices. No DMA to unknown controllers. */
#include "m23_bind.h"
#include "m23_input.h"
#include "xh_multi.h"
#include "guest.h"
#include "shell.h"
static uint64_t mmio,span,uart,cfg_page,tick_hz;
static const uint8_t*mcfg;static bool acpi_vm;
static xm_dma mem;static xm_host host;static hid_state input_state;
static bool armed,fusion,dead;static unsigned prep_stage,open_stage,open_result=0xffff,halt_result=0xffff;
extern void m3_usb_progress(const char*,uint32_t);
unsigned m23_prepare_stage(void){return prep_stage;}
typedef struct {guid id;const uint8_t *table;} cfg;
static const guid acpi={0x8868e871,0xe4f1,0x11d3,{0xbc,0x22,0,0x80,0xc7,0x3c,0x88,0x81}};
static const guid pci_id={0x4cf5b200,0x68b8,0x4ca5,{0x9e,0xec,0xb2,0x3e,0x3f,0x50,0x02,0x9a}};
static uint16_t le16(const volatile uint8_t*p){return (uint16_t)(p[0]|((unsigned)p[1]<<8));}
static uint32_t le32(const volatile uint8_t*p){return le16(p)|((uint32_t)le16(p+2)<<16);}
static uint64_t le64(const volatile uint8_t*p){return le32(p)|((uint64_t)le32(p+4)<<32);}
static int eq(const void*a,const void*b,size_t n){const uint8_t*x=a,*y=b;while(n--)if(*x++!=*y++)return 0;return 1;}
static int sumok(const uint8_t*p,size_t n){uint8_t s=0;while(n--)s=(uint8_t)(s+*p++);return !s;}
static bool ident(uint64_t a){
 uint64_t el,par,control;__asm__ volatile("mrs %0,CurrentEL":"=r"(el));
 if(el==4){__asm__ volatile("mrs %0,sctlr_el1":"=r"(control));if(!(control&1))return true;
   __asm__ volatile("at s1e1r,%0; isb"::"r"(a):"memory");}
 else if(el==8){__asm__ volatile("mrs %0,sctlr_el2":"=r"(control));if(!(control&1))return true;
   __asm__ volatile("at s1e2r,%0; isb"::"r"(a):"memory");}else return false;
 __asm__ volatile("mrs %0,par_el1":"=r"(par));
 return !(par&1) && (par&UINT64_C(0x0000fffffffff000))==(a&~UINT64_C(4095));
}
static int range(uint64_t a,size_t n){
 if(a<4096||!n||a>UINT64_MAX-n)return 0;
 uint64_t end=a+n-1;for(uint64_t p=a&~UINT64_C(4095);p<=end;p+=4096){if(!ident(p))return 0;if(end-p<4096)break;}return 1;
}
static const uint8_t*sdt(uint64_t a){
 if(!range(a,36))return NULL;const uint8_t*p=(const uint8_t*)(uintptr_t)a;size_t n=le32(p+4);
 if(n<36||n>(1u<<20)||!range(a,n)||!sumok(p,n))return NULL;return p;
}
static bool platform(system_table*st){
 const cfg*t=st->table;if(!t||st->tables>2048)return false;
 for(usize i=0;i<st->tables;++i)if(eq(&t[i].id,&acpi,16)){
  const uint8_t*p=t[i].table;if(!range((uintptr_t)p,36)||!eq(p,"RSD PTR ",8)||p[15]<2||le32(p+20)!=36||
     !sumok(p,20)||!sumok(p,36))continue;
  const uint8_t*x=sdt(le64(p+24));if(!x||!eq(x,"XSDT",4))continue;
  acpi_vm=eq(x+10,"VMW",3);
  for(unsigned j=36,n=le32(x+4);j+8<=n;j+=8){
   const uint8_t*q=sdt(le64(x+j));if(!q)continue;unsigned size=le32(q+4);
   if(eq(q,"SPCR",4)&&size>=64&&q[36]==3&&q[40]==0&&q[42]==0){uint64_t a=le64(q+44);if(!(a&3)&&range(a,32))uart=a;}
   if(eq(q,"MCFG",4)&&size>=60&&(size-44)%16==0)mcfg=q;
  }
 }
 return mcfg!=NULL;
}
typedef struct pio pio;
struct pio { void *sk0[6];status(*read)(pio*,u32,u32,usize,void*);void*sk1[7];
 status(*location)(pio*,usize*,usize*,usize*,usize*);void*attr;status(*bar)(pio*,u8,u64*,void**);};
_Static_assert(OFF(pio,location)==112&&OFF(pio,bar)==128,"PCI I/O layout");
typedef status(*loc_fn)(u32,const guid*,void*,usize*,handle**);
static uint64_t ecam_for(usize seg,usize bus,usize dev,usize fn){
 if(!mcfg||bus>255||dev>31||fn>7||seg>UINT16_MAX)return 0;
 uint64_t found=0;
 for(unsigned k=44,n=le32(mcfg+4);k+16<=n;k+=16){
  const uint8_t*q=mcfg+k;uint64_t a=le64(q);
  if(le16(q+8)!=seg||bus<q[10]||bus>q[11]||!a||(a&0xfffff)||a>UINT64_MAX-0x10000000)continue;
  if(found)return 0;found=a+(bus<<20)+(dev<<15)+(fn<<12);
 }return found;
}

static bool text_has(const u16*s,const char*t){
 if(!s||!t)return false;for(unsigned i=0;i<128&&s[i];++i){unsigned j=0;while(t[j]&&i+j<128&&s[i+j]==(u8)t[j])++j;if(!t[j])return true;}return false;
}
static bool find_xh(boot*b,bool vmvendor){
 prep_stage=3;
 m3_usb_progress("VMWARE FIRMWARE / ACPI OEM",(vmvendor?1u:0)|(acpi_vm?2u:0));
 handle*handles=NULL;usize n=0;loc_fn loc=(loc_fn)b->locate_buffer;
 if(!loc||EFI_ERROR(loc(2,&pci_id,NULL,&n,&handles))||!handles||n>1024)return false;
 bool ok=false;unsigned seen=0;
 for(usize i=0;i<n;++i){
  pio*p=NULL;uint32_t id=0,cl=0,sub=0;usize seg,bus,dev,fn;void*res=NULL;
  if(EFI_ERROR(b->handle_protocol(handles[i],&pci_id,(void**)&p))||!p)continue;
  if(EFI_ERROR(p->read(p,2,0,1,&id))||EFI_ERROR(p->read(p,2,8,1,&cl))||(cl>>8)!=0x0c0330)continue;
  ++seen;prep_stage=4;m3_usb_progress("PCI XHCI ID",id);
  if(EFI_ERROR(p->read(p,2,0x2c,1,&sub)))continue;
  m3_usb_progress("PCI XHCI SUBSYSTEM",sub);
  bool vm=(vmvendor||acpi_vm)&&id==UINT32_C(0x077a15ad)&&sub==UINT32_C(0x077a15ad)&&(cl&255)==0;
  bool qemu=id==UINT32_C(0x000d1b36);if(!vm&&!qemu)continue;prep_stage=5;
  if(EFI_ERROR(p->location(p,&seg,&bus,&dev,&fn))||seg||dev>31||fn>7)continue;
  m3_usb_progress("PCI SEG/BDF",(uint32_t)((seg<<16)|(bus<<8)|(dev<<3)|fn));
  if(vm&&(bus!=2||dev!=0||fn!=0))continue;prep_stage=6;
  if(EFI_ERROR(p->bar(p,0,NULL,&res))||!res)continue;
  const uint8_t*q=res;
  prep_stage=7;if(q[0]==0x8a&&le16(q+1)==43&&q[3]==0&&le64(q+30)==0){
   uint64_t len=le64(q+38),min=le64(q+14),page=ecam_for(seg,bus,dev,fn);
   m3_usb_progress("BAR0 LOW",(uint32_t)min);m3_usb_progress("ECAM LOW",(uint32_t)page);prep_stage=8;if(len>=0x1000&&len<=0x100000&&!(min&4095)&&range(min,(size_t)len)&&range(page,4096)){
    prep_stage=9;if(*(volatile uint32_t*)(uintptr_t)page==id){mmio=min;span=len;cfg_page=page;ok=true;fusion=vm;}
   }
  }
  b->free(res);
 }
 b->free(handles);if(ok&&seen==1){prep_stage=10;return true;}return false;
}
static void logn(const char*s,uint32_t n){
 m3_usb_progress(s,n);
 char b[12];static const char d[]="0123456789ABCDEF";
 for(unsigned i=0;i<8;++i)b[i]=d[(n>>(28-i*4))&15];b[8]='\n';b[9]=0;
 m2_log("M3 USB ");m2_log(s);m2_log(" ");m2_log(b);
}
static uint32_t bread(void*c,size_t o){(void)c;return *(volatile uint32_t*)(uintptr_t)(mmio+o);}
static void bwrite(void*c,size_t o,uint32_t v){(void)c;*(volatile uint32_t*)(uintptr_t)(mmio+o)=v;}
static void barrier(void*c){(void)c;__asm__ volatile("dsb sy":::"memory");}
static uint64_t ms(void*c){(void)c;uint64_t t;__asm__ volatile("isb; mrs %0,cntvct_el0":"=r"(t));return t/tick_hz;}
static void trace(void*c,const char*s,uint32_t n){(void)c;logn(s,n);}

int m23_prepare(system_table*st){
 prep_stage=1;if(!st||!st->bs||!platform(st))return 0;
 prep_stage=2;if(!find_xh(st->bs,text_has(st->vendor,"VMware")))return 0;
 prep_stage=11;if(!range((uintptr_t)&mem,sizeof mem))return 0;
 __asm__ volatile("mrs %0,cntfrq_el0":"=r"(tick_hz));tick_hz/=1000;prep_stage=12;return tick_hz!=0;
}
uint64_t m23_bar(void){return mmio;}
uint64_t m23_bar_span(void){return span;}
uint64_t m23_cfg(void){return cfg_page;}
bool m23_open_input(void){
 open_stage=21;if(!mmio||!span||!cfg_page||!tick_hz||armed)return false;
 volatile uint16_t*pc=(volatile uint16_t*)(uintptr_t)(cfg_page+4);
 open_stage=22;*pc=(uint16_t)(*pc|6);barrier(NULL);if((*pc&6)!=6)return false;
 xm_bus bus={NULL,(size_t)span,bread,bwrite,ms,barrier,trace};xm_result r;
 open_stage=23;logn("BEFORE CTRL RESET", fusion?0x077a15ad:0x000d1b36);
 if(fusion){r=xm_start_fusion(&host,&bus,&mem,(uintptr_t)&mem);}
 else{
  static const xm_target qemu[2]={{5,1,0x0627,1},{6,2,0x0627,1}};
  uint32_t op=bread(NULL,0)&255,p=bread(NULL,4)>>24;
  if(op<32||!p||p>64||span<op+0x400+16*p)return false;
  uint64_t mask=0;for(unsigned i=0;i<p;++i)if(bread(NULL,op+0x400+16*i)&1)mask|=UINT64_C(1)<<i;
  if(mask!=0x10&&mask!=0x30)return false;
  r=xm_start(&host,&bus,&mem,(uintptr_t)&mem,mask,qemu,mask==0x30?2:1);
 }
 open_result=r;open_stage=24;if(r!=XM_OK){logn("INIT FAIL",r);logn("STAGE",host.stage);logn("COMPLETION",host.last_cc);halt_result=xm_stop(&host);return false;}
 if(!hid_init(&input_state,M3_W,M3_H)){(void)xm_stop(&host);return false;}
 extern void m3_mouse_viewport(unsigned*,unsigned*,unsigned*,unsigned*,unsigned*);
 unsigned fw,fh,left,top,zoom;m3_mouse_viewport(&fw,&fh,&left,&top,&zoom);
 if(!xm_viewport(&host,fw,fh,left,top,zoom,M3_W,M3_H)){(void)xm_stop(&host);return false;}
 open_stage=25;armed=true;dead=false;
 for(unsigned i=0;i<host.ndev;++i)if(host.dev[i].active)logn("ACTIVE BOOT PROTOCOL",host.dev[i].pipe.proto);
 m2_log("M23 NATIVE XHCI BOOT KEYBOARD READY AFTER OWN TTBR0\n");return true;
}
int m3_poll_input(hid_event*out){
 if(!armed||!out)return -1;
 const hid_event*e=hid_peek(&input_state);
 if(!e&&!dead){xm_result r=xm_poll(&host,&input_state);
   if(r==XM_DISCONNECTED){open_result=r;open_stage=26;m2_log("M3 USB DISCONNECTED\n");dead=true;}
   else if(r!=XM_OK&&r!=XM_IDLE&&r!=XM_BAD_PACKET&&r!=XM_BACKPRESSURE){open_result=r;open_stage=27;logn("POLL FAIL",r);dead=true;}
   e=hid_peek(&input_state);}
 if(!e)return dead?-1:0;*out=*e;hid_pop(&input_state);return 1;
}
bool m23_next_input(hid_event *out){
 uint64_t start=ms(NULL);for(;;){int r=m3_poll_input(out);if(r!=0)return r>0;
 if(ms(NULL)-start>=180000)return false;__asm__ volatile("yield");}
}
bool m23_close_input(void){
 if(!armed)return true;armed=false;halt_result=xm_stop(&host);return halt_result==XM_OK;
}

/* Snapshot reads ONLY the already admitted virtual xHCI aperture (no writes). */
void m23_dump_status(void){
 m3_usb_progress("USB PREP STAGE",prep_stage);m3_usb_progress("USB OPEN STAGE",open_stage);
 m3_usb_progress("USB RESULT",open_result);m3_usb_progress("XHCI STAGE",host.stage);
 m3_usb_progress("XHCI COMPLETION CODE",host.last_cc);m3_usb_progress("XHCI HALT RESULT",halt_result);
 if(!mmio||span<32)return;uint32_t cap=bread(NULL,0),op=cap&255,p=bread(NULL,4)>>24;
 m3_usb_progress("XHCI CAP",cap);if(op<32||p>64||span<op+0x400+16*p)return;
 m3_usb_progress("USBCMD",bread(NULL,op));m3_usb_progress("USBSTS",bread(NULL,op+4));
 for(unsigned i=0;i<p&&i<8;++i){char name[]="PORT0";name[4]=(char)('1'+i);
   m3_usb_progress(name,bread(NULL,op+0x400+16*i));}
}
/* Mouse-only diagnostic; no keyboard data captured or returned. */
#include "m4_mouse_probe.h"
void m4_get_mouse_snapshot(m4_mouse_snapshot*out){
 if(!out)return;*out=(m4_mouse_snapshot){0};
 out->x=input_state.x;out->y=input_state.y;out->buttons=input_state.buttons;
 for(unsigned i=0;i<host.ndev;++i){xm_device*d=&host.dev[i];if(d->wanted!=2)continue;
  out->found=true;out->active=d->active;out->report=d->report_mouse;
  out->port=d->port;out->slot=d->slot;out->ep_id=d->ep_id;out->iface=d->pipe.iface;
  out->ep=d->pipe.address;out->interval=d->pipe.interval;out->max_packet=d->pipe.max_packet;
  out->vid=d->vid;out->pid=d->pid;out->descriptor_length=d->desc_length;out->parser_result=d->desc_parse;
  out->received=d->mouse_reports;out->result=d->mouse_result;out->raw_length=d->mouse_length;
  for(unsigned j=0;j<sizeof out->descriptor;++j)out->descriptor[j]=d->desc_sample[j];
  for(unsigned j=0;j<sizeof out->raw;++j)out->raw[j]=d->mouse_raw[j];
  out->layout=d->layout;out->config_length=d->config_length;out->config_flags=d->config_flags;out->stage=d->mouse_stage;
  for(unsigned j=0;j<sizeof out->config;++j)out->config[j]=d->config_sample[j];
  out->candidates=d->candidate_count;out->selected=d->selected_candidate;
  for(unsigned k=0;k<d->candidate_count&&k<HR_PIPES;++k){
   out->candidate[k]=d->candidates[k].pipe;out->candidate_result[k]=d->candidates[k].parse;
   out->reports[k]=d->candidates[k].reports;out->down[k]=d->candidates[k].down;out->up[k]=d->candidates[k].up;
   out->buttons_by[k]=d->candidates[k].buttons;out->packet_len[k]=d->candidates[k].length;
   out->packet_result[k]=d->candidates[k].result;for(unsigned j=0;j<sizeof out->packet[k];++j)out->packet[k][j]=d->candidates[k].packet[j];
   for(unsigned j=0;j<sizeof out->candidate_desc[k];++j)out->candidate_desc[k][j]=d->candidates[k].raw[j];}
  return;
 }
}
