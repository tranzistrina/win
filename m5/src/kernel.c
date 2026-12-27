/* M2.1: native ARM64 kernel and synthetic Win16 user-mode integration. */
#include "efi.h"
#include "m23_bind.h"
#include "m3_sata.h"
#ifdef M4_DISK_BOOT
#include "m4_bootdisk.h"
#if defined(M4_SATA_IDENTIFY_PORT)
#error disk boot cannot run an optical-controller probe
#endif
#endif
#include "m4_sata_persist.h"
#ifdef M4_QEMU_PERSIST_TEST

#endif
#include "font.h"
#include "fb.h"
#include "gic_types.h"

typedef struct { u32 type,pad; u64 phys,virt,pages,attr; } desc;
typedef struct { guid id; void*table; } config;
typedef struct {
 framebuffer fb;
 u64 arena,pages,available,descriptors,uart,image_base,image_size,pt_pool;
 u32 map_version; u64 map_stride; gic_desc irq;
} handoff;
static handoff h;
static _Alignas(16) u8 mapbuf[262144];
static _Alignas(16) u8 stackbuf[32768];
#define ARENA_PAGES 16
#define TABLE_POOL_PAGES 128
static const guid gop_id={0x9042a9de,0x23dc,0x4a38,{0x96,0xfb,0x7a,0xde,0xd0,0x80,0x51,0x6a}};
typedef struct {
 u32 revision; handle parent; system_table *table; handle device;
 void *path,*reserved; u32 options_size; void *options; void *base; u64 size; u32 code_type,data_type; void *unload;
} loaded_image;
_Static_assert(OFF(loaded_image,base)==64 && OFF(loaded_image,size)==72,"EFI Loaded Image ABI");
static const guid loaded_id={0x5b1b31a1,0x9562,0x11d2,{0x8e,0x3f,0x00,0xa0,0xc9,0x69,0x72,0x3b}};
static const guid acpi20={0x8868e871,0xe4f1,0x11d3,{0xbc,0x22,0x00,0x80,0xc7,0x3c,0x88,0x81}};
static system_table *sys;
typedef struct serial_io {u32 version;void *reset,*set_attr,*set_ctl,*get_ctl;status(*write)(struct serial_io*,usize*,void*);} serial_io;
static serial_io *pre_serial;
static const guid serial_id={0xbb25cf6f,0xf1d4,0x11d2,{0x9a,0x0c,0x00,0x90,0x27,0x3f,0xc1,0xfd}};

