/* QEMU virt integration fixture. A singled-out dedicated modern virtio-blk
   device, exact 2048 physical sectors, single outstanding request. Identity
   mapped bare metal, one CPU, no cache enable, polling, bounded wait.
   This fixture deliberately provides no generic disk enumeration/formatting. */
#include "common.h"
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
static _Alignas(16) volatile uint8_t bounce[512],statusbyte;
static uint16_t sequence;
static unsigned failed,ro,reads,writes,flushes;
static void sh(uint64_t op,const void *arg){
    register uint64_t x0 __asm__("x0")=op; register const void*x1 __asm__("x1")=arg;
    __asm__ volatile("hlt #0xf000":"+r"(x0),"+r"(x1)::"memory");
}
static void log(const char*s){sh(4,s);}
_Noreturn void done(unsigned code){
    uint64_t args[2]={0x20026u,code};sh(0x20,args);
    for(;;)__asm__ volatile("wfe");
}
static void barrier(void){__asm__ volatile("dmb sy":::"memory");}
static void wr(unsigned off,uint32_t x){mmio[off/4]=x;barrier();}
static uint32_t rd(unsigned off){uint32_t x=mmio[off/4];barrier();return x;}
static void addr(unsigned reg,const volatile void*p){uint64_t n=(uintptr_t)p;wr(reg,(uint32_t)n);wr(reg+4,(uint32_t)(n>>32));}
static int init(void){
    volatile uint32_t *target=NULL;unsigned ndev=0;
    for(unsigned i=0;i<32;++i){
        mmio=(volatile uint32_t*)(uintptr_t)(0x0a000000u+0x200u*i);
        if(rd(0)==0x74726976u&&rd(4)==2&&rd(8)==2){target=mmio;++ndev;}
    }
    if(ndev!=1)return 0;
    mmio=target;
    wr(0x70,0);
    for(unsigned i=0;rd(0x70)!=0;++i)if(i>=100000u)return 0;
    wr(0x70,1);wr(0x70,3);wr(0x14,0);uint32_t f=rd(0x10);
    ro=(f&(1u<<5))!=0;
    if(ro)return 1;
    if(!(f&(1u<<9)))return 0; /* BLK_F_FLUSH is mandatory */
    wr(0x14,1);if(!(rd(0x10)&1))return 0;
    wr(0x24,0);wr(0x20,1u<<9);wr(0x24,1);wr(0x20,1);
    wr(0x70,11);if(!(rd(0x70)&8))return 0;
    wr(0x30,0);if(rd(0x44)||rd(0x34)<QSZ)return 0;
    wr(0x38,QSZ);addr(0x80,&descriptors);addr(0x90,&av);addr(0xa0,&us);
    wr(0x44,1);wr(0x70,15);
    if(rd(0x100)!=PERSIST_M3_DISK_SECTORS||rd(0x104)!=0)return 0;
    return 1;
}
static void setdesc(unsigned i,const volatile void*a,uint32_t len,uint16_t flags,uint16_t next){
    descriptors[i].addr=(uintptr_t)a;descriptors[i].len=len;descriptors[i].flags=flags;descriptors[i].next=next;
}
static int request(unsigned type,uint64_t lba){
    if(failed||ro||lba>=PERSIST_M3_DISK_SECTORS)return 1;
    req.type=type;req.reserved=0;req.sector=lba;statusbyte=0xff;
    setdesc(0,&req,16,1,1);
    if(type==4)setdesc(1,&statusbyte,1,2,0);
    else{
        setdesc(1,bounce,512,type==0?3:1,2);
        setdesc(2,&statusbyte,1,2,0);
    }
    av.ring[sequence%QSZ]=0;barrier();av.idx=(uint16_t)(sequence+1);barrier();wr(0x50,0);
    for(unsigned i=0;us.idx==sequence;++i)if(i>=50000000u){failed=1;return 1;}
    barrier();
    if(us.idx!=(uint16_t)(sequence+1)||us.ring[sequence%QSZ].id||
       us.ring[sequence%QSZ].len!=(type==0?513u:1u)||statusbyte){failed=1;return 1;}
    ++sequence;
    return 0;
}
static int read_cb(void*ctx,uint64_t lba,uint8_t out[512]){
    (void)ctx;
    if(request(0,lba))return 1;
    for(unsigned i=0;i<512;++i)out[i]=bounce[i];
    ++reads;return 0;
}
static int write_cb(void*ctx,uint64_t lba,const uint8_t in[512]){
    (void)ctx;
    if(lba<1||lba>=3+2*PERSIST_M3_FAT_SECTORS)return 1;
    for(unsigned i=0;i<512;++i)bounce[i]=in[i];
    if(request(1,lba))return 1;
    ++writes;return 0;
}
static int flush_cb(void*ctx){
    (void)ctx;
    if(request(4,0))return 1;
    ++flushes;return 0;
}
int main(void){
    if(!init()){log("PERSIST-ARM64 FAIL: dedicated geometry/transport\n");return 2;}
    if(ro){log("PERSIST-ARM64 REFUSED: read-only media before write\n");return 3;}
    persist_device d={NULL,PERSIST_M3_DISK_SECTORS,read_cb,write_cb,flush_cb};
    uint64_t g=0;int x=fat_transaction(&d,MODE,&g);
    if(x==(int)PERSIST_IDENTITY+100&&!writes&&!flushes){log("PERSIST-ARM64 REFUSED: wrong marker before write\n");return 4;}
    if(x){log("PERSIST-ARM64 FAIL: FAT snapshot transaction\n");return (unsigned)x;}
    if(g!=2||!reads)return 5;
    if(MODE==0){
        if(writes!=PERSIST_M3_FAT_SECTORS+2||flushes!=3)return 6;
        log("PERSIST-ARM64 FIRST BOOT PASS: original FILEPROB.EXE (10 KERNEL calls, exit 42), generation 2; 258 sectors written, 3 flushes\n");
    }else{
        if(writes||flushes)return 7;
        log("PERSIST-ARM64 REBOOT PASS: generation 2; exact LOG.TXT=ABCDWXYZIJKLMN; zero writes\n");
    }
    return 0;
}
