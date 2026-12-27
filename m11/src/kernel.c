/* M1.0: original native ARM64 bootstrap. No Win16, no copied historical code. */
#include "efi.h"
#include "font.h"
#include "fb.h"

typedef struct { u32 type,pad; u64 phys,virt,pages,attr; } desc;
typedef struct { guid id; void*table; } config;
typedef struct {
 framebuffer fb;
 u64 arena,pages,available,descriptors,uart;
 u32 map_version;
} handoff;
static handoff h;
static _Alignas(16) u8 mapbuf[262144];
static _Alignas(16) u8 stackbuf[32768];
#define ARENA_PAGES 16
static const guid gop_id={0x9042a9de,0x23dc,0x4a38,{0x96,0xfb,0x7a,0xde,0xd0,0x80,0x51,0x6a}};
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
__attribute__((noreturn)) void kernel_main(void){
 /* Called ONLY after successful ExitBootServices and private-stack switch. */
 uart("M1 POST_EXIT_BOOT_SERVICES\n");
 volatile u64*a=alloc_page(),*b=alloc_page();int ok=a&&b&&a!=b;
 if(ok){
   for(unsigned i=0;i<512;i++){a[i]=0x1234fedc00000000ULL+i;b[i]=0xa5a50000deca0000ULL+i;}
   for(unsigned i=0;i<512;i++)if(a[i]!=0x1234fedc00000000ULL+i||b[i]!=0xa5a50000deca0000ULL+i)ok=0;
   for(unsigned i=2;i<h.pages;i++)if(!alloc_page())ok=0;
   if(alloc_page())ok=0;
 }
 uart(ok?"M1 PAGE_ALLOCATOR PASS\n":"M1 PAGE_ALLOCATOR FAIL\n");
 char a_num[24],d_num[24],el_num[24];u64 el;__asm__ volatile("mrs %0,CurrentEL":"=r"(el));
 number(a_num,h.available/256);number(d_num,h.descriptors); number(el_num,el>>2);
 if(el==4 && ok)run_el1_tests();else uart("M11 EL1 TESTS SKIPPED: wrong EL or failed allocator\n");
 uart("M1 CONVENTIONAL_MIB=");uart(a_num);uart("\nM1 MAP_DESCRIPTORS=");uart(d_num);uart("\nM1 EL=");uart(el_num);uart("\n");
 box(0,0,h.fb.w,h.fb.h,0x112a32);
 box(18,18,h.fb.w-36,4,0xf4bc6a);
 letters(30,40,"inh Desk / M1.1",3,0xf6f2de);
 letters(30,83,"NATIVE ARM64 / EXCEPTIONS AND TIMER",2,0xa2d7cd);
 box(18,116,h.fb.w-36,56,0x087c73);
 letters(32,135,"EXIT BOOT SERVICES: OK",2,0xffffff);
 letters(30,196,"EFI descriptors:",2,0xa2d7cd);letters(322,196,d_num,2,0xffffff);
 letters(30,226,"Conventional MiB:",2,0xa2d7cd);letters(322,226,a_num,2,0xffffff);
 letters(30,256,"Exception level:",2,0xa2d7cd);letters(322,256,el_num,2,0xffffff);
 letters(30,286,ok?"Private stack + arena: PASS":"Private stack + arena: FAIL",2,ok?0x65ef9b:0xf57979);
 letters(30,320,vectors_ready?"VBAR_EL1 own table: READY":"VBAR_EL1 own table: FAIL",2,vectors_ready?0x65ef9b:0xf57979);
 letters(30,350,trap_ok?"BRK / ERET + registers: PASS":"BRK / ERET + registers: FAIL",2,trap_ok?0x65ef9b:0xf57979);
 letters(30,380,timer_ok?"Masked timer (5 / 20 ms): PASS":"Masked timer: FAIL",2,timer_ok?0x65ef9b:0xf57979);
 char hz[24];number(hz,timer_hz);letters(30,410,"CNTFRQ Hz:",2,0xa2d7cd);letters(174,410,hz,2,0xffffff);
 letters(30,454,"NO IRQ / INHERITED MMU / NO EFI CALLS",2,0xf4bc6a);
 letters(30,483,"IRQ routing, MMU tables and device drivers are next.",1,0xa2d7cd);
 letters(30,503,"Use the VM controls to power off.",1,0xa2d7cd);
 __asm__ volatile("dsb sy":::"memory");
 uart("M11 FRAMEBUFFER OK\nM11 HALTED (WFE)\n");
 for(;;)__asm__ volatile("wfe");
}
__attribute__((noreturn)) void kernel_enter(void*top);
static void (*volatile kernel_switch)(void*)=kernel_enter;
status efi_main(handle image,system_table*s){
 sys=s;if(!s||!s->bs)return ERR(3);
 boot*b=s->bs;b->watchdog(0,0,0,(void*)0);
 gop*video=(void*)0;
 status st=b->handle_protocol(s->out_h,&gop_id,(void**)&video);
 if(EFI_ERROR(st)||!video)st=b->locate(&gop_id,(void*)0,(void**)&video);
 if(!video||EFI_ERROR(st)||!video->mode){msg("M1 needs graphics.");return ERR(3);}
 for(u32 i=0;i<video->mode->count;i++){mode_info*m=(void*)0;usize n=0;
   if(!EFI_ERROR(video->query(video,i,&n,&m))&&m){int good=n>=sizeof(*m)&&m->w==800&&m->h==600&&m->format<=2;b->free(m);if(good){if(i!=video->mode->current)video->set(video,i);break;}}
 }
 if(!fb_init(&h.fb,video->mode)||h.fb.w<640||h.fb.h<520||!mapped(h.fb.base)||!mapped(h.fb.base+(u64)(h.fb.h-1)*h.fb.pitch*4+(u64)h.fb.w*4-1)){
   msg("M1 requires a mapped linear framebuffer; no ExitBootServices performed.");return ERR(3);
 }
 h.uart=pl011_from_acpi(s);
 h.pages=ARENA_PAGES;
 st=b->alloc_pages(0,2,h.pages,&h.arena);
 if(EFI_ERROR(st)){msg("M1 allocator arena unavailable.");return st;}
 if(!mapped(h.arena)||!mapped(h.arena+h.pages*4096-1)){msg("M1 allocator arena not mapped.");return ERR(3);}
 b->locate(&serial_id,(void*)0,(void**)&pre_serial);
 msg("M1: exiting firmware boot services.");
 early_serial("M1 PRE_EXIT_BOOT_SERVICES\r\n");
 /* All diagnostics / allocations happen before this loop. No calls other than
    GetMemoryMap and ExitBootServices during the final commit-to-kernel window. */
 for(unsigned retry=0;retry<8;retry++){
   usize n=sizeof(mapbuf),key=0,stride=0;u32 version=0;
   st=b->get_map(&n,mapbuf,&key,&stride,&version);
   if(EFI_ERROR(st)||stride<sizeof(desc)||!stride||n%stride||n>sizeof(mapbuf)||version!=1)return ERR(3);
   h.available=0;h.descriptors=n/stride;h.map_version=version;
   int arena_reserved=0;
   for(usize j=0;j<n;j+=stride){
     const desc*d=(const desc*)(const void*)(mapbuf+j);
     if(d->pages>(~0ULL-d->phys)/4096)return ERR(3);
     if(d->type==7){if(h.available>~0ULL-d->pages)return ERR(3);h.available+=d->pages;}
     if(d->type==2 && h.arena>=d->phys && h.arena+h.pages*4096<=d->phys+d->pages*4096)arena_reserved=1;
   }
   if(!arena_reserved)return ERR(3);
   st=b->exit_bs(image,key);
   if(!EFI_ERROR(st)){kernel_switch(stackbuf+sizeof(stackbuf));for(;;)__asm__ volatile("wfe");}
   if(st!=ERR(2))return st;
 }
 return ERR(2);
}

