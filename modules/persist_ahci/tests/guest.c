/* Disposable QEMU virt integration fixture; its hardcoded PCI aperture is NOT
   used in production. No HDD except newly generated 1 MiB marked test image. */
#include "common.h"
#include "persist_ahci.h"
static pah_session session;
static struct pah_dma dma;
#define ECAM UINT64_C(0x3f010000)
#define MMIO UINT64_C(0x10000000)
static void sh(uint64_t op,const void *arg){
    register uint64_t x0 __asm__("x0")=op; register const void*x1 __asm__("x1")=arg;
    __asm__ volatile("hlt #0xf000":"+r"(x0),"+r"(x1)::"memory");
}
static void log(const char*s){sh(4,s);}
static void nlog(unsigned n){char b[12];unsigned i=11;b[i]=0;do{b[--i]=(char)('0'+n%10);n/=10;}while(n);log(b+i);}
_Noreturn void done(unsigned code){
    log("RESULT EXIT ");nlog(code);log("\n");
    for(;;)__asm__ volatile("wfe");
}
static uint32_t cfg(void*c,uint32_t off){(void)c;return *(volatile uint32_t*)(uintptr_t)(ECAM+off);}
static uint32_t rr(void*c,uint32_t off){(void)c;return *(volatile uint32_t*)(uintptr_t)(MMIO+off);}
static void ww(void*c,uint32_t off,uint32_t v){(void)c;*(volatile uint32_t*)(uintptr_t)(MMIO+off)=v;}
static void sync(void*c,void*p,size_t n,enum pah_dir d){(void)c;(void)p;(void)n;(void)d;}
static void barrier(void*c){(void)c;__asm__ volatile("dsb sy":::"memory");}
static void relax(void*c){(void)c;__asm__ volatile("yield");}
int main(void){
    log("SATA PERSIST PROBE bare-metal aarch64\n");
    if(cfg(0,0)!=0x29228086u||(cfg(0,8)>>8)!=0x010601u){log("PCI ID mismatch\n");done(1);}
    /* Test-only, private QEMU pci function slot 2, MMIO window reserved for it.
       BAR5 assigned only when zero, safe in this emulator with no other PCI endpoint. */
    volatile uint32_t *bar=(volatile uint32_t*)(uintptr_t)(ECAM+0x24);
    if(*bar!=0){log("Unexpected assigned BAR\n");done(2);}
    *bar=MMIO;
    volatile uint16_t *pc=(volatile uint16_t*)(uintptr_t)(ECAM+4);
    *pc=(uint16_t)(*pc|6);barrier(0);
    if((*pc&6)!=6||*bar!=MMIO){log("BAR assignment failed\n");done(3);}
    struct pah_ops io={0,rr,ww,sync,sync,barrier,relax,4096,10000000};
    pah_policy policy={.cfgctx=0,.cfg32=cfg,.qemu_virtual=1,.dedicated=1,.allow_write=(MODE!=2),.expected_port=0};
    persist_device dev;
    enum pah_result r=pah_open(&session,&policy,&io,0,&dma,(uintptr_t)&dma,sizeof dma,test_id,&dev);
    if(r!=PAH_OK){
        log("OPEN REJECT STATUS ");nlog(r);log(" WRITES ");nlog(session.writes);log(" FLUSHES ");nlog(session.flushes);log("\n");
        if(pah_close(&session)!=PAH_OK)done(4);
        if((MODE==2&&r==PAH_READ_ONLY)||(MODE==3&&r==PAH_MARKER)||(MODE==4&&r==PAH_IDENTITY))done(0);
        done(5);
    }
    if(MODE==5||MODE==6){
        uint8_t bytes[512]={0};uint64_t bad=MODE==5?0:515;
        if(!dev.write(dev.ctx,bad,bytes)||!session.blocked||session.writes||!dev.flush(dev.ctx))done(10);
        if(pah_close(&session)!=PAH_OK)done(11);
        log("BOUNDARY GUARD PASS; NO MUTATING COMMANDS\n");done(0);
    }
    if(MODE==7){
        uint8_t bytes[512]={0};
        if(!dev.write(dev.ctx,258,bytes)||!session.blocked||session.writes||!dev.flush(dev.ctx))done(12);
        /* AHCI command error can leave CI raised. Close attempts quiesce;
           if CI stays set, DMA remains reserved until this fixture halts. */
        enum pah_result c=pah_close(&session);
        if(c!=PAH_OK&&c!=PAH_HW)done(13);
        log("INJECTED WRITE IO FAILURE BLOCKED HANDLE PASS\n");done(0);
    }
    if(MODE>=2){log("unexpected marked disk acceptance for negative boot\n");done(6);}
    uint64_t gen=0;int t=fat_transaction(&dev,MODE,&gen);
    if(t){log("FAT TRANSACTION FAIL ");nlog((unsigned)t);log("\n");done(7);}
    log("FAT TRANSACTION PASS GEN ");nlog((unsigned)gen);log(" WRITES ");nlog(session.writes);log(" FLUSHES ");nlog(session.flushes);log("\n");
    if((MODE==0&&(gen!=2||session.writes!=258||session.flushes!=3))||(MODE==1&&(gen!=2||session.writes||session.flushes)))done(8);
    if(pah_close(&session)!=PAH_OK)done(9);
    log("SATA PERSIST GUEST PASS\n");done(0);
}
