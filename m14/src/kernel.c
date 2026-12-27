/* M1.0: original native ARM64 bootstrap. No Win16, no copied historical code. */
/* Keep the M1.3 negative-test switches for regression runners. */
#if defined(M13_NEGATIVE_TEST) && !defined(M14_BAD_PPI)
#define M14_BAD_PPI 1
#endif
#if defined(M13_NEGATIVE_TIMEOUT) && !defined(M14_MASK_TIMER)
#define M14_MASK_TIMER 1
#endif
#include "efi.h"
#include "font.h"
#include "fb.h"
#include "gic_types.h"

typedef struct { u32 type,pad; u64 phys,virt,pages,attr; } desc;
typedef struct { guid id; void*table; } config;
typedef struct {
 framebuffer fb;
 u64 arena,pages,available,descriptors,uart,image_base,image_size,pt_pool;
 u32 map_version; u64 map_stride;
 gic_desc irq;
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
 int pre_brk=0,post_brk=0,after_irq_brk=0;
 if(el==4&&ok){
   vectors_ready=setup_vectors();
   if(vectors_ready)pre_brk=probe_once("M12 PRE_SWITCH");
   if(pre_brk){
     mmu_ok=install_tables();
     u64 vbar;__asm__ volatile("mrs %0,vbar_el1":"=r"(vbar));
     if(vbar==(usize)exception_vectors)post_brk=probe_once("M12 POST_SWITCH");
     if(post_brk)run_timer_tests();
     if(mmu_ok && post_brk && timer_ok){
       irq_ok=run_irq_test();
       if(irq_ok)after_irq_brk=probe_once("M14 POST_IRQ");
     }
   }
 }else uart("M12 EL1 TESTS SKIPPED: wrong EL or failed allocator\n");
 uart("M1 CONVENTIONAL_MIB=");uart(a_num);uart("\nM1 MAP_DESCRIPTORS=");uart(d_num);uart("\nM1 EL=");uart(el_num);uart("\n");
 box(0,0,h.fb.w,h.fb.h,0x112a32);
 box(18,18,h.fb.w-36,4,0xf4bc6a);
 letters(30,40,"inh Desk / M1.4",3,0xf6f2de);
 letters(30,83,"NATIVE ARM64 / REAL TIMER IRQ",2,0xa2d7cd);
 box(18,116,h.fb.w-36,56,0x087c73);
 letters(32,135,"EXIT BOOT SERVICES: OK",2,0xffffff);
 letters(30,192,"Own TTBR0:",2,0xa2d7cd);letters(322,192,mmu_ok?"PASS":"FAIL",2,mmu_ok?0x65ef9b:0xf57979);
 letters(30,220,"Private stack + arena:",2,0xa2d7cd);letters(322,220,ok?"PASS":"FAIL",2,ok?0x65ef9b:0xf57979);
 letters(30,248,"BRK pre / post MMU:",2,0xa2d7cd);letters(322,248,(pre_brk&&post_brk)?"PASS":"FAIL",2,(pre_brk&&post_brk)?0x65ef9b:0xf57979);
 letters(30,276,"Masked timer:",2,0xa2d7cd);letters(322,276,timer_ok?"PASS":"FAIL",2,timer_ok?0x65ef9b:0xf57979);
 letters(30,304,"GIC timer IRQ:",2,0xf4bc6a);letters(322,304,irq_ok?"PASS":(h.irq.gic_reason?"SKIP":"FAIL"),2,irq_ok?0x65ef9b:0xf57979);
 char count[24],ppi[24];number(count,irq_count);number(ppi,h.irq.timer_ppi);
 letters(30,332,"Delivered IRQ count:",2,0xa2d7cd);letters(322,332,count,2,0xffffff);
 letters(30,360,"ACPI GTDT PPI:",2,0xa2d7cd);letters(322,360,ppi,2,0xffffff);
 letters(30,388,"BRK after real IRQ:",2,0xa2d7cd);letters(322,388,after_irq_brk?"PASS":"N/A",2,after_irq_brk?0x65ef9b:0xf57979);
 char version[24],reason[24],stage[24];number(version,h.irq.gic_version);number(reason,h.irq.gic_reason);number(stage,v3_phase);
 letters(30,432,"GIC version:",2,0xa2d7cd);letters(215,432,version,2,0xffffff);
 letters(270,432,"reason:",2,0xa2d7cd);letters(378,432,reason,2,0xffffff);
 letters(426,432,"phase:",2,0xa2d7cd);letters(530,432,stage,2,0xffffff);
 char daddr[24],rdaddr[24],md[24],why[24],attr[24];
 number(daddr,h.irq.gicd);number(rdaddr,h.irq.nr?h.irq.range[0].base:0);
 number(md,gdiag_step);number(why,gdiag_type);number(attr,gdiag_par>>56);
 letters(30,465,"D:",1,0xa2d7cd);letters(48,465,daddr,1,0xffffff);
 letters(205,465,"R:",1,0xa2d7cd);letters(225,465,rdaddr,1,0xffffff);
 letters(397,465,"Map stage:",1,0xa2d7cd);letters(478,465,md,1,0xffffff);
 letters(30,483,"EFI type:",1,0xa2d7cd);letters(100,483,why,1,0xffffff);
 letters(225,483,"Attr:",1,0xa2d7cd);letters(270,483,attr,1,0xffffff);
 if(h.irq.gic_version==3 && v3_phase>=6){
   unsigned i=v3_index;char val[24];
#define FIELD(x,y,t,k) do{letters(x,y,t,1,0xa2d7cd);number(val,(k));letters(x+6*(sizeof(t)-1)+3,y,val,1,0xffffff);}while(0)
   FIELD(30,498,"IAR:",irq_ack[i]);FIELD(105,498,"ACTIVE PRE:",irq_active_before[i]);FIELD(225,498,"POST:",irq_active_after[i]);
   FIELD(292,498,"RPR PRE:",v3_rpr0[i]);FIELD(408,498,"POST:",v3_rpr1[i]);FIELD(505,498,"SPLIT:",v3_split);
   FIELD(30,511,"FAILBITS:",v3_checks[i]);FIELD(160,511,"STOPBITS:",v3_cleanup[i]);FIELD(309,511,"CTL:",irq_ctl[i]);
   FIELD(390,511,"TARGET:",v3_target[i]);FIELD(535,511,"TICKS:",irq_ticks[i]);
   if(h.fb.h>=548){
     const char*proof=(v3_pair_complete&&after_irq_brk)?
       ((v3_method[0]==2||v3_method[1]==2)?"EOI PROOF: RPR + SAME PPI REDELIVERED + BRK":"EOI PROOF: GICR ACTIVE + RPR + SAME PPI + BRK"):"EOI PROOF: NOT COMPLETE";
     letters(30,527,proof,1,v3_pair_complete&&after_irq_brk?0x65ef9b:0xf57979);
     FIELD(30,541,"SAMPLED GICR ACTIVE PRE #1:",irq_active_before[0]);FIELD(264,541,"#2:",irq_active_before[1]);
   }
#undef FIELD
 }
 __asm__ volatile("dsb sy":::"memory");
 uart("M14 FRAMEBUFFER OK\nM14 HALTED (WFE)\n");
 for(;;)__asm__ volatile("wfe");
}
__attribute__((noreturn)) void kernel_enter(void*top);
static void (*volatile kernel_switch)(void*)=kernel_enter;
status efi_main(handle image,system_table*s){
 sys=s;if(!s||!s->bs)return ERR(3);
 boot*b=s->bs;b->watchdog(0,0,0,(void*)0);
 loaded_image *loaded=(void*)0;
 status image_status=b->handle_protocol(image,&loaded_id,(void**)&loaded);
 if(EFI_ERROR(image_status)||!loaded||!loaded->base||!loaded->size){msg("M12 missing loaded-image descriptor.");return ERR(3);}
 h.image_base=(usize)loaded->base;h.image_size=loaded->size;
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
 h.uart=pl011_from_acpi(s);discover_gic(s);
 h.pages=ARENA_PAGES;
 st=b->alloc_pages(0,2,h.pages,&h.arena);
 if(EFI_ERROR(st)){msg("M1 allocator arena unavailable.");return st;}
 if(!mapped(h.arena)||!mapped(h.arena+h.pages*4096-1)){msg("M1 allocator arena not mapped.");return ERR(3);}
 st=b->alloc_pages(0,2,TABLE_POOL_PAGES,&h.pt_pool);
 if(EFI_ERROR(st)||!h.pt_pool){msg("M12 page table pool allocation failed.");return ERR(9);}
 b->locate(&serial_id,(void*)0,(void**)&pre_serial);
 msg("M1: exiting firmware boot services.");
 early_serial("M1 PRE_EXIT_BOOT_SERVICES\r\n");
 /* All diagnostics / allocations happen before this loop. No calls other than
    GetMemoryMap and ExitBootServices during the final commit-to-kernel window. */
 for(unsigned retry=0;retry<8;retry++){
   usize n=sizeof(mapbuf),key=0,stride=0;u32 version=0;
   st=b->get_map(&n,mapbuf,&key,&stride,&version);
   if(EFI_ERROR(st)||stride<sizeof(desc)||!stride||n%stride||n>sizeof(mapbuf)||version!=1)return ERR(3);
   h.available=0;h.descriptors=n/stride;h.map_version=version;h.map_stride=stride;
   int arena_reserved=0,pt_reserved=0;
   for(usize j=0;j<n;j+=stride){
     const desc*d=(const desc*)(const void*)(mapbuf+j);
     if(d->pages>(~0ULL-d->phys)/4096)return ERR(3);
     if(d->type==7){if(h.available>~0ULL-d->pages)return ERR(3);h.available+=d->pages;}
     if(d->type==2 && h.arena>=d->phys && h.arena+h.pages*4096<=d->phys+d->pages*4096)arena_reserved=1;
     if(d->type==2 && h.pt_pool>=d->phys && h.pt_pool+TABLE_POOL_PAGES*4096ULL<=d->phys+d->pages*4096)pt_reserved=1;
   }
   if(!arena_reserved||!pt_reserved)return ERR(3);
   st=b->exit_bs(image,key);
   if(!EFI_ERROR(st)){kernel_switch(stackbuf+sizeof(stackbuf));for(;;)__asm__ volatile("wfe");}
   if(st!=ERR(2))return st;
 }
 return ERR(2);
}

