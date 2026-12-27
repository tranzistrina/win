/* QEMU-only platform binding. No firmware functions used after EBS. */
#include "m23_bind.h"
#include "m23_input.h"
#include "xhci_boot.h"
#include "guest.h"
static uint64_t mmio,span,uart,ecam,cfg_page,tick_hz;
static xh_dma mem;static xh_host host;static hid_state input_state;
static bool armed;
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
  for(unsigned j=36,n=le32(x+4);j+8<=n;j+=8){
   const uint8_t*q=sdt(le64(x+j));if(!q)continue;unsigned size=le32(q+4);
   if(eq(q,"SPCR",4)&&size>=64&&q[36]==3&&q[40]==0&&q[42]==0){uint64_t a=le64(q+44);if(!(a&3)&&range(a,32))uart=a;}
   if(eq(q,"MCFG",4)&&size>=60)for(unsigned k=44;k+16<=size;k+=16)
     if(le16(q+k+8)==0&&q[k+10]==0){uint64_t a=le64(q+k);if(!(a&0xfffff)&&range(a,4096))ecam=a;}
  }
 }
 return uart&&ecam;
}
typedef struct pio pio;
struct pio { void *sk0[6];status(*read)(pio*,u32,u32,usize,void*);void*sk1[7];
 status(*location)(pio*,usize*,usize*,usize*,usize*);void*attr;status(*bar)(pio*,u8,u64*,void**);};
_Static_assert(OFF(pio,location)==112&&OFF(pio,bar)==128,"PCI I/O layout");
typedef status(*loc_fn)(u32,const guid*,void*,usize*,handle**);
static bool find_xh(boot*b){
 handle*handles=NULL;usize n=0;loc_fn loc=(loc_fn)b->locate_buffer;
 if(!loc||EFI_ERROR(loc(2,&pci_id,NULL,&n,&handles))||!handles||n>1024)return false;
 bool ok=false;
 for(usize i=0;i<n&&!ok;++i){
  pio*p=NULL;uint32_t id=0,cl=0;usize seg,bus,dev,fn;void*res=NULL;
  if(EFI_ERROR(b->handle_protocol(handles[i],&pci_id,(void**)&p))||!p)continue;
  if(EFI_ERROR(p->read(p,2,0,1,&id))||EFI_ERROR(p->read(p,2,8,1,&cl))||id!=UINT32_C(0x000d1b36)||(cl>>8)!=0x0c0330)continue;
  if(EFI_ERROR(p->location(p,&seg,&bus,&dev,&fn))||seg||bus||dev>31||fn>7)continue;
  if(EFI_ERROR(p->bar(p,0,NULL,&res))||!res)continue;
  const uint8_t*q=res;
  if(q[0]==0x8a&&le16(q+1)==43&&q[3]==0&&le64(q+30)==0){
   uint64_t len=le64(q+38),min=le64(q+14),page=ecam+(dev<<15)+(fn<<12);
   if(len>=0x1000&&len<=0x100000&&!(min&4095)&&range(min,(size_t)len)&&range(page,4096)){
    if(*(volatile uint32_t*)(uintptr_t)page==id){mmio=min;span=len;cfg_page=page;ok=true;}
   }
  }
  b->free(res);
 }
 b->free(handles);return ok;
}
static uint32_t bread(void*c,size_t o){(void)c;return *(volatile uint32_t*)(uintptr_t)(mmio+o);}
static void bwrite(void*c,size_t o,uint32_t v){(void)c;*(volatile uint32_t*)(uintptr_t)(mmio+o)=v;}
static void barrier(void*c){(void)c;__asm__ volatile("dsb sy":::"memory");}
static uint64_t ms(void*c){(void)c;uint64_t t;__asm__ volatile("isb; mrs %0,cntvct_el0":"=r"(t));return t/tick_hz;}
static void trace(void*c,const char*s,uint32_t n){(void)c;(void)n;m2_log("M23 xHCI ");m2_log(s);m2_log("\n");}

int m23_prepare(system_table*st){
 if(!st||!st->bs||!platform(st)||!find_xh(st->bs)||!range((uintptr_t)&mem,sizeof mem))return 0;
 __asm__ volatile("mrs %0,cntfrq_el0":"=r"(tick_hz));tick_hz/=1000;return tick_hz!=0;
}
uint64_t m23_bar(void){return mmio;}
uint64_t m23_bar_span(void){return span;}
uint64_t m23_cfg(void){return cfg_page;}
bool m23_open_input(void){
 if(!mmio||!span||!cfg_page||!tick_hz||armed)return false;
 volatile uint16_t*pc=(volatile uint16_t*)(uintptr_t)(cfg_page+4);
 *pc=(uint16_t)(*pc|6);barrier(NULL);if((*pc&6)!=6)return false;
 xh_bus bus={NULL,(size_t)span,bread,bwrite,ms,barrier,trace};
 if(xh_start(&host,&bus,&mem,(uintptr_t)&mem,0,HID_KBD_BOOT)!=XH_OK){(void)xh_stop(&host);return false;}
 if(!hid_init(&input_state,32,24)){(void)xh_stop(&host);return false;}
 armed=true;m2_log("M23 NATIVE XHCI BOOT KEYBOARD READY AFTER OWN TTBR0\n");return true;
}
extern void m3_timer_observe_input(void);
bool m23_next_input(hid_event*out){
 if(!armed||!out)return false;uint64_t start=ms(NULL);
 for(;;){
   m3_timer_observe_input();
   const hid_event*e=hid_peek(&input_state);if(e){*out=*e;hid_pop(&input_state);return true;}
   xh_result r=xh_poll(&host,&input_state);
   if(r==XH_DISCONNECTED){m2_log("M23 USB KEYBOARD DISCONNECTED\n");return false;}
   if(r!=XH_OK&&r!=XH_IDLE&&r!=XH_BAD_PACKET&&r!=XH_BACKPRESSURE)return false;
   if(ms(NULL)-start>=180000){m2_log("M23 INPUT TIMEOUT (NO SYNTHETIC FALLBACK)\n");return false;}
   __asm__ volatile("yield");
 }
}
bool m23_close_input(void){
 if(!armed)return true;armed=false;return xh_stop(&host)==XH_OK;
}
/* Nonblocking desktop event poll: never waits for a report or injects input. */
int m3_poll_input(hid_event*out){
 if(!armed||!out)return -1;
 const hid_event*e=hid_peek(&input_state);
 if(!e){xh_result r=xh_poll(&host,&input_state);
   if(r==XH_DISCONNECTED){m2_log("M3 USB DISCONNECTED\n");return -1;}
   if(r!=XH_OK&&r!=XH_IDLE&&r!=XH_BAD_PACKET&&r!=XH_BACKPRESSURE)return -1;
   e=hid_peek(&input_state);}
 if(!e)return 0;
 *out=*e;hid_pop(&input_state);return 1;
}
