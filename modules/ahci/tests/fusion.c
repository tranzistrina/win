/* Standalone optical-only guest for disposable VMware Fusion ARM and QEMU virt.
   Requires supported UEFI PCI I/O, ACPI, flat CPU->bus DMA, no assigned IOMMU.
   Ignores all SATA disks. See README before running. */
#include "efi.h"
#include "fb.h"
#include "font.h"
#include "../pci_ahci.h"
#include "iso9660.h"
int iso_ne_probe(iso_sector_reader,void *,uint32_t);
static struct ah_hba host;static struct ah_port port;static struct ah_ecam windows[16];
static struct ah_dma *dma;static uint64_t dbus,abar,cfg_addr,uart;
static uint32_t abar_bytes,line_size;static int qemu,vmw,post;
static system_table *sys;static framebuffer screen;static unsigned xpix=8,ypix=8;
_Alignas(16) static uint8_t mapbuf[256*1024];
void *memset(void*d,int c,size_t n){uint8_t*p=d;while(n--)*p++=(uint8_t)c;return d;}
void *memcpy(void*d,const void *s,size_t n){uint8_t*p=d;const uint8_t*q=s;while(n--)*p++=*q++;return d;}
static uint32_t le32(const uint8_t*p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static uint64_t le64(const uint8_t*p){return le32(p)|(uint64_t)le32(p+4)<<32;}
static int eq(const void*a,const void*b,size_t n){const uint8_t*p=a,*q=b;while(n--)if(*p++!=*q++)return 0;return 1;}
static int sum(const uint8_t*p,size_t n){unsigned s=0;while(n--)s+=*p++;return !(s&255u);}
static int textcontains(const u16*p,const char *s){
    if(!p)return 0;for(unsigned i=0;i<200&&p[i];i++){unsigned j=0;while(s[j]&&i+j<200&&p[i+j]==(unsigned char)s[j])j++;if(!s[j])return 1;}return 0;
}
static void barrier(void*p){(void)p;__asm__ volatile("dsb sy":::"memory");}
static void pausecpu(void*p){(void)p;__asm__ volatile("yield");}
static uint64_t translate(uint64_t a,int write){
    uint64_t el,par;__asm__ volatile("mrs %0,CurrentEL":"=r"(el));
    if(el==4){if(write)__asm__ volatile("at s1e1w,%0"::"r"(a):"memory");else __asm__ volatile("at s1e1r,%0"::"r"(a):"memory");}
    else if(el==8){if(write)__asm__ volatile("at s1e2w,%0"::"r"(a):"memory");else __asm__ volatile("at s1e2r,%0"::"r"(a):"memory");}
    else return 1;
    __asm__ volatile("isb; mrs %0,par_el1":"=r"(par));return par;
}
static int flat(uint64_t a,int write){
    const uint64_t mask=UINT64_C(0x0000fffffffff000);uint64_t v=translate(a,write);
    return !(v&1u)&&(v&mask)==(a&mask);
}
static int span(uint64_t a,size_t n,int wr){
    if(!a||!n||a>UINT64_MAX-(n-1u))return 0;
    for(uint64_t pg=a&~UINT64_C(4095),last=(a+n-1u)&~UINT64_C(4095);;pg+=4096){if(!flat(pg,wr))return 0;if(pg==last)return 1;}
}
static void textout(const char *msg){
    if(!post&&sys&&sys->out){u16 b[128];unsigned i=0;for(;msg[i]&&i<124;i++)b[i]=(unsigned char)msg[i];b[i++]='\r';b[i++]='\n';b[i]=0;sys->out->puts(sys->out,b);}
    if(uart){volatile u32*u=(volatile u32*)(uintptr_t)uart;
       const char *s=msg;for(unsigned n=0;;n++){char c=*s?*s++:(n? '\n':'\r');/* newline added below */(void)n;
           if(!c)break;unsigned k=0;while((u[6]&32u)&&k<10000)k++;if(k<10000)u[0]=(unsigned char)c;
           if(!*s){unsigned j=0;while((u[6]&32)&&j++<10000){}u[0]='\r';j=0;while((u[6]&32)&&j++<10000){}u[0]='\n';break;}
       }}
    if(post&&screen.base){
       volatile u32 *pixels=(volatile u32*)(uintptr_t)screen.base;
       u32 color=fb_pixel(&screen,0xe4f6ed),bg=fb_pixel(&screen,0x102124);
       for(const char*s=msg;*s;s++){
           unsigned c=(uint8_t)*s;if(c>='a'&&c<='z')c-=32;if(c<32||c>126)c='?';
           if(xpix+12>screen.w){xpix=8;ypix+=16;}if(ypix+16>screen.h)ypix=8;
           for(unsigned yy=0;yy<16;yy++)for(unsigned xx=0;xx<12;xx++){
               int on=yy<14&&xx<10&&(font[c-32][yy/2]&(1u<<(4-xx/2)));
               pixels[(ypix+yy)*screen.pitch+xpix+xx]=on?color:bg;
           }
           xpix+=12;
       }
       xpix=8;ypix+=16;barrier(0);
    }
}
static void note(const char *s,uint64_t v){char b[110];unsigned n=0;while(s[n]&&n<85){b[n]=s[n];n++;}
    for(unsigned i=16;i;i--)b[n++]="0123456789ABCDEF"[(v>>((i-1)*4))&15u];b[n]=0;textout(b);}
static void halt(const char *s){textout(s);for(;;)__asm__ volatile("wfe");}
static void clear_display(void){if(!screen.base)return;volatile u32 *d=(volatile u32*)(uintptr_t)screen.base;u32 col=fb_pixel(&screen,0x102124);
    for(u32 y=0;y<screen.h;y++)for(u32 x=0;x<screen.w;x++)d[y*screen.pitch+x]=col;barrier(0);}
typedef struct {guid id;const uint8_t *ptr;} config;
static int iort_safe(const uint8_t *t,size_t len){
    if(len<48)return 0;uint32_t n=le32(t+36),off=le32(t+40);if(n>512||off<48||off>len)return 0;
    for(unsigned k=0;k<n;k++){if(off>len||len-off<16)return 0;unsigned size=(unsigned)t[off+1]|(unsigned)t[off+2]<<8;
       /* ITS group / named component / PCI root complex only, never SMMU. */
       if(t[off]>2||size<16||size>len-off)return 0;off+=size;}
    return 1;
}
static size_t read_acpi(void){
    static const guid acpi={0x8868e871,0xe4f1,0x11d3,{0xbc,0x22,0x00,0x80,0xc7,0x3c,0x88,0x81}};
    config*c=sys->table;const uint8_t*r=0;
    for(usize i=0;i<sys->tables;i++)if(eq(&c[i].id,&acpi,sizeof(guid)))r=c[i].ptr;
    if(!r||!eq(r,"RSD PTR ",8)||!sum(r,20)||r[15]<2||le32(r+20)!=36||!sum(r,36))halt("STOP: ACPI 2 RSDP unavailable");
    const uint8_t*x=(const uint8_t*)(uintptr_t)le64(r+24);
    if(!x||!eq(x,"XSDT",4))halt("STOP: no XSDT");
    uint32_t n=le32(x+4);if(n<36||n>65536||(n-36)%8||!sum(x,n))halt("STOP: invalid ACPI XSDT");
    qemu=eq(x+10,"BOCHS",5)||eq(x+10,"QEMU",4);vmw=eq(x+10,"VMW",3)||textcontains(sys->vendor,"VMware");
    if(!qemu&&!vmw)halt("STOP: not identified as VMware or QEMU; no device access");
    size_t nr=0;
    for(unsigned off=36;off<n;off+=8){
       const uint8_t*t=(const uint8_t*)(uintptr_t)le64(x+off);if(!t)continue;
       if(eq(t,"DMAR",4)||eq(t,"IVRS",4)||eq(t,"VIOT",4))halt("STOP: DMA remapping advertised");
       if(!eq(t,"IORT",4)&&!eq(t,"SPCR",4)&&!eq(t,"MCFG",4))continue;
       uint32_t len=le32(t+4);if(len<36||len>262144||!sum(t,len))halt("STOP: bad ACPI platform table");
       if(eq(t,"IORT",4)&&!iort_safe(t,len))halt("STOP: IORT SMMU or unknown translation");
       if(eq(t,"SPCR",4)&&len>=64&&t[36]==3&&t[40]==0&&t[42]==0){
           uint64_t a=le64(t+44);if(a&&!(a&3u)&&span(a,32,1))uart=a;
       }
       if(eq(t,"MCFG",4)&&ah_mcfg(t,len,windows,16,&nr)!=AH_OK)halt("STOP: invalid MCFG");
    }
    return nr;
}
/* Minimal published UEFI PCI I/O protocol ABI. This binding is used BEFORE
   ExitBootServices only, never for the subsequent SATA CD reads. */
typedef struct pio pio;
typedef status (*memio)(pio*,u32,u8,u64,usize,void*);
typedef status (*cfgio)(pio*,u32,u32,usize,void*);
struct pio { void *poll_mem,*poll_io;memio mr,mw,ir,iw;cfgio cr,cw;void*copy;
    status (*map)(pio*,u32,void*,usize*,u64*,void**);status (*unmap)(pio*,void*);
    status (*allocate)(pio*,u32,u32,usize,void**,u64);void*freebuf,*flush;
    status (*location)(pio*,usize*,usize*,usize*,usize*);void *attr;
    status (*getbar)(pio*,u8,u64*,void**);void *setbar;u64 romsize;void*rom;
};
_Static_assert(OFF(pio,cr)==48&&OFF(pio,map)==72&&OFF(pio,location)==112&&OFF(pio,getbar)==128,"PCI I/O ABI");
static void prep_pci(size_t nr){
    static const guid pci={0x4cf5b200,0x68b8,0x4ca5,{0x9e,0xec,0xb2,0x3e,0x3f,0x50,0x02,0x9a}};
    typedef status (*gethandles)(u32,const guid*,void*,usize*,handle**);
    gethandles handles=(gethandles)sys->bs->locate_buffer;usize count=0;handle *v=0;pio *chosen=0;
    if(EFI_ERROR(handles(2,&pci,0,&count,&v))||count>4096)halt("STOP: no UEFI PCI I/O");
    u32 devid=0;u16 command=0;
    for(usize n=0;n<count;n++){pio *io=0;u32 id=0,cl=0;
       if(EFI_ERROR(sys->bs->handle_protocol(v[n],&pci,(void**)&io))||!io)continue;
       if(EFI_ERROR(io->cr(io,2,0,1,&id))||EFI_ERROR(io->cr(io,2,8,1,&cl))||cl>>8!=0x010601u)continue;
       /* No controllers assigned through PCI passthrough: accept only the two
          virtual IDs used by the fixtures (VMware 07e0, QEMU ICH9 2922). */
       if(!((qemu&&id==0x29228086u)||(vmw&&id==0x07e015adu)))continue;
       if(chosen)halt("STOP: multiple virtual SATA controllers");chosen=io;devid=id;
    }
    sys->bs->free(v);
    if(!chosen)halt("STOP: no supported virtual SATA controller");
    note("PCI SATA ID ",devid);
    usize seg=0,bus=0,slot=0,fun=0;
    if(EFI_ERROR(chosen->location(chosen,&seg,&bus,&slot,&fun))||bus>255||slot>31||fun>7)halt("STOP: invalid BDF");
    for(size_t i=0;i<nr;i++)if(windows[i].segment==seg&&bus>=windows[i].first_bus&&bus<=windows[i].last_bus){
       cfg_addr=windows[i].base+(bus<<20)+(slot<<15)+(fun<<12);break;}
    if(EFI_ERROR(chosen->cr(chosen,1,4,1,&command)))halt("STOP: PCI command unavailable");
    if(cfg_addr&&(!span(cfg_addr,8,1)||*(volatile u32*)(uintptr_t)cfg_addr!=devid))halt("STOP: ECAM mapping not verified");
    if((command&6)!=6&&!cfg_addr)halt("STOP: cannot enable native PCI memory/bus mastering");
    void*res=0;u64 supports=0;if(EFI_ERROR(chosen->getbar(chosen,5,&supports,&res))||!res)halt("STOP: BAR5 host aperture unavailable");
    const uint8_t*d=res;
    if(d[0]!=0x8a||d[1]!=43||d[2]!=0||d[3]!=0)halt("STOP: unrecognized BAR5 descriptor");
    abar=le64(d+14);uint64_t sz=le64(d+38);sys->bs->free(res);
    if(!abar||(abar&3u)||sz<0x180||sz>0x100000||!span(abar,(size_t)sz,1))halt("STOP: BAR5 is not a mapped linear aperture");
    abar_bytes=(uint32_t)sz;note("BAR5 CPU ADDRESS ",abar);
    const usize pages=(sizeof(*dma)+4095)/4096;
    if(EFI_ERROR(chosen->allocate(chosen,0,4,pages,(void**)&dma,0))||!dma||((uintptr_t)dma&4095u))halt("STOP: cannot allocate PCI common buffer");
    usize bytes=pages*4096;u64 baddr=0;void*mapping=0;
    if(EFI_ERROR(chosen->map(chosen,2,dma,&bytes,&baddr,&mapping)))halt("STOP: cannot map PCI common buffer");
    if(bytes<sizeof(*dma)||baddr!=(uintptr_t)dma||!span((uintptr_t)dma,sizeof(*dma),1))halt("STOP: nonidentity DMA not supported");
    /* No firmware mapping retained across ExitBootServices. A configured
       IOMMU was ruled out via this fixture's virtual platform + ACPI. */
    if(EFI_ERROR(chosen->unmap(chosen,mapping)))halt("STOP: PCI unmap failed");
    dbus=baddr;note("FLAT PCI DMA ADDRESS ",dbus);
    uint64_t ctr;__asm__ volatile("mrs %0,ctr_el0":"=r"(ctr));line_size=4u<<((ctr>>16)&15);
    if(line_size>128||line_size<16)halt("STOP: unsupported D cache line");
}
static uint32_t rr(void*c,uint32_t o){(void)c;return *(volatile uint32_t*)(uintptr_t)(abar+o);}
static void ww(void*c,uint32_t o,uint32_t v){(void)c;*(volatile uint32_t*)(uintptr_t)(abar+o)=v;}
static void syncdev(void*c,void*p,size_t n,enum ah_dir d){(void)c;uintptr_t a=(uintptr_t)p&~(uintptr_t)(line_size-1u),end=(uintptr_t)p+n;
    for(;a<end;a+=line_size){
       if(d==AH_TO_DEVICE)__asm__ volatile("dc cvac,%0"::"r"(a):"memory");
       else __asm__ volatile("dc civac,%0"::"r"(a):"memory");
    }barrier(0);
}
static void synccpu(void*c,void*p,size_t n,enum ah_dir d){(void)c;(void)d;uintptr_t a=(uintptr_t)p&~(uintptr_t)(line_size-1u),end=(uintptr_t)p+n;
    for(;a<end;a+=line_size)__asm__ volatile("dc ivac,%0"::"r"(a):"memory");barrier(0);
}
static void ebs(handle img){for(unsigned n=0;n<4;n++){usize bytes=sizeof mapbuf,key=0,sz=0;u32 v=0;
    if(EFI_ERROR(sys->bs->get_map(&bytes,mapbuf,&key,&sz,&v)))halt("STOP: GetMemoryMap failed");
    if(!EFI_ERROR(sys->bs->exit_bs(img,key))){__asm__ volatile("msr daifset,#15":::"memory");post=1;return;}}
    halt("STOP: ExitBootServices failed");
}
static int sector(void*p,uint32_t lba,uint8_t out[ISO_BLOCK]){return ah_read_cd(p,lba,1,out,ISO_BLOCK)!=AH_OK;}
static void result(enum ah_result r,const char*s){if(r!=AH_OK){textout(s);halt(ah_str(r));}}
status efi_main(handle img,system_table *st){
    sys=st;/* disable the firmware watchdog even for a visible preflight STOP */
    if(st->bs->watchdog)st->bs->watchdog(0,0,0,0);
    textout("inh Desk: standalone SATA optical-only probe");
    const guid gopid={0x9042a9de,0x23dc,0x4a38,{0x96,0xfb,0x7a,0xde,0xd0,0x80,0x51,0x6a}};
    gop*g=0;if(!EFI_ERROR(st->bs->locate(&gopid,0,(void**)&g))&&g&&fb_init(&screen,g->mode)){
       if(screen.w<260||screen.h<160||screen.size>UINT64_C(268435456)||!span(screen.base,(size_t)((u64)screen.h*screen.pitch*4),1))screen.base=0;
    }
    size_t nr=read_acpi();if(!screen.base&&!uart)halt("STOP: cannot display native result");
    prep_pci(nr);ebs(img);clear_display();textout("AHCI POST EXIT BOOT SERVICES");
    textout("SATA CD ONLY: HDD commands disabled");
    if(cfg_addr){volatile u16*c=(volatile u16*)(uintptr_t)(cfg_addr+4);if((*c&6u)!=6u)*c=(u16)(*c|6u);barrier(0);if((*c&6u)!=6u)halt("STOP: PCI bus master not enabled");}
    struct ah_ops ops={0,rr,ww,syncdev,synccpu,barrier,pausecpu,abar_bytes,1000000};
    result(ah_init(&host,&ops),"HBA initialization failed");note("HBA VERSION ",host.version);note("IMPLEMENTED PORTS ",host.pi);
    unsigned tested=0;
    for(unsigned i=0;i<32;i++){if(!ah_port_present(&host,i))continue;
       if(ah_port_kind(&host,i)==AH_DISK)continue;
       result(ah_open(&port,&host,i,dma,dbus,sizeof(*dma)),"SATA port startup failed");
       if(port.kind!=AH_CD){result(ah_close(&port),"port close failed");continue;}
       result(ah_identify(&port),"ATAPI identify/capacity failed");
       note("SATA CD SECTORS ",port.sectors);int rc=iso_ne_probe(sector,&port,(uint32_t)port.sectors);
       if(rc){note("ISO LAUNCHER TEST STAGE ",(uint64_t)rc);halt("FAIL: /APPS/PROBE.EXE");}
       result(ah_close(&port),"ATAPI quiesce failed");tested++;break;
    }
    if(!tested)halt("STOP: no active SATA CD");
    textout("SATA CD -> ISO9660 -> /APPS/PROBE.EXE PASS");
    textout("GetVersion PASS; 6 x86 instructions; exit 0");
    halt("AHCI OPTICAL GUEST PASS");return 0;
}
