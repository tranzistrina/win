/* QEMU-only optical integration probe, NOT a VMware platform driver. */
#include "efi.h"
#include "fb.h"
#include "font.h"
#include "hid_wm.h"
#include "xhci_boot.h"
enum { W=160,H=88 };
static wm_state w;static hid_state input_state;static wm_handle win;
static uint32_t pixels[W*H];static unsigned used;static char line[24];
static xh_dma mem;static xh_host host;static framebuffer screen;
static uint64_t mmio,span,uart,ecam,cfg_page,tick_hz;
static _Alignas(16) uint8_t mapbuf[262144],stack[65536];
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
static void outch(char c){
 volatile uint32_t*p=(volatile uint32_t*)(uintptr_t)uart;
 for(unsigned i=0;i<100000u;++i)if(!(p[6]&32)){p[0]=(unsigned char)c;break;}
}
static void out(const char*s){while(*s)outch(*s++);}
static void number(uint64_t n){char b[32];unsigned i=0;do{b[i++]=(char)('0'+n%10);n/=10;}while(n);while(i)outch(b[--i]);}
static void logn(const char*s,uint64_t n){out(s);outch(' ');number(n);outch('\n');}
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
static void trace(void*c,const char*s,uint32_t n){(void)c;logn(s,n);}
static void glyph(wm_canvas*c,int x,int y,const char*s){
 while(*s){unsigned k=(uint8_t)*s++;if(k<32||k>126)k='?';
  for(unsigned j=0;j<7;++j){
   for(unsigned i=0;i<5;++i){if(font[k-32][j]&(1u<<(4-i)))wm_pixel(c,x+(int)i,y+(int)j,0x102034);}
  }
  x+=6;
 }
}
static void paint(void*unused,wm_handle wh,const wm_info*d,wm_canvas*c){
 (void)unused;(void)wh;(void)d;wm_fill(c,(wm_rect){1,1,151,15},0x9ec4dc);glyph(c,5,4,"ARM64 USB INPUT");
 glyph(c,5,24,"INPUT AFTER UEFI:");glyph(c,5,40,line);
 wm_fill(c,(wm_rect){5,54,143,69},input_state.buttons?0xffbb33:0x88b995);
 glyph(c,8,58,input_state.buttons?"BUTTON DOWN":"EVENT VIEWER");
 wm_frame(c,(wm_rect){0,0,152,80},0x304353);
}
static void frame(void){
 wm_invalidate(&w,win,NULL);wm_render(&w,paint,NULL);
 unsigned z=screen.w>=W*2&&screen.h>=H*2?2:1;
 if(screen.w<W||screen.h<H)return;
 volatile uint32_t*fb=(volatile uint32_t*)(uintptr_t)screen.base;
 for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
  uint32_t col=fb_pixel(&screen,pixels[y*W+x]);for(unsigned v=0;v<z;++v)for(unsigned u=0;u<z;++u)
   fb[(uint64_t)(y*z+v)*screen.pitch+x*z+u]=col;
 }
 if(host.pipe.proto==2){unsigned x=(unsigned)input_state.x*z,y=(unsigned)input_state.y*z;
  fb[(uint64_t)y*screen.pitch+x]=fb_pixel(&screen,0xff55ff);}
}
static _Noreturn void halt(void){for(;;)__asm__ volatile("wfe");}
void hid_guest_main(void){
 out("AFTER ExitBootServices PRIVATE STACK\n");
 volatile uint16_t*pc=(volatile uint16_t*)(uintptr_t)(cfg_page+4);
 *pc=(uint16_t)(*pc|6);barrier(NULL);
 if((*pc&6)!=6){out("PCI command FAIL\n");halt();}
 xh_bus bus={NULL,(size_t)span,bread,bwrite,ms,barrier,trace};
 xh_result r=xh_start(&host,&bus,&mem,(uintptr_t)&mem,0,0);
 if(r!=XH_OK){logn("XH INIT FAIL",r);logn("STAGE",host.stage);logn("PORT",host.port);logn("CC",host.last_cc);(void)xh_stop(&host);halt();}
 wm_surface surf={pixels,W*H,W,W,H};wm_info i={WM_DESKTOP,{4,4,W-4,H-4},0xd8d8cf,WM_VISIBLE|WM_FOCUSABLE,0};
 if(!hid_init(&input_state,W,H)||wm_init(&w,&surf,0x304a5c)!=WM_OK||wm_create(&w,&i,&win)!=WM_OK||wm_set_focus(&w,win)!=WM_OK){out("WM FAIL\n");halt();}
 frame();logn("XHCI BOOT PROTOCOL",host.pipe.proto);logn("ROOT PORT",host.port);out("ARM64 INPUT READY\n");
 for(;;){
   r=xh_poll(&host,&input_state);if(r!=XH_OK&&r!=XH_IDLE&&r!=XH_BACKPRESSURE&&r!=XH_BAD_PACKET&&r!=XH_DISCONNECTED){
       logn("XHCI POLL FAIL",r);(void)xh_stop(&host);halt();}
   while(hid_peek(&input_state)){wm_status v=hid_wm_one(&input_state,&w);if(v==WM_FULL)break;
       if(v!=WM_OK&&v!=WM_NO_TARGET){out("WM BRIDGE FAIL\n");halt();}}
   bool dirty=false;wm_message m;while(wm_poll(&w,&m)==WM_OK){
     if(m.target!=win)continue;
     switch(m.kind){
       case WM_EV_KEY_DOWN:logn("WM DOWN",m.a);break;
       case WM_EV_KEY_UP:logn("WM UP",m.a);break;
       case WM_EV_TEXT:
         if(m.a>=32&&m.a<127){if(used==sizeof(line)-1)used=0;line[used++]=(char)m.a;line[used]=0;}
         if(m.a==8&&used)line[--used]=0;dirty=true;logn("WM CHAR",m.a);break;
       case WM_EV_POINTER_MOVE:out("WM MOVE ");number((uint32_t)m.x);outch(' ');number((uint32_t)m.y);outch('\n');dirty=true;break;
       case WM_EV_BUTTON_DOWN:logn("WM BUTTON DOWN",m.a);dirty=true;break;
       case WM_EV_BUTTON_UP:logn("WM BUTTON UP",m.a);dirty=true;break;default:break;
     }
   }
   if(dirty)frame();
   if(r==XH_DISCONNECTED){out("USB DETACHED\n");logn("XHCI HALT RESULT",xh_stop(&host));halt();}
   __asm__ volatile("yield");
 }
}
extern _Noreturn void hid_guest_enter(void*);
status efi_main(handle image,system_table*s){
 if(!s||!s->bs||!platform(s))return ERR(3);
 boot*b=s->bs;out("INPUT LAB PRE EBS\n");
 if(!find_xh(b)){out("UNSUPPORTED: dedicated QEMU xHCI not found\n");return ERR(3);}
 if(!range((uintptr_t)&mem,sizeof mem)){out("DMA identity map unavailable\n");return ERR(3);}
 __asm__ volatile("mrs %0,cntfrq_el0":"=r"(tick_hz));tick_hz/=1000;if(!tick_hz)return ERR(3);
 /* GOP framebuffer is snapshotted pre-EBS; never call firmware afterward. */
 gop*g=NULL;
 const guid gvalid={0x9042a9de,0x23dc,0x4a38,{0x96,0xfb,0x7a,0xde,0xd0,0x80,0x51,0x6a}};
 status st=b->handle_protocol(s->out_h,&gvalid,(void**)&g);
 if(EFI_ERROR(st)||!g)st=b->locate(&gvalid,NULL,(void**)&g);
 if(EFI_ERROR(st)||!g||!fb_init(&screen,g->mode)||!range(screen.base,(size_t)screen.size)){out("GOP linear framebuffer not supported\n");return ERR(3);}
 (void)b->watchdog(0,0,0,NULL);
 for(unsigned i=0;i<4;++i){
  usize n=sizeof mapbuf,key=0,ds=0;u32 ver=0;st=b->get_map(&n,mapbuf,&key,&ds,&ver);if(EFI_ERROR(st))return st;
  st=b->exit_bs(image,key);if(!EFI_ERROR(st))hid_guest_enter(stack+sizeof stack);
  if(st!=ERR(2))return st;
 }
 return ERR(2);
}
