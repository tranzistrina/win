/* QEMU virt integration fixture only, not a platform driver. Identity mapped,
   single core, MMU/caches off; split virtqueue, one outstanding read, polled.
   Requires a read-only modern virtio-blk device. No write code path. */
#include "probe.h"
#include "a64_runtime.h"
#define QSZ 8u
static volatile uint32_t *mmio;
typedef struct { uint64_t addr; uint32_t len; uint16_t flags,next; } desc;
typedef struct { uint16_t flags,idx,ring[QSZ]; } avail;
typedef struct { uint32_t id,len; } element;
typedef struct { uint16_t flags,idx; element ring[QSZ]; } used;
static _Alignas(16) volatile desc descriptors[QSZ];
static _Alignas(2) volatile avail av;
static _Alignas(4) volatile used us;
static _Alignas(16) volatile struct {uint32_t type,reserved; uint64_t sector;} req;
static _Alignas(16) volatile uint8_t bounce[ISO_BLOCK],status;
static uint16_t sequence;
static uint32_t count,reads;
static void barrier(void) { __asm__ volatile("dmb sy":::"memory"); }
static void wr(unsigned off,uint32_t x){ mmio[off/4]=x; barrier(); }
static uint32_t rd(unsigned off){ uint32_t x=mmio[off/4]; barrier(); return x; }
static void address(unsigned reg,const volatile void *ptr){
    uint64_t p=(uint64_t)(uintptr_t)ptr;
    wr(reg,(uint32_t)p); wr(reg+4,(uint32_t)(p>>32));
}
static int init(void){
    for(unsigned i=0;i<32;++i){
        mmio=(volatile uint32_t*)(uintptr_t)(0x0a000000u+0x200u*i);
        if(rd(0)==0x74726976u && rd(4)==2 && rd(8)==2) goto found;
    }
    return 0;
found:
    wr(0x70,0);
    for(unsigned i=0;rd(0x70)!=0;++i) if(i>=100000) return 0;
    wr(0x70,1); wr(0x70,3);
    wr(0x14,0); if(!(rd(0x10)&(1u<<5))) return 0; /* read-only medium required */
    wr(0x14,1); if(!(rd(0x10)&1)) return 0;          /* VERSION_1 */
    wr(0x24,0); wr(0x20,1u<<5);
    wr(0x24,1); wr(0x20,1);
    wr(0x70,11); if(!(rd(0x70)&8)) return 0;
    wr(0x30,0); if(rd(0x44) || rd(0x34)<QSZ) return 0;
    wr(0x38,QSZ); address(0x80,&descriptors); address(0x90,&av); address(0xa0,&us);
    wr(0x44,1); wr(0x70,15);
    /* QEMU test disk size is immutable through this run. */
    uint32_t lo=rd(0x100), hi=rd(0x104);
    uint64_t n=((uint64_t)hi<<32)|lo;
    if(n%4 || n/4>UINT32_MAX || n/4<18) return 0;
    count=(uint32_t)(n/4);
    return 1;
}
static void setdesc(unsigned i,const volatile void *a,uint32_t len,uint16_t flags,uint16_t next){
    descriptors[i].addr=(uintptr_t)a; descriptors[i].len=len;
    descriptors[i].flags=flags; descriptors[i].next=next;
}
static int sector(void *ctx,uint32_t lba,uint8_t out[ISO_BLOCK]){
    (void)ctx;
    if(lba>=count) return 1;
    req.type=0; req.reserved=0; req.sector=(uint64_t)lba*4u;
    status=0xff;
    setdesc(0,&req,16,1,1);      /* device reads request */
    setdesc(1,bounce,ISO_BLOCK,3,2); /* device writes data */
    setdesc(2,&status,1,2,0);     /* device writes final status */
    av.ring[sequence%QSZ]=0; barrier();
    av.idx=(uint16_t)(sequence+1); barrier(); wr(0x50,0);
    for(unsigned i=0;us.idx==sequence;++i) if(i>=50000000u) return 1;
    barrier();
    if(us.idx!=(uint16_t)(sequence+1) || us.ring[sequence%QSZ].id ||
       us.ring[sequence%QSZ].len!=ISO_BLOCK+1 || status) return 1;
    ++sequence;
    for(size_t i=0;i<ISO_BLOCK;++i) out[i]=bounce[i];
    ++reads; return 0;
}
int main(void){
    if(!init()) probe_fail("read-only modern virtio-blk not available");
    probe_log("Native AArch64: polling QEMU virtio-blk, attached ISO read-only\n");
    int step=iso_ne_probe(sector,NULL,count);
    if(step) { char s[]="ISO -> NE step 0"; s[15]=(char)('0'+step); probe_fail(s); }
    if(reads<7) probe_fail("missing external disk reads");
    probe_log("ISO-NE-ARM64 PASS: external ISO -> APPS\\PROBE.EXE -> KERNEL.GetVersion -> exit 0; 6 guest instructions\n");
    return 0;
}
