#include "ahci.h"

#define BIT(n) (UINT32_C(1)<<(n))
enum { CAP=0,GHC=4,PI=12,VS=16,CAP2=36,BOHC=40,CLB=0,CLBU=4,FB=8,FBU=12,
   IS=16,IE=20,CMD=24,TFD=32,SIG=36,SSTS=40,SERR=48,SACT=52,CI=56 };
enum { ST=1, FRE=16, FR=0x4000, CR=0x8000, BSY_DRQ=0x88 };
#define FATAL (BIT(30)|BIT(29)|BIT(28)|BIT(27)|BIT(26)|BIT(24))
_Static_assert(offsetof(struct ah_dma,fis)==1024 &&
    offsetof(struct ah_dma,table)==1280 && offsetof(struct ah_dma,data)==1536,"DMA layout");
static void zero(void *v,size_t n){unsigned char *p=v;while(n--)*p++=0;}
static uint16_t le16(const unsigned char *p){return (uint16_t)(p[0]|(unsigned)p[1]<<8);}
static uint32_t le32(const unsigned char *p){return (uint32_t)le16(p)|(uint32_t)le16(p+2)<<16;}
static void put32(unsigned char *p,uint32_t v){p[0]=(unsigned char)v;p[1]=(unsigned char)(v>>8);p[2]=(unsigned char)(v>>16);p[3]=(unsigned char)(v>>24);}
static uint32_t be32(const unsigned char *p){return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
static void putbe(unsigned char *p,uint32_t v){p[0]=(unsigned char)(v>>24);p[1]=(unsigned char)(v>>16);p[2]=(unsigned char)(v>>8);p[3]=(unsigned char)v;}
static uint32_t rd(const struct ah_hba *h,uint32_t off){return h->io.read32(h->io.ctx,off);}
static void wr(const struct ah_hba *h,uint32_t off,uint32_t v){h->io.write32(h->io.ctx,off,v);}
static void fence(const struct ah_hba *h){h->io.barrier(h->io.ctx);}
static uint32_t po(unsigned p){return (uint32_t)(0x100u+0x80u*p);}
static uint32_t pr(const struct ah_port *p,uint32_t r){return rd(p->h,p->p+r);}
static void pw(const struct ah_port *p,uint32_t r,uint32_t v){wr(p->h,p->p+r,v);}
static int wait0(const struct ah_port *p,uint32_t r,uint32_t mask){
    const struct ah_hba *h=p->h;
    for(uint32_t i=0;i<h->io.poll_budget;i++){
        if(!(pr(p,r)&mask))return 1;
        h->io.relax(h->io.ctx);
    }
    return 0;
}
static enum ah_result fail(struct ah_port *p,enum ah_result e){p->poison=1;p->ready=0;return e;}
enum ah_result ah_init(struct ah_hba *h,const struct ah_ops *o){
    if(!h||!o||!o->read32||!o->write32||!o->barrier||!o->for_cpu||
       !o->for_device||!o->relax||!o->poll_budget||o->mmio_extent<0x180)return AH_BAD_ARG;
    struct ah_hba t={0};t.io=*o;t.cap=rd(&t,CAP);t.version=rd(&t,VS);
    if((t.version>>16)!=1||t.cap==UINT32_MAX)return AH_UNSUPPORTED;
    /* Do not seize a live firmware controller, perform HBA reset or flip mode. */
    if((rd(&t,GHC)&(BIT(31)|1u))!=BIT(31))return AH_BUSY;
    if(t.version>=0x10200u&&(rd(&t,CAP2)&1u)&&(rd(&t,BOHC)&(1u|BIT(4))))return AH_BUSY;
    t.pi=rd(&t,PI);unsigned n=0;if(!t.pi)return AH_BAD_HW;
    for(unsigned i=0;i<32;i++)if(t.pi&BIT(i)){
        if(po(i)+0x80u>o->mmio_extent)return AH_BAD_HW;
        n++;
    }
    if(n>(t.cap&31u)+1u)return AH_BAD_HW;
    *h=t;return AH_OK;
}
int ah_port_present(const struct ah_hba *h,unsigned n){
    return h&&n<32&&(h->pi&BIT(n))&&(rd(h,po(n)+SSTS)&0x0f0fu)==0x0103u;
}
enum ah_kind ah_port_kind(const struct ah_hba *h,unsigned n){
    if(!ah_port_present(h,n))return AH_NONE;
    uint32_t off=po(n);
    uint32_t s=rd(h,off+SIG);if(s==0x101)return AH_DISK;
    return s==UINT32_C(0xeb140101)?AH_CD:AH_NONE;
}
static int stop(const struct ah_port *p){
    pw(p,CMD,pr(p,CMD)&~(uint32_t)ST);if(!wait0(p,CMD,CR))return 0;
    pw(p,CMD,pr(p,CMD)&~(uint32_t)FRE);if(!wait0(p,CMD,FR))return 0;
    return 1;
}
enum ah_result ah_open(struct ah_port *p,const struct ah_hba *h,unsigned n,
                       struct ah_dma *mem,uint64_t bus,size_t extent){
    if(!p||!h||!mem||p->owns||((uintptr_t)mem&1023u)||(bus&1023u)||
       extent<sizeof(*mem)||bus>UINT64_MAX-(sizeof(*mem)-1u))return AH_BAD_ARG;
    if(!(h->cap&BIT(31))&&bus+sizeof(*mem)-1u>UINT32_MAX)return AH_DMA_ERROR;
    if(!ah_port_present(h,n))return AH_NO_DEVICE;
    *p=(struct ah_port){.h=h,.p=po(n),.dma=mem,.bus_addr=bus};
    if(pr(p,CI)||pr(p,SACT)||(pr(p,CMD)&BIT(17)))return AH_BUSY;
    if(!stop(p))return AH_TIMEOUT; /* no caller DMA programmed yet */
    zero(mem,sizeof(*mem));h->io.for_device(h->io.ctx,mem,sizeof(*mem),AH_BIDIRECTIONAL);fence(h);
    uint64_t f=bus+offsetof(struct ah_dma,fis);
    p->owns=1;
    pw(p,IE,0);pw(p,CLB,(uint32_t)bus);pw(p,CLBU,(uint32_t)(bus>>32));
    pw(p,FB,(uint32_t)f);pw(p,FBU,(uint32_t)(f>>32));
    pw(p,SERR,pr(p,SERR));pw(p,IS,pr(p,IS));fence(h);
    pw(p,CMD,pr(p,CMD)|FRE);(void)pr(p,CMD);
    /* At power-on the HBA may withhold signature and TFD until the first D2H
       FIS can be received. Do not start the command-list engine while BSY/DRQ
       are set or assume an initial PxSIG==0xffffffff means no device. */
    for(uint32_t i=0;i<h->io.poll_budget;i++){
        p->kind=ah_port_kind(h,n);
        if(p->kind!=AH_NONE&&!(pr(p,TFD)&BSY_DRQ))break;
        uint32_t sig=pr(p,SIG);
        if(!ah_port_present(h,n)||(sig&&sig!=UINT32_MAX&&p->kind==AH_NONE))break;
        h->io.relax(h->io.ctx);
    }
    if(p->kind==AH_NONE||(pr(p,TFD)&BSY_DRQ)){
        enum ah_result why=ah_port_present(h,n)?(p->kind==AH_NONE?AH_UNSUPPORTED:AH_TIMEOUT):AH_NO_DEVICE;
        enum ah_result closed=ah_close(p);return closed==AH_OK?why:closed;
    }
    pw(p,CMD,pr(p,CMD)|ST);fence(h);
    return AH_OK;
}
enum ah_result ah_close(struct ah_port *p){
    if(!p||!p->h||!p->owns)return AH_BAD_ARG;
    if(!stop(p))return fail(p,AH_TIMEOUT);
    if(pr(p,CI)||pr(p,SACT))return fail(p,AH_BUSY);
    fence(p->h);p->ready=0;p->owns=0;p->poison=0;
    return AH_OK;
}
static void syncdev(struct ah_port *p,void *v,size_t n,enum ah_dir d){p->h->io.for_device(p->h->io.ctx,v,n,d);}
static void synccpu(struct ah_port *p,void *v,size_t n,enum ah_dir d){p->h->io.for_cpu(p->h->io.ctx,v,n,d);}
static enum ah_result xfer(struct ah_port *p,uint8_t op,uint64_t lba,uint16_t count,
                           const unsigned char *packet,uint32_t bytes){
    if(!p||!p->owns||p->poison)return AH_POISONED;
    if(!bytes||bytes>sizeof(p->dma->data)||(bytes&1))return AH_RANGE;
    if(ah_port_kind(p->h,(p->p-0x100u)/0x80u)!=p->kind)return fail(p,AH_NO_DEVICE);
    if(pr(p,SACT)||pr(p,CI))return fail(p,AH_BUSY);
    if(!wait0(p,TFD,BSY_DRQ))return fail(p,AH_TIMEOUT);
    unsigned char *hdr=p->dma->cl,*tab=p->dma->table;
    uint64_t ct=p->bus_addr+offsetof(struct ah_dma,table),da=p->bus_addr+offsetof(struct ah_dma,data);
    zero(hdr,32);zero(tab,144);
    put32(hdr,5u|(packet?BIT(5):0u)|BIT(16)); /* CFL=5, W=0, one PRD */
    put32(hdr+8,(uint32_t)ct);put32(hdr+12,(uint32_t)(ct>>32));
    tab[0]=0x27;tab[1]=0x80;tab[2]=op;
    if(op==0x25){
        tab[4]=(uint8_t)lba;tab[5]=(uint8_t)(lba>>8);tab[6]=(uint8_t)(lba>>16);tab[7]=0x40;
        tab[8]=(uint8_t)(lba>>24);tab[9]=(uint8_t)(lba>>32);tab[10]=(uint8_t)(lba>>40);
        tab[12]=(uint8_t)count;tab[13]=(uint8_t)(count>>8);
    }else if(packet){
        tab[3]=1; /* DMA (bytes 5/6 are for PIO only; some devices prefer byte limit). */
        tab[5]=(uint8_t)bytes;tab[6]=(uint8_t)(bytes>>8);
        for(unsigned i=0;i<12;i++)tab[64+i]=packet[i];
    }
    put32(tab+128,(uint32_t)da);put32(tab+132,(uint32_t)(da>>32));put32(tab+140,bytes-1u);
    syncdev(p,hdr,32,AH_BIDIRECTIONAL);syncdev(p,tab,144,AH_TO_DEVICE);
    syncdev(p,p->dma->data,bytes,AH_FROM_DEVICE);pw(p,IS,pr(p,IS));fence(p->h);
    pw(p,CI,1);(void)pr(p,CI);
    for(uint32_t i=0;i<p->h->io.poll_budget;i++){
        uint32_t st=pr(p,IS);
        if(st&FATAL)return fail(p,AH_DEVICE_ERROR);
        if(!(pr(p,CI)&1u)){
            fence(p->h);if((pr(p,IS)&FATAL)||(pr(p,TFD)&(BSY_DRQ|0x21u)))return fail(p,AH_DEVICE_ERROR);
            synccpu(p,hdr,32,AH_BIDIRECTIONAL);synccpu(p,p->dma->data,bytes,AH_FROM_DEVICE);fence(p->h);
            if(le32(hdr+4)!=bytes)return fail(p,AH_DMA_ERROR);
            return AH_OK;
        }
        p->h->io.relax(p->h->io.ctx);
    }
    return fail(p,AH_TIMEOUT);
}
enum ah_result ah_identify(struct ah_port *p){
    if(!p||!p->owns||p->poison)return AH_POISONED;
    p->ready=0;p->sectors=0;p->sector_bytes=0;
    int packet=p->kind==AH_CD;enum ah_result r=xfer(p,(uint8_t)(packet?0xa1:0xec),0,0,0,512);
    if(r!=AH_OK)return r;
    const unsigned char *d=p->dma->data;
    if(packet){
        /* Only direct CD/DVD devices (type 5); no tape, changer, optical writing,
           ATA packet command routing, or blind READ CAPACITY(16) fallback. */
        if((le16(d)&0xdf00u)!=0x8500u)return AH_UNSUPPORTED;
        unsigned char c[12]={0x25};r=xfer(p,0xa0,0,0,c,8);if(r!=AH_OK)return r;
        uint32_t last=be32(d),size=be32(d+4);
        if(last==UINT32_MAX||size!=2048)return AH_UNSUPPORTED;
        p->sector_bytes=size;p->sectors=(uint64_t)last+1;
    }else{
        uint16_t w83=le16(d+166),w106=le16(d+212);
        if((le16(d)&0x8000u)||(w83&0xc400u)!=0x4400u)return AH_UNSUPPORTED;
        uint32_t sz=512;
        if((w106&0xd000u)==0x5000u){uint32_t words=le32(d+234);if(words!=2048u)return AH_UNSUPPORTED;sz=4096;}
        uint64_t n=(uint64_t)le32(d+200)|((uint64_t)le32(d+204)<<32);
        if(!n||n>(UINT64_C(1)<<48))return AH_UNSUPPORTED;
        p->sector_bytes=sz;p->sectors=n;
    }
    p->ready=1;return AH_OK;
}
static enum ah_result readblk(struct ah_port *p,enum ah_kind k,uint64_t lba,uint32_t cnt,
                              void *out,size_t len){
    if(!p||!out||!cnt)return AH_BAD_ARG;
    if(!p->owns||p->poison)return AH_POISONED;
    if(!p->ready||p->kind!=k)return AH_UNSUPPORTED;
    if(lba>=p->sectors||cnt>p->sectors-lba||cnt>len/p->sector_bytes)return AH_RANGE;
    uintptr_t x=(uintptr_t)out,y=(uintptr_t)p->dma;
    size_t total=(size_t)cnt*p->sector_bytes;
    if(x>UINTPTR_MAX-(total-1u)||
       (x<=y+sizeof(*p->dma)-1u && y<=x+total-1u))return AH_BAD_ARG;
    /* Single request, bounded by 4096. Let caller advance a cursor only after success. */
    if(total>sizeof(p->dma->data))return AH_RANGE;
    unsigned char c[12]={0x28};
    if(k==AH_CD){putbe(c+2,(uint32_t)lba);c[7]=(uint8_t)(cnt>>8);c[8]=(uint8_t)cnt;}
    enum ah_result r=xfer(p,(uint8_t)(k==AH_DISK?0x25:0xa0),lba,(uint16_t)cnt,k==AH_DISK?0:c,(uint32_t)total);
    if(r==AH_OK){unsigned char *dst=out;for(size_t i=0;i<total;i++)dst[i]=p->dma->data[i];}
    return r;
}
enum ah_result ah_read_disk(struct ah_port *p,uint64_t l,uint32_t c,void *o,size_t n){return readblk(p,AH_DISK,l,c,o,n);}
enum ah_result ah_read_cd(struct ah_port *p,uint64_t l,uint32_t c,void *o,size_t n){return readblk(p,AH_CD,l,c,o,n);}
const char *ah_str(enum ah_result r){
    static const char *const s[]={"ok","bad-arg","bad-hw","unsupported","no-device","busy","timeout","device-error","range","dma-error","poisoned"};
    return (unsigned)r<sizeof(s)/sizeof(*s)?s[r]:"unknown";
}