static void msg(const char*s){u16 b[120];int n=0;while(*s&&n<116)b[n++]=(u8)*s++;b[n++]='\r';b[n++]='\n';b[n]=0;if(sys->out)sys->out->puts(sys->out,b);}
static int eq(const void*a,const void*b,unsigned n){const u8*x=a,*y=b;while(n--)if(*x++!=*y++)return 0;return 1;}
static u32 le32(const u8*p){return (u32)p[0]|((u32)p[1]<<8)|((u32)p[2]<<16)|((u32)p[3]<<24);}
static u64 le64(const u8*p){return le32(p)|((u64)le32(p+4)<<32);}
static int checksum(const u8*p,u32 n){u8 sum=0;for(u32 i=0;i<n;i++)sum+=p[i];return sum==0;}
static int mapped(u64 address){
 u64 el,par,control;
 __asm__ volatile("mrs %0, CurrentEL":"=r"(el));
 if(el==4){
   __asm__ volatile("mrs %0,sctlr_el1":"=r"(control));
   if(!(control&1))return 1;
   __asm__ volatile("at s1e1r,%0; isb"::"r"(address):"memory");
 }else if(el==8){
   __asm__ volatile("mrs %0,sctlr_el2":"=r"(control));
   if(!(control&1))return 1;
   __asm__ volatile("at s1e2r,%0; isb"::"r"(address):"memory");
 }else return 0;
 __asm__ volatile("mrs %0,par_el1":"=r"(par));
 return !(par&1);
}
static const u8* sdt(u64 address){
 if(address<4096||address>~0ULL-1048576||!mapped(address)||!mapped(address+35))return (void*)0;
 const u8*p=(const u8*)(usize)address;u32 n=le32(p+4);
 if(n<36||n>1048576)return (void*)0;
 for(u64 q=0;q<n;q+=4096)if(!mapped(address+q))return (void*)0;
 if(!mapped(address+n-1)||!checksum(p,n))return (void*)0;
 return p;
}
static u64 pl011_from_acpi(system_table*s){
 if(!s->table||s->tables>2048)return 0;
 const config*c=s->table;
 for(usize i=0;i<s->tables;i++)if(eq(&c[i].id,&acpi20,16)){
   const u8*p=c[i].table;if(!p||!mapped((usize)p)||!mapped((usize)p+35))continue;
   if(!eq(p,"RSD PTR ",8)||p[15]<2||!checksum(p,20)||le32(p+20)!=36||!checksum(p,36))continue;
   const u8*xs=sdt(le64(p+24));if(!xs||!eq(xs,"XSDT",4))continue;
   for(u32 n=36,size=le32(xs+4);n+8<=size;n+=8){
     const u8*t=sdt(le64(xs+n));
     if(!t||!eq(t,"SPCR",4)||le32(t+4)<64||t[36]!=3||t[40]!=0||t[42]!=0)continue;
     /* SPCR declares a PL011 MMIO register block, no guessed platform addresses. */
     u64 addr=le64(t+44);
     if(addr>=4096&&!(addr&3)&&addr<=~0ULL-0x1000&&mapped(addr)&&mapped(addr+0x18))return addr;
   }
 }
 return 0;
}
#include "gic_acpi.h"
static void early_serial(const char*s){
 if(!pre_serial||!pre_serial->write)return;usize n=0;while(s[n])n++;
 pre_serial->write(pre_serial,&n,(void*)s);
}
static void uart_put(char ch){
 if(!h.uart)return;
 volatile u32*fr=(volatile u32*)(usize)(h.uart+0x18);
 volatile u32*dr=(volatile u32*)(usize)h.uart;
 for(u32 i=0;i<1000000;i++)if(!(*fr&0x20)){*dr=(u32)(u8)ch;return;}
}
static void uart(const char*s){while(*s){if(*s=='\n')uart_put('\r');uart_put(*s++);}}
static void number(char buf[24],u64 n){char rev[24];unsigned k=0;do {rev[k++]=(char)('0'+n%10);n/=10;}while(n);unsigned i=0;while(k)buf[i++]=rev[--k];buf[i]=0;}
static void box(u32 x,u32 y,u32 w,u32 height,u32 rgb){
 if(x>=h.fb.w||y>=h.fb.h) return;
 if(w>h.fb.w-x)w=h.fb.w-x;
 if(height>h.fb.h-y)height=h.fb.h-y;
 u32 color=fb_pixel(&h.fb,rgb);volatile u32*base=(volatile u32*)(usize)h.fb.base;
 for(u32 row=0;row<height;row++){volatile u32*p=base+(u64)(y+row)*h.fb.pitch+x;for(u32 col=0;col<w;col++)p[col]=color;}
}
static void letters(u32 x,u32 y,const char*s,u32 zoom,u32 col){
 while(*s){u8 c=(u8)*s++;if(c<32||c>126)c='?';
 for(u32 j=0;j<7;j++)for(u32 i=0;i<5;i++)if(font[c-32][j]&(1U<<(4-i)))box(x+i*zoom,y+j*zoom,zoom,zoom,col);
 x+=6*zoom;}
}
static u64 next_page;
static volatile u64*alloc_page(void){
 if(next_page>=h.pages)return (void*)0;
 u64 ptr=h.arena+4096*next_page++;
 volatile u64*page=(volatile u64*)(usize)ptr;
 for(unsigned i=0;i<512;i++)page[i]=0;
 return page;
}
#include "exceptions.h"
#include "mmu.h"
#include "gic_runtime.h"
#include "gicv3.h"
#include "m3_timer.h"
#include "guest.h"
/* Persistent graphics breadcrumbs: visible even if no PL011 is available.
   Top strip slots (left→right): before EBS, returned EBS, private stack,
   allocator, pre-BRK, own TTBR0, timer, SATA mount, USB setup. */
