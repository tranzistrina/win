/* QEMU virt ONLY: PL011, coherent, untranslated PCI DMA and a trusted EDK2
   firmware. Not a generic firmware probe. This does not start the desktop. */
#include "efi.h"
#include "../pci_ahci.h"
#ifdef AH_LAUNCHER_TEST
#include "iso9660.h"
int iso_ne_probe(iso_sector_reader,void *,uint32_t);
static int sector(void *p,uint32_t lba,uint8_t out[ISO_BLOCK]){return ah_read_cd(p,lba,1,out,ISO_BLOCK)!=AH_OK;}
#endif
static struct ah_dma memory;static struct ah_port port;
static unsigned char blk[4096];
_Alignas(16) static unsigned char map[131072];
static struct ah_ecam regs[16];
static struct ah_hba host;
static uint64_t abar,cfgdev;
void *memset(void *d,int c,size_t n){unsigned char *p=d;while(n--)*p++=(unsigned char)c;return d;}
void *memcpy(void *d,const void *s,size_t n){unsigned char *p=d;const unsigned char*q=s;while(n--)*p++=*q++;return d;}
static void ser(const char *s){
    volatile uint32_t *u=(volatile uint32_t *)(uintptr_t)0x09000000;
    while(*s){for(unsigned n=0;n<100000u && (u[6]&32u);n++){} *u=(unsigned char)*s++;}
}
static void hex(uint64_t a){char h[17];h[16]=0;
    for(unsigned i=16;i;i--){h[i-1]="0123456789ABCDEF"[a&15u];a>>=4;}ser(h);}
