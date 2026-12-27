/* M4 QEMU-only explicitly provisioned dedicated SATA persistence controller. */
#include "m4_sata_persist.h"
#include "pci_ahci.h"
#include "guest.h"

#ifdef M4_QEMU_PERSIST_TEST
#include "persist_ahci.h"
static pah_session session;static struct ah_ecam windows[16];
static struct pah_dma *dma;static uint64_t dbus,abar,cfg_addr;
static uint32_t abar_bytes,line_size;static int qemu,vmw,prepared;
static system_table *sys;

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
typedef struct {guid id;const uint8_t *ptr;} config;
static int iort_safe(const uint8_t *t,size_t len){
    if(len<48)return 0;uint32_t n=le32(t+36),off=le32(t+40);if(n>512||off<48||off>len)return 0;
    for(unsigned k=0;k<n;k++){if(off>len||len-off<16)return 0;unsigned size=(unsigned)t[off+1]|(unsigned)t[off+2]<<8;
       /* ITS group / named component / PCI root complex only, never SMMU. */
       if(t[off]>2||size<16||size>len-off)return 0;off+=size;}
    return 1;
}
static unsigned sata_stage;
extern void m3_usb_progress(const char*,uint32_t);
unsigned m4_sata_persist_stage(void){return sata_stage;}
static void ss(unsigned n){sata_stage=n;m3_usb_progress("PERSIST PREP STAGE",n);}
static size_t read_acpi(void){
 ss(101);
    static const guid acpi={0x8868e871,0xe4f1,0x11d3,{0xbc,0x22,0x00,0x80,0xc7,0x3c,0x88,0x81}};
    config*c=sys->table;const uint8_t*r=0;
    if(!c||sys->tables>2048||!span((uintptr_t)c,sys->tables*sizeof(*c),0))return 0;
    for(usize i=0;i<sys->tables;i++)if(eq(&c[i].id,&acpi,sizeof(guid)))r=c[i].ptr;
    if(!r||!span((uintptr_t)r,36,0)||!eq(r,"RSD PTR ",8)||!sum(r,20)||r[15]<2||le32(r+20)!=36||!sum(r,36))return 0;
    ss(102);const uint8_t*x=(const uint8_t*)(uintptr_t)le64(r+24);
    if(!x||!span((uintptr_t)x,36,0)||!eq(x,"XSDT",4))return 0;
    uint32_t n=le32(x+4);if(n<36||n>65536||(n-36)%8||!span((uintptr_t)x,n,0)||!sum(x,n))return 0;
    ss(103);qemu=eq(x+10,"BOCHS",5)||eq(x+10,"QEMU",4);vmw=eq(x+10,"VMW",3)||textcontains(sys->vendor,"VMware");
    if(!qemu||vmw)return 0;
    ss(104);size_t nr=0;
    for(unsigned off=36;off<n;off+=8){
       const uint8_t*t=(const uint8_t*)(uintptr_t)le64(x+off);if(!t||!span((uintptr_t)t,36,0))return 0;
       if(eq(t,"DMAR",4)||eq(t,"IVRS",4)||eq(t,"VIOT",4))return 0;
       if(!eq(t,"IORT",4)&&!eq(t,"SPCR",4)&&!eq(t,"MCFG",4))continue;
       uint32_t len=le32(t+4);if(len<36||len>262144||!span((uintptr_t)t,len,0)||!sum(t,len))return 0;
       if(eq(t,"IORT",4)&&!iort_safe(t,len))return 0;
       if(eq(t,"MCFG",4)&&ah_mcfg(t,len,windows,16,&nr)!=AH_OK)return 0;
    }
    ss(105);return nr;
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
static int prep_pci(size_t nr){
 ss(110);
    static const guid pci={0x4cf5b200,0x68b8,0x4ca5,{0x9e,0xec,0xb2,0x3e,0x3f,0x50,0x02,0x9a}};
    typedef status (*gethandles)(u32,const guid*,void*,usize*,handle**);
    gethandles handles=(gethandles)sys->bs->locate_buffer;usize count=0;handle *v=0;pio *chosen=0;
    if(EFI_ERROR(handles(2,&pci,0,&count,&v))||count>4096)return 0;
    u32 devid=0;u16 command=0;
    for(usize n=0;n<count;n++){pio *io=0;u32 id=0,cl=0;
       if(EFI_ERROR(sys->bs->handle_protocol(v[n],&pci,(void**)&io))||!io)continue;
       if(EFI_ERROR(io->cr(io,2,0,1,&id))||EFI_ERROR(io->cr(io,2,8,1,&cl))||cl>>8!=0x010601u)continue;
       /* No controllers assigned through PCI passthrough: accept only the two
          virtual IDs used by the fixtures (VMware 07e0, QEMU ICH9 2922). */
       if(id!=0x29228086u)continue;
       usize seg0,bus0,slot0,fun0;
       if(EFI_ERROR(io->location(io,&seg0,&bus0,&slot0,&fun0))||seg0||bus0||slot0!=6||fun0)continue;
       if(chosen)return 0;chosen=io;devid=id;
    }
    sys->bs->free(v);
    ss(111);if(!chosen)return 0;
    
    usize seg=0,bus=0,slot=0,fun=0;
    ss(112);if(EFI_ERROR(chosen->location(chosen,&seg,&bus,&slot,&fun))||bus>255||slot>31||fun>7)return 0;
    for(size_t i=0;i<nr;i++)if(windows[i].segment==seg&&bus>=windows[i].first_bus&&bus<=windows[i].last_bus){
       cfg_addr=windows[i].base+(bus<<20)+(slot<<15)+(fun<<12);break;}
    ss(113);if(EFI_ERROR(chosen->cr(chosen,1,4,1,&command)))return 0;
    if(cfg_addr&&(!span(cfg_addr,4096,1)||*(volatile u32*)(uintptr_t)cfg_addr!=devid))return 0;
    if(!cfg_addr)return 0;
    ss(114);void*res=0;u64 supports=0;if(EFI_ERROR(chosen->getbar(chosen,5,&supports,&res))||!res)return 0;
    const uint8_t*d=res;
    if(d[0]!=0x8a||d[1]!=43||d[2]!=0||d[3]!=0)return 0;
    ss(115);abar=le64(d+14);uint64_t sz=le64(d+38);sys->bs->free(res);
    if(!abar||(abar&3u)||sz<0x180||sz>0x100000||!span(abar,(size_t)sz,1))return 0;
    abar_bytes=(uint32_t)sz;
    ss(116);const usize pages=(sizeof(*dma)+4095)/4096;
    if(EFI_ERROR(chosen->allocate(chosen,0,4,pages,(void**)&dma,0))||!dma||((uintptr_t)dma&4095u))return 0;
    ss(117);usize bytes=pages*4096;u64 baddr=0;void*mapping=0;
    if(EFI_ERROR(chosen->map(chosen,2,dma,&bytes,&baddr,&mapping)))return 0;
    ss(118);if(bytes<sizeof(*dma)||baddr!=(uintptr_t)dma||!span((uintptr_t)dma,pages*4096,1))return 0;
    /* No firmware mapping retained across ExitBootServices. A configured
       IOMMU was ruled out via this fixture's virtual platform + ACPI. */
    ss(119);if(EFI_ERROR(chosen->unmap(chosen,mapping)))return 0;
    ss(120);dbus=baddr;
    uint64_t ctr;__asm__ volatile("mrs %0,ctr_el0":"=r"(ctr));line_size=4u<<((ctr>>16)&15);
    if(line_size>128||line_size<16)return 0;
    return 1;
}
static uint32_t rr(void*c,uint32_t o){(void)c;return *(volatile uint32_t*)(uintptr_t)(abar+o);}
static void ww(void*c,uint32_t o,uint32_t v){(void)c;*(volatile uint32_t*)(uintptr_t)(abar+o)=v;}
static void syncdev(void*c,void*p,size_t n,enum pah_dir d){(void)c;uintptr_t a=(uintptr_t)p&~(uintptr_t)(line_size-1u),end=(uintptr_t)p+n;
    for(;a<end;a+=line_size){
       if(d==PAH_HBA_TO_DEVICE)__asm__ volatile("dc cvac,%0"::"r"(a):"memory");
       else __asm__ volatile("dc civac,%0"::"r"(a):"memory");
    }barrier(0);
}
static void synccpu(void*c,void*p,size_t n,enum pah_dir d){(void)c;(void)d;uintptr_t a=(uintptr_t)p&~(uintptr_t)(line_size-1u),end=(uintptr_t)p+n;
    for(;a<end;a+=line_size)__asm__ volatile("dc ivac,%0"::"r"(a):"memory");barrier(0);
}


static const uint8_t test_id[16]={0x39,0x33,0x24,0x38,0x2d,0xc0,0x4e,0x49,0x87,0x27,0xdf,0x53,0x12,0x3e,0xab,0xc1};
int m4_sata_persist_prepare(system_table *st){
    sys=st;if(!st||!st->bs||prepared)return 0;
    size_t nr=read_acpi();if(!nr||!prep_pci(nr))return 0;
    ss(121);prepared=1;return 1;
}
uint64_t m4_sata_persist_bar(void){return prepared?abar:0;}
uint64_t m4_sata_persist_bar_span(void){return prepared?abar_bytes:0;}
uint64_t m4_sata_persist_cfg(void){return prepared?cfg_addr:0;}
uint64_t m4_sata_persist_dma(void){return prepared?(uintptr_t)dma:0;}
uint64_t m4_sata_persist_dma_span(void){return prepared?((sizeof(*dma)+4095)/4096)*4096:0;}
static uint32_t cfg_read(void*c,uint32_t o){(void)c;return *(volatile uint32_t*)(uintptr_t)(cfg_addr+o);}
int m4_sata_persist_device(persist_device *out){
    if(!out||!prepared||!qemu||vmw||session.live||session.port.owns)return 0;
    /* Explicit QEMU test BDF 00:06.0 and port 0; never guess disk candidates.
       Optical CD and boot media must be on *different* controller. */
    if(cfg_read(0,0)!=0x29228086u||(cfg_read(0,8)>>8)!=0x010601u)return 0;
    volatile uint16_t*c=(volatile uint16_t*)(uintptr_t)(cfg_addr+4);
    if((*c&6u)!=6u)*c=(uint16_t)(*c|6u);barrier(0);
    if((*c&6u)!=6u)return 0;
    struct pah_ops ops={0,rr,ww,syncdev,synccpu,barrier,pausecpu,abar_bytes,10000000};
    pah_policy policy={.cfgctx=0,.cfg32=cfg_read,.qemu_virtual=1,.dedicated=1,.allow_write=1,.expected_port=0};
    enum pah_result e=pah_open(&session,&policy,&ops,0,dma,dbus,sizeof(*dma),test_id,out);
    m3_usb_progress("M4 PERSIST OPEN STATUS", (u32)e);
    if(e!=PAH_OK){m2_log("M4 PERSIST GUARDED OPEN REFUSED\n");return 0;}
    m2_log("M4 PERSIST GUARDED SATA DEVICE READY AFTER OWN TTBR0\n");return 1;
}
int m4_sata_persist_close(void){
    enum pah_result r=pah_close(&session);m3_usb_progress("M4 PERSIST CLOSE STATUS",(u32)r);
    return r==PAH_OK;
}
#else
unsigned m4_sata_persist_stage(void){return 0;}
int m4_sata_persist_prepare(system_table *st){(void)st;return 0;}
uint64_t m4_sata_persist_bar(void){return 0;}
uint64_t m4_sata_persist_bar_span(void){return 0;}
uint64_t m4_sata_persist_cfg(void){return 0;}
uint64_t m4_sata_persist_dma(void){return 0;}
uint64_t m4_sata_persist_dma_span(void){return 0;}
int m4_sata_persist_device(persist_device *out){(void)out;return 0;}
int m4_sata_persist_close(void){return 1;}
#endif