static void breadcrumb(unsigned i,u32 color){box(8+i*26,4,22,12,color);__asm__ volatile("dsb sy":::"memory");}
static unsigned usb_row=310,tracecount;
static char retained[64][70];
static void retain(const char*s){unsigned i=0,k=tracecount++%64;while(*s&&i<69)retained[k][i++]=*s++;retained[k][i]=0;}
static void show_retained(void){
 unsigned n=tracecount>48?48:tracecount,start=tracecount-n;
 for(unsigned i=0;i<n;++i){unsigned col=i/24,row=i%24;
  letters(16+col*(h.fb.w/2),110+row*18,retained[(start+i)%64],1,0xf4bc6a);
 }
}
void m3_usb_progress(const char*s,u32 n){
 char b[70];unsigned i=0;while(*s&&i<56)b[i++]=*s++;b[i++]=' ';
 static const char d[]="0123456789ABCDEF";
 for(unsigned j=0;j<8;++j)b[i++]=d[(n>>(28-j*4))&15];b[i]=0;
 retain(b);if(usb_row+16>=h.fb.h)usb_row=310;
 box(20,usb_row,h.fb.w>40?h.fb.w-40:0,16,0x112a32);
 letters(30,usb_row,b,1,0xf4bc6a);usb_row+=16;
 __asm__ volatile("dsb sy":::"memory");
}
void m2_log(const char *s){uart(s);}
#include "shell.h"
void m3_mouse_viewport(unsigned *fw,unsigned *fh,unsigned *left,unsigned *top,unsigned *zoom){
 *fw=h.fb.w;*fh=h.fb.h;unsigned z=h.fb.w/M3_W,y=h.fb.h/M3_H;
 if(y<z)z=y;if(z>3)z=3;*zoom=z;
 *left=(h.fb.w-M3_W*z)/2;*top=(h.fb.h-M3_H*z)/2;
}
void m3_present(const uint32_t *pixels,unsigned width,unsigned height){
 if(!pixels||!width||!height||width>h.fb.w||height>h.fb.h)return;
 if(width!=M3_W||height!=M3_H)return;
 u32 fw,fh,left,top,zoom;m3_mouse_viewport(&fw,&fh,&left,&top,&zoom);if(!zoom)return;
 box(0,0,fw,fh,0x008080);
 volatile u32 *base=(volatile u32*)(usize)h.fb.base;
 for(u32 row=0;row<height;row++)for(u32 col=0;col<width;col++){
   u32 color=fb_pixel(&h.fb,pixels[row*width+col]);
   for(u32 y=0;y<zoom;y++)for(u32 x=0;x<zoom;x++)base[(u64)(top+row*zoom+y)*h.fb.pitch+left+col*zoom+x]=color;
 }
 __asm__ volatile("dsb sy":::"memory");
}
uint32_t m5_ticks_ms(void){
 u64 now,freq;__asm__ volatile("mrs %0,cntvct_el0":"=r"(now));__asm__ volatile("mrs %0,cntfrq_el0":"=r"(freq));
 return freq?(uint32_t)((now/freq)*1000u+(now%freq)*1000u/freq):0;
}
static unsigned menu_timer_start,menu_timer_logged;
static bool in_guest_wait;
void m3_wait_begin(bool guest){
 in_guest_wait=guest;
 if(guest)m3_timer_wait_begin();
 else {menu_timer_start=periodic_count;menu_timer_logged=0;}
}
void m3_idle(void){
 if(in_guest_wait)m3_timer_observe_input();
 else if(periodic_armed&&!menu_timer_logged&&periodic_count-menu_timer_start>=3){
    menu_timer_logged=1;char n[24];number(n,periodic_count-menu_timer_start);
    uart("M3 DESKTOP IDLE IRQ DELTA=");uart(n);uart("\n");
 }
 __asm__ volatile("yield");
}
__attribute__((noreturn)) void kernel_main(void){
 /* Called ONLY after successful ExitBootServices and private-stack switch. */
 breadcrumb(2,0x85e9be);uart("M1 POST_EXIT_BOOT_SERVICES\n");
 volatile u64*a=alloc_page(),*b=alloc_page();int ok=a&&b&&a!=b;
 if(ok){
   for(unsigned i=0;i<512;i++){a[i]=0x1234fedc00000000ULL+i;b[i]=0xa5a50000deca0000ULL+i;}
   for(unsigned i=0;i<512;i++)if(a[i]!=0x1234fedc00000000ULL+i||b[i]!=0xa5a50000deca0000ULL+i)ok=0;
   for(unsigned i=2;i<h.pages;i++)if(!alloc_page())ok=0;
   if(alloc_page())ok=0;
 }
 breadcrumb(3,ok?0x65ef9b:0xf57979);uart(ok?"M1 PAGE_ALLOCATOR PASS\n":"M1 PAGE_ALLOCATOR FAIL\n");
 char a_num[24],d_num[24],el_num[24];u64 el;__asm__ volatile("mrs %0,CurrentEL":"=r"(el));
 number(a_num,h.available/256);number(d_num,h.descriptors); number(el_num,el>>2);
 int pre_brk=0,post_brk=0;
 if(el==4&&ok){
   vectors_ready=setup_vectors();
   if(vectors_ready)pre_brk=probe_once("M12 PRE_SWITCH");
   if(pre_brk){
     breadcrumb(4,0x65ef9b);mmu_ok=install_tables();
     breadcrumb(5,mmu_ok?0x65ef9b:0xf57979);
     u64 vbar;__asm__ volatile("mrs %0,vbar_el1":"=r"(vbar));
     if(vbar==(usize)exception_vectors)post_brk=probe_once("M12 POST_SWITCH");
     if(post_brk){run_timer_tests();breadcrumb(6,timer_ok?0x65ef9b:0xf57979);}
   }
 }else uart("M12 EL1 TESTS SKIPPED: wrong EL or failed allocator\n");
 uart("M1 CONVENTIONAL_MIB=");uart(a_num);uart("\nM1 MAP_DESCRIPTORS=");uart(d_num);uart("\nM1 EL=");uart(el_num);uart("\n");
 box(0,0,h.fb.w,h.fb.h,0x112a32);
 box(18,18,h.fb.w-36,4,0xf4bc6a);
 letters(30,40,"inh Desk / M3",3,0xf6f2de);
 letters(30,83,"NATIVE ARM64 / WIN16 SUBSYSTEM",2,0xa2d7cd);
 box(18,116,h.fb.w-36,42,0x087c73);
 letters(32,130,"EXIT BOOT SERVICES: OK",2,0xffffff);
 letters(30,170,ok?"Private stack + arena: PASS":"Private stack + arena: FAIL",2,ok?0x65ef9b:0xf57979);
 letters(30,192,pre_brk&&post_brk?"Pre/post BRK / ERET: PASS":"BRK / ERET: FAIL",2,pre_brk&&post_brk?0x65ef9b:0xf57979);
 letters(30,214,mmu_ok?"Own TTBR0 MMU: PASS":"Own TTBR0 MMU: FAIL",2,mmu_ok?0x65ef9b:0xf57979);
 letters(30,236,timer_ok?"Masked timer (5 / 20 ms): PASS":"Masked timer: FAIL",2,timer_ok?0x65ef9b:0xf57979);
 if(ok&&pre_brk&&post_brk&&mmu_ok&&timer_ok){
   int irq_ready=m3_timer_setup();
   if(irq_ready<0){
     uart("M3 UNSAFE IRQ STATE: GUEST NOT STARTED\n");
     letters(30,266,"IRQ CLEANUP FAILED - GUEST NOT STARTED",2,0xf57979);
     for(;;)__asm__ volatile("wfe");
   }
   m3_timer_status(irq_ready,0);
   uart("M3 DESKTOP START AFTER OWN TTBR0\n");
   launch_fs source;
#ifdef M4_SATA_IDENTIFY_PORT
   int marked=m4_sata_read_only_probe();
   box(0,0,h.fb.w,h.fb.h,0x112a32);
   letters(20,40,marked?"READ ONLY SATA MARKER PASS":"READ ONLY SATA PROBE REFUSED",2,marked?0x65ef9b:0xf57979);
   letters(16,76,"No media writes. Record identified disk and probe result.",1,0xffffff);
   show_retained();
   uart("M4 READ ONLY PROBE COMPLETE\n");
   for(;;)__asm__ volatile("wfe");
#endif

#ifdef M4_DISK_BOOT
   int mounted=m4_bootdisk_mount();breadcrumb(7,mounted?0x65ef9b:0xf57979);
   int sourced=mounted&&m4_bootdisk_source(&source);
#else
   int mounted=m3_sata_mount();breadcrumb(7,mounted?0x65ef9b:0xf57979);
   int sourced=mounted&&m3_sata_source(&source);
#endif
   persist_device store;
   int persistent=sourced&&m4_sata_persist_device(&store);
   int ran=sourced&&m4_desktop_run_with_storage(&source,"/APPS",persistent?&store:NULL);
   int pclosed=m4_sata_persist_close();
#ifdef M4_DISK_BOOT
   int closed=m4_bootdisk_close()&&pclosed;
#else
   int closed=m3_sata_close()&&pclosed;
#endif
   int stopped=m3_timer_finish(irq_ready);
   uart(ran&&closed&&stopped?"M3 DESKTOP SHUTDOWN PASS\n":"M3 DESKTOP ENDED WITH ERROR\n");
   if(!(ran&&closed&&stopped)){
      m3_usb_progress("GIC SETUP",(u32)irq_ready);
      m3_usb_progress("MMU / TIMER",(mmu_ok?1u:0)|(timer_ok?2u:0));
      m3_usb_progress("SATA MOUNT / SOURCE",(mounted?1u:0)|(sourced?2u:0));
      m3_usb_progress("SHELL STAGE",m3_shell_stage());
      m3_usb_progress("RUN / SATA CLOSE / TIMER STOP",(ran?1u:0)|(closed?2u:0)|(stopped?4u:0));
#ifdef M4_DISK_BOOT
      m3_usb_progress("BOOT DISK STAGE",m4_bootdisk_stage());
#else
      m3_sata_dump_status();
#endif
      m23_dump_status();
   }
   box(0,0,h.fb.w,h.fb.h,0x112a32);
   letters(30,40,ran&&closed&&stopped?"Desktop closed - safe to power off":"Desktop stopped - check device status",2,ran&&closed&&stopped?0x65ef9b:0xf57979);
   if(!(ran&&closed&&stopped)){letters(16,76,"Saved diagnostics - snapshot after shutdown",1,0xffffff);show_retained();}
 }else{
   letters(30,266,"NE / WIN16: SKIPPED (KERNEL CHECK FAILED)",2,0xf57979);
   uart("M2 GUEST SKIPPED: KERNEL NOT READY\n");
 }
 __asm__ volatile("dsb sy":::"memory");
 uart("M2 FRAMEBUFFER OK\nM2 HALTED (WFE)\n");
 for(;;)__asm__ volatile("wfe");
}
__attribute__((noreturn)) void kernel_enter(void*top);
static void (*volatile kernel_switch)(void*)=kernel_enter;
/* Diagnostic build: never return to Boot Manager on an early failure. */
static bool pre_gop_ok;
static _Noreturn void pre_fail(const char*s,u32 code){
 msg(s);if(pre_gop_ok&&h.fb.base&&h.fb.w>=640&&h.fb.h>=520){
  box(0,120,h.fb.w,92,0x682c34);letters(18,132,"PRE-EBS ADMISSION FAILURE",2,0xffffff);
  letters(18,160,s,1,0xffffff);m3_usb_progress("LAST STAGE/RETURN",code);
 }__asm__ volatile("dsb sy":::"memory");for(;;)__asm__ volatile("wfe");
}
status efi_main(handle image,system_table*s){
 sys=s;if(!s||!s->bs)return ERR(3);msg("M3: entry reached.");
 boot*b=s->bs;b->watchdog(0,0,0,(void*)0);
 loaded_image *loaded=(void*)0;
 status image_status=b->handle_protocol(image,&loaded_id,(void**)&loaded);
 if(EFI_ERROR(image_status)||!loaded||!loaded->base||!loaded->size){pre_fail("M12 missing loaded-image descriptor", (u32)image_status);}
 h.image_base=(usize)loaded->base;h.image_size=loaded->size;
 gop*video=(void*)0;
 status st=b->handle_protocol(s->out_h,&gop_id,(void**)&video);
 if(EFI_ERROR(st)||!video)st=b->locate(&gop_id,(void*)0,(void**)&video);
 if(!video||EFI_ERROR(st)||!video->mode){pre_fail("M1 needs graphics", (u32)st);}
 for(u32 i=0;i<video->mode->count;i++){mode_info*m=(void*)0;usize n=0;
   if(!EFI_ERROR(video->query(video,i,&n,&m))&&m){int good=n>=sizeof(*m)&&m->w==800&&m->h==600&&m->format<=2;b->free(m);if(good){if(i!=video->mode->current)video->set(video,i);break;}}
 }
 if(!fb_init(&h.fb,video->mode)||h.fb.w<640||h.fb.h<520||!mapped(h.fb.base)||!mapped(h.fb.base+(u64)(h.fb.h-1)*h.fb.pitch*4+(u64)h.fb.w*4-1)){
   pre_fail("No usable linear framebuffer",3);
 }
 pre_gop_ok=true;box(0,0,h.fb.w,h.fb.h,0x112a32);letters(20,50,"M3 FUSION USB DIAGNOSTIC",2,0xffffff);
 letters(20,90,"ACPI / DISCOVER GIC",2,0x65ef9b);
 h.uart=pl011_from_acpi(s);discover_gic(s);
 letters(20,115,"PCI / PREPARE USB",2,0x65ef9b);
 if(!m23_prepare(s)){
   uart("M23 INPUT PLATFORM UNSUPPORTED BEFORE EBS\n");
   pre_fail("XHCI prep refused",m23_prepare_stage());
 }
#ifdef M4_DISK_BOOT
 letters(20,140,"BOOT ESP / READONLY APPS PREFETCH",2,0x65ef9b);
 if(!m4_bootdisk_prepare(s,loaded->device)){
   uart("M4 BOOT DISK PREFETCH REFUSED BEFORE EBS\n");
   pre_fail("Boot ESP/APPS.IMG refused",m4_bootdisk_stage());
 }
 uart("M4 BOOT DISK PREFETCH EXACT READ COMPLETE\n");
#else
 letters(20,140,"PCI / PREPARE SATA",2,0x65ef9b);
 if(!m3_sata_prepare(s)){
   uart("M3 SATA PLATFORM UNSUPPORTED BEFORE EBS\n");
   pre_fail("SATA prep refused",m3_sata_prepare_stage());
 }
#endif
#ifdef M4_QEMU_PERSIST_TEST
 if(!m4_sata_persist_prepare(s))uart("M4 NO DEDICATED STORAGE - RAM fallback\n");
#endif
 h.pages=ARENA_PAGES;
 st=b->alloc_pages(0,2,h.pages,&h.arena);
 if(EFI_ERROR(st)){pre_fail("Allocator arena unavailable",(u32)st);}
 if(!mapped(h.arena)||!mapped(h.arena+h.pages*4096-1)){pre_fail("Allocator arena not mapped",3);}
 st=b->alloc_pages(0,2,TABLE_POOL_PAGES,&h.pt_pool);
 if(EFI_ERROR(st)||!h.pt_pool){pre_fail("Page table pool allocation failed",(u32)st);}
 b->locate(&serial_id,(void*)0,(void**)&pre_serial);
 msg("M1: exiting firmware boot services.");
 early_serial("M1 PRE_EXIT_BOOT_SERVICES\r\n");
 box(0,0,h.fb.w,h.fb.h,0x112a32);letters(30,40,"M3 FUSION USB / PRE EBS",2,0xf6f2de);breadcrumb(0,0x65ef9b);
 /* All diagnostics / allocations happen before this loop. No calls other than
    GetMemoryMap and ExitBootServices during the final commit-to-kernel window. */
 for(unsigned retry=0;retry<8;retry++){
   usize n=sizeof(mapbuf),key=0,stride=0;u32 version=0;
   st=b->get_map(&n,mapbuf,&key,&stride,&version);
   if(EFI_ERROR(st)||stride<sizeof(desc)||!stride||n%stride||n>sizeof(mapbuf)||version!=1)pre_fail("Memory map invalid / other prep error",3);
   h.available=0;h.descriptors=n/stride;h.map_version=version;h.map_stride=stride;
   int arena_reserved=0,pt_reserved=0;
   for(usize j=0;j<n;j+=stride){
     const desc*d=(const desc*)(const void*)(mapbuf+j);
     if(d->pages>(~0ULL-d->phys)/4096)pre_fail("Memory map invalid / other prep error",3);
     if(d->type==7){if(h.available>~0ULL-d->pages)pre_fail("Memory map invalid / other prep error",3);h.available+=d->pages;}
     if(d->type==2 && h.arena>=d->phys && h.arena+h.pages*4096<=d->phys+d->pages*4096)arena_reserved=1;
     if(d->type==2 && h.pt_pool>=d->phys && h.pt_pool+TABLE_POOL_PAGES*4096ULL<=d->phys+d->pages*4096)pt_reserved=1;
   }
   if(!arena_reserved||!pt_reserved)pre_fail("Memory map invalid / other prep error",3);
   st=b->exit_bs(image,key);
   if(!EFI_ERROR(st)){breadcrumb(1,0x65ef9b);kernel_switch(stackbuf+sizeof(stackbuf));for(;;)__asm__ volatile("wfe");}
   if(st!=ERR(2))pre_fail("ExitBootServices failed",(u32)st);
 }
 pre_fail("ExitBootServices retry limit",2);
}