static void logn(const char *s,uint64_t a){ser(s);hex(a);ser("\r\n");}
static void stopguest(void){for(;;)__asm__ volatile("wfe");}
static void bad(const char *s){ser("AHCI FAIL ");ser(s);ser("\r\n");stopguest();}
static void ok(enum ah_result r,const char *s){
    if(r!=AH_OK){ser("AHCI status=");ser(ah_str(r));ser(" stage=");ser(s);ser("\r\n");bad(s);}
}
static uint32_t u32le(const uint8_t*p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static uint64_t u64le(const uint8_t*p){return u32le(p)|(uint64_t)u32le(p+4)<<32;}
static int eq(const void *x,const void *y,size_t n){const uint8_t*a=x,*b=y;while(n--)if(*a++!=*b++)return 0;return 1;}
static int checksum(const uint8_t *x,size_t n){uint8_t s=0;while(n--)s=(uint8_t)(s+*x++);return !s;}
typedef struct {guid g;uint8_t *data;} config;
static size_t read_mcfg(system_table *st){
    static const guid acpi20={0x8868e871,0xe4f1,0x11d3,{0xbc,0x22,0x00,0x80,0xc7,0x3c,0x88,0x81}};
    config *table=st->table;uint8_t *r=0;
    for(usize i=0;i<st->tables;i++)if(eq(&table[i].g,&acpi20,sizeof(guid)))r=table[i].data;
    if(!r||!eq(r,"RSD PTR ",8)||!checksum(r,20)||r[15]<2||u32le(r+20)!=36||!checksum(r,36))bad("ACPI RSDP");
    const uint8_t *xs=(const uint8_t*)(uintptr_t)u64le(r+24);if(!xs)bad("no XSDT");
    uint32_t n=u32le(xs+4);if(!eq(xs,"XSDT",4)||n<36||n>65536||(n-36)%8||!checksum(xs,n))bad("ACPI XSDT");
    for(size_t i=36;i<n;i+=8){
       uint8_t *t=(uint8_t*)(uintptr_t)u64le(xs+i);if(!t||!eq(t,"MCFG",4))continue;
       n=u32le(t+4);size_t count=0;if(n>8192)bad("MCFG too large");ok(ah_mcfg(t,n,regs,16,&count),"MCFG");return count;
    }
    bad("missing MCFG");return 0;
}
static int cfg(void*c,uint64_t a,uint32_t*v){(void)c;*v=*(volatile uint32_t*)(uintptr_t)a;return 0;}
static int found(void*c,const struct ah_pci *d){const struct ah_ecam*r=c;
    if(d->vendor!=0x8086||d->device!=0x2922)return 0; /* our assigned test HBA only */
    abar=d->bar5;cfgdev=r->base+((uint64_t)d->bus<<20)+((uint64_t)d->slot<<15)+((uint64_t)d->function<<12);
    logn("PCI ICH9 AHCI BAR5=",abar);logn("PCI command MEM+BME before EBS=",d->enabled);return 1;
}
static uint32_t rr(void *c,uint32_t o){(void)c;return *(volatile uint32_t*)(uintptr_t)(abar+o);}
static void ww(void*c,uint32_t o,uint32_t v){(void)c;*(volatile uint32_t*)(uintptr_t)(abar+o)=v;}
static void sync_coherent(void*c,void*p,size_t n,enum ah_dir d){(void)c;(void)p;(void)n;(void)d;}
static void barrier(void*c){(void)c;__asm__ volatile("dsb sy":::"memory");}
static void pause_cpu(void*c){(void)c;__asm__ volatile("yield");}
static void leave_firmware(handle img,system_table *st){
    boot*b=st->bs;for(unsigned i=0;i<4;i++){usize len=sizeof(map),key=0,desc=0;u32 ver=0;
        if(EFI_ERROR(b->get_map(&len,map,&key,&desc,&ver)))bad("GetMemoryMap");
        if(!EFI_ERROR(b->exit_bs(img,key))){__asm__ volatile("msr daifset,#15":::"memory");return;}}
    bad("ExitBootServices");
}
static unsigned char diskbyte(uint64_t off){return (unsigned char)((off*13u+(off>>9)*7u+0x29u)&255u);}
static unsigned char filebyte(unsigned off){return (unsigned char)((off*19u+(off>>8)*7u+0x73u)&255u);}
static void disk_test(void){
    if(port.sector_bytes!=512||port.sectors!=8192)bad("test disk geometry");
    ok(ah_read_disk(&port,17,8,blk,sizeof blk),"READ DMA EXT 8 sectors");
    for(unsigned n=0;n<4096;n++)if(blk[n]!=diskbyte((uint64_t)17*512+n))bad("disk 8-sector bytes");
    ok(ah_read_disk(&port,8191,1,blk,sizeof blk),"last disk sector");
    for(unsigned n=0;n<512;n++)if(blk[n]!=diskbyte((uint64_t)8191*512+n))bad("disk last-sector bytes");
    if(ah_read_disk(&port,8192,1,blk,sizeof blk)!=AH_RANGE)bad("OOB read accepted");
    ser("ATA IDENTIFY + READ DMA EXT 4096+512 exact bytes + OOB PASS\r\n");
}
static void cd_test(void){
    ok(ah_read_cd(&port,16,1,blk,sizeof blk),"ATAPI PVD");
    if(blk[0]!=1||!eq(blk+1,"CD001",5)||blk[6]!=1)bad("PVD bytes");
    uint32_t root=u32le(blk+158);ok(ah_read_cd(&port,root,1,blk,sizeof blk),"ATAPI root directory");
    const char name[]="PROBE.BIN;1";unsigned off=0;uint32_t lba=0;
    while(off<2048&&blk[off]){
        unsigned len=blk[off];if(len<34||len>2048-off||blk[off+32]>len-33)bad("directory record");
        if(blk[off+32]==sizeof(name)-1&&eq(blk+off+33,name,sizeof(name)-1)){
            if(u32le(blk+off+10)!=4096)bad("fixture size");lba=u32le(blk+off+2);break;}
        off+=len;
    }
    if(!lba)bad("fixture missing");
    ok(ah_read_cd(&port,lba,2,blk,sizeof blk),"ATAPI 2 sectors");
    for(unsigned n=0;n<4096;n++)if(blk[n]!=filebyte(n))bad("ATAPI file bytes");
#ifdef AH_LAUNCHER_TEST
    int step=iso_ne_probe(sector,&port,(uint32_t)port.sectors);
    if(step){logn("ISO launcher stage=",step);bad("ISO launcher");}
    ser("AHCI ATAPI -> ISO9660 -> LAUNCH /APPS/PROBE.EXE PASS GetVersion, 6 x86 instructions, exit 0\r\n");
#endif
    logn("ATAPI ISO fixture file LBA=",lba);
    ser("ATAPI IDENTIFY PACKET + READ CAPACITY + READ10 + ISO file 4096 exact bytes PASS\r\n");
}
status efi_main(handle img,system_table *st){
    ser("AHCI PROBE UEFI optical boot begin\r\n");
    size_t nr=read_mcfg(st);for(size_t i=0;i<nr&&!abar;i++)ok(ah_pci_scan(regs+i,cfg,found,regs+i),"ECAM");
    if(!abar)bad("test controller BAR missing");leave_firmware(img,st);
    ser("AHCI POST EXIT BOOT SERVICES\r\n");
    /* W1C PCI status is in the upper half: write only the 16-bit Command field.
       Known standalone device in QEMU; never performed by the generic library. */
    volatile uint16_t *pc=(volatile uint16_t*)(uintptr_t)(cfgdev+4);*pc=(uint16_t)(*pc|6);barrier(0);
    if((*pc&6)!=6)bad("PCI BME");
    /* A test-only HBA with no AHCI firmware driver may need AE for enumeration.
       Without firmware issuing the ATA reset the signature can initially be
       absent; this fixture intentionally requires firmware-initialized ports. */
    struct ah_ops ops={0,rr,ww,sync_coherent,sync_coherent,barrier,pause_cpu,4096,1000000};
    logn("QEMU GHC=",rr(0,4));logn("QEMU SIG0=",rr(0,0x124));logn("QEMU SIG1=",rr(0,0x1a4));
    ok(ah_init(&host,&ops),"HBA");unsigned disk=0,cd=0;
    for(unsigned i=0;i<32;i++){
        if(!ah_port_present(&host,i))continue;
        ok(ah_open(&port,&host,i,&memory,(uint64_t)(uintptr_t)&memory,sizeof memory),"open port");
        ok(ah_identify(&port),"identify");logn("capacity in logical sectors=",port.sectors);
        if(port.kind==AH_DISK){disk_test();disk++;}else if(port.kind==AH_CD){cd_test();cd++;}
        ok(ah_close(&port),"stop/drain");
    }
    if(disk!=1||cd!=1)bad("expected one disk and one CD");
    ser("AHCI OPTICAL GUEST PASS\r\n");stopguest();return 0;
}
