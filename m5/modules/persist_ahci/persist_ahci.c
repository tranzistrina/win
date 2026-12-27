#include "persist_ahci.h"
#define BIT(n) (UINT32_C(1)<<(n))
static enum pah_hba_result p_ah_close(struct pah_port *p);
enum { CAP=0,GHC=4,PI=12,VS=16,CAP2=36,BOHC=40,CLB=0,CLBU=4,FB=8,FBU=12,
   IS=16,IE=20,CMD=24,TFD=32,SIG=36,SSTS=40,SERR=48,SACT=52,CI=56 };
enum { ST=1, FRE=16, FR=0x4000, CR=0x8000, BSY_DRQ=0x88 };
#define FATAL (BIT(30)|BIT(29)|BIT(28)|BIT(27)|BIT(26)|BIT(24))
_Static_assert(offsetof(struct pah_dma,fis)==1024 &&
    offsetof(struct pah_dma,table)==1280 && offsetof(struct pah_dma,data)==1536,"DMA layout");
static void zero(void *v,size_t n){unsigned char *p=v;while(n--)*p++=0;}
static uint16_t le16(const unsigned char *p){return (uint16_t)(p[0]|(unsigned)p[1]<<8);}
static uint32_t le32(const unsigned char *p){return (uint32_t)le16(p)|(uint32_t)le16(p+2)<<16;}
static void put32(unsigned char *p,uint32_t v){p[0]=(unsigned char)v;p[1]=(unsigned char)(v>>8);p[2]=(unsigned char)(v>>16);p[3]=(unsigned char)(v>>24);}
static uint32_t rd(const struct pah_hba *h,uint32_t off){return h->io.read32(h->io.ctx,off);}
static void wr(const struct pah_hba *h,uint32_t off,uint32_t v){h->io.write32(h->io.ctx,off,v);}
static void fence(const struct pah_hba *h){h->io.barrier(h->io.ctx);}
static uint32_t po(unsigned p){return (uint32_t)(0x100u+0x80u*p);}
static uint32_t pr(const struct pah_port *p,uint32_t r){return rd(p->h,p->p+r);}
static void pw(const struct pah_port *p,uint32_t r,uint32_t v){wr(p->h,p->p+r,v);}
static int wait0(const struct pah_port *p,uint32_t r,uint32_t mask){
    const struct pah_hba *h=p->h;
    for(uint32_t i=0;i<h->io.poll_budget;i++){
        if(!(pr(p,r)&mask))return 1;
        h->io.relax(h->io.ctx);
    }
    return 0;
}
static enum pah_hba_result fail(struct pah_port *p,enum pah_hba_result e){p->poison=1;p->ready=0;return e;}
static enum pah_hba_result p_ah_init(struct pah_hba *h,const struct pah_ops *o){
    if(!h||!o||!o->read32||!o->write32||!o->barrier||!o->for_cpu||
       !o->for_device||!o->relax||!o->poll_budget||o->mmio_extent<0x180)return PAH_HBA_BAD_ARG;
    struct pah_hba t={0};t.io=*o;t.cap=rd(&t,CAP);t.version=rd(&t,VS);
    if((t.version>>16)!=1||t.cap==UINT32_MAX)return PAH_HBA_UNSUPPORTED;
    /* Do not seize a live firmware controller, perform HBA reset or flip mode. */
    if((rd(&t,GHC)&(BIT(31)|1u))!=BIT(31))return PAH_HBA_BUSY;
    if(t.version>=0x10200u&&(rd(&t,CAP2)&1u)&&(rd(&t,BOHC)&(1u|BIT(4))))return PAH_HBA_BUSY;
    t.pi=rd(&t,PI);unsigned n=0;if(!t.pi)return PAH_HBA_BAD_HW;
    for(unsigned i=0;i<32;i++)if(t.pi&BIT(i)){
        if(po(i)+0x80u>o->mmio_extent)return PAH_HBA_BAD_HW;
        n++;
    }
    if(n>(t.cap&31u)+1u)return PAH_HBA_BAD_HW;
    *h=t;return PAH_HBA_OK;
}
static int p_ah_port_present(const struct pah_hba *h,unsigned n){
    return h&&n<32&&(h->pi&BIT(n))&&(rd(h,po(n)+SSTS)&0x0f0fu)==0x0103u;
}
static enum pah_kind p_ah_port_kind(const struct pah_hba *h,unsigned n){
    if(!p_ah_port_present(h,n))return PAH_HBA_NONE;
    uint32_t off=po(n);
    uint32_t s=rd(h,off+SIG);if(s==0x101)return PAH_HBA_DISK;
    return s==UINT32_C(0xeb140101)?PAH_HBA_CD:PAH_HBA_NONE;
}
static int stop(const struct pah_port *p){
    pw(p,CMD,pr(p,CMD)&~(uint32_t)ST);if(!wait0(p,CMD,CR))return 0;
    pw(p,CMD,pr(p,CMD)&~(uint32_t)FRE);if(!wait0(p,CMD,FR))return 0;
    return 1;
}
static enum pah_hba_result p_ah_open(struct pah_port *p,const struct pah_hba *h,unsigned n,
                       struct pah_dma *mem,uint64_t bus,size_t extent){
    if(!p||!h||!mem||p->owns||((uintptr_t)mem&1023u)||(bus&1023u)||
       extent<sizeof(*mem)||bus>UINT64_MAX-(sizeof(*mem)-1u))return PAH_HBA_BAD_ARG;
    if(!(h->cap&BIT(31))&&bus+sizeof(*mem)-1u>UINT32_MAX)return PAH_HBA_DMA_ERROR;
    if(!p_ah_port_present(h,n))return PAH_HBA_NO_DEVICE;
    *p=(struct pah_port){.h=h,.p=po(n),.dma=mem,.bus_addr=bus};
    if(pr(p,CI)||pr(p,SACT)||(pr(p,CMD)&BIT(17)))return PAH_HBA_BUSY;
    if(!stop(p))return PAH_HBA_TIMEOUT; /* no caller DMA programmed yet */
    zero(mem,sizeof(*mem));h->io.for_device(h->io.ctx,mem,sizeof(*mem),PAH_HBA_BIDIRECTIONAL);fence(h);
    uint64_t f=bus+offsetof(struct pah_dma,fis);
    p->owns=1;
    pw(p,IE,0);pw(p,CLB,(uint32_t)bus);pw(p,CLBU,(uint32_t)(bus>>32));
    pw(p,FB,(uint32_t)f);pw(p,FBU,(uint32_t)(f>>32));
    pw(p,SERR,pr(p,SERR));pw(p,IS,pr(p,IS));fence(h);
    pw(p,CMD,pr(p,CMD)|FRE);(void)pr(p,CMD);
    /* At power-on the HBA may withhold signature and TFD until the first D2H
       FIS can be received. Do not start the command-list engine while BSY/DRQ
       are set or assume an initial PxSIG==0xffffffff means no device. */
    for(uint32_t i=0;i<h->io.poll_budget;i++){
        p->kind=p_ah_port_kind(h,n);
        if(p->kind!=PAH_HBA_NONE&&!(pr(p,TFD)&BSY_DRQ))break;
        uint32_t sig=pr(p,SIG);
        if(!p_ah_port_present(h,n)||(sig&&sig!=UINT32_MAX&&p->kind==PAH_HBA_NONE))break;
        h->io.relax(h->io.ctx);
    }
    if(p->kind==PAH_HBA_NONE||(pr(p,TFD)&BSY_DRQ)){
        enum pah_hba_result why=p_ah_port_present(h,n)?(p->kind==PAH_HBA_NONE?PAH_HBA_UNSUPPORTED:PAH_HBA_TIMEOUT):PAH_HBA_NO_DEVICE;
        enum pah_hba_result closed=p_ah_close(p);return closed==PAH_HBA_OK?why:closed;
    }
    pw(p,CMD,pr(p,CMD)|ST);fence(h);
    return PAH_HBA_OK;
}
static enum pah_hba_result p_ah_close(struct pah_port *p){
    if(!p||!p->h||!p->owns)return PAH_HBA_BAD_ARG;
    if(!stop(p))return fail(p,PAH_HBA_TIMEOUT);
    if(pr(p,CI)||pr(p,SACT))return fail(p,PAH_HBA_BUSY);
    fence(p->h);p->ready=0;p->owns=0;p->poison=0;
    return PAH_HBA_OK;
}
static void syncdev(struct pah_port *p,void *v,size_t n,enum pah_dir d){p->h->io.for_device(p->h->io.ctx,v,n,d);}
static void synccpu(struct pah_port *p,void *v,size_t n,enum pah_dir d){p->h->io.for_cpu(p->h->io.ctx,v,n,d);}
static enum pah_hba_result xfer(struct pah_port *p,uint8_t op,uint64_t lba,uint16_t count,
                           const unsigned char *packet,uint32_t bytes){
    if(!p||!p->owns||p->poison)return PAH_HBA_POISONED;
    int write=op==0x35;int flush=op==0xea;
    if(op!=0xec&&op!=0x25&&!write&&!flush)return PAH_HBA_BAD_ARG;
    if((!bytes&&!flush)||(flush&&bytes)||bytes>sizeof(p->dma->data)||(bytes&1))return PAH_HBA_RANGE;
    if(p_ah_port_kind(p->h,(p->p-0x100u)/0x80u)!=p->kind)return fail(p,PAH_HBA_NO_DEVICE);
    if(pr(p,SACT)||pr(p,CI))return fail(p,PAH_HBA_BUSY);
    if(!wait0(p,TFD,BSY_DRQ))return fail(p,PAH_HBA_TIMEOUT);
    unsigned char *hdr=p->dma->cl,*tab=p->dma->table;
    uint64_t ct=p->bus_addr+offsetof(struct pah_dma,table),da=p->bus_addr+offsetof(struct pah_dma,data);
    zero(hdr,32);zero(tab,144);
    put32(hdr,5u|(write?BIT(6):0u)|(flush?0u:BIT(16))); /* W=1 only for ATA WRITE DMA EXT; no PRD for FLUSH. */
    put32(hdr+8,(uint32_t)ct);put32(hdr+12,(uint32_t)(ct>>32));
    tab[0]=0x27;tab[1]=0x80;tab[2]=op;
    if(op==0x25||write){
        tab[4]=(uint8_t)lba;tab[5]=(uint8_t)(lba>>8);tab[6]=(uint8_t)(lba>>16);tab[7]=0x40;
        tab[8]=(uint8_t)(lba>>24);tab[9]=(uint8_t)(lba>>32);tab[10]=(uint8_t)(lba>>40);
        tab[12]=(uint8_t)count;tab[13]=(uint8_t)(count>>8);
    }else{(void)packet;}
    if(!flush){put32(tab+128,(uint32_t)da);put32(tab+132,(uint32_t)(da>>32));put32(tab+140,bytes-1u);}
    syncdev(p,hdr,32,PAH_HBA_BIDIRECTIONAL);syncdev(p,tab,144,PAH_HBA_TO_DEVICE);
    if(bytes)syncdev(p,p->dma->data,bytes,write?PAH_HBA_TO_DEVICE:PAH_HBA_FROM_DEVICE);
    pw(p,IS,pr(p,IS));fence(p->h);
    pw(p,CI,1);(void)pr(p,CI);
    for(uint32_t i=0;i<p->h->io.poll_budget;i++){
        uint32_t st=pr(p,IS);
        if(st&FATAL)return fail(p,PAH_HBA_DEVICE_ERROR);
        if(!(pr(p,CI)&1u)){
            fence(p->h);if((pr(p,IS)&FATAL)||(pr(p,TFD)&(BSY_DRQ|0x21u)))return fail(p,PAH_HBA_DEVICE_ERROR);
            synccpu(p,hdr,32,PAH_HBA_BIDIRECTIONAL);if(bytes&&!write)synccpu(p,p->dma->data,bytes,PAH_HBA_FROM_DEVICE);fence(p->h);
            if(le32(hdr+4)!=bytes)return fail(p,PAH_HBA_DMA_ERROR);
            return PAH_HBA_OK;
        }
        p->h->io.relax(p->h->io.ctx);
    }
    return fail(p,PAH_HBA_TIMEOUT);
}
static enum pah_hba_result p_ah_identify(struct pah_port *p){
    if(!p||!p->owns||p->poison)return PAH_HBA_POISONED;
    p->ready=0;p->sectors=0;p->sector_bytes=0;
    if(p->kind!=PAH_HBA_DISK)return PAH_HBA_UNSUPPORTED;
    enum pah_hba_result r=xfer(p,0xec,0,0,0,512);
    if(r!=PAH_HBA_OK)return r;
    const unsigned char *d=p->dma->data;
    {
        uint16_t w83=le16(d+166),w106=le16(d+212);
        if((le16(d)&0x8000u)||(w83&0xf400u)!=0x7400u)return PAH_HBA_UNSUPPORTED;
        uint32_t sz=512;
        if((w106&0xd000u)==0x5000u){uint32_t words=le32(d+234);if(words!=2048u)return PAH_HBA_UNSUPPORTED;sz=4096;}
        uint64_t n=(uint64_t)le32(d+200)|((uint64_t)le32(d+204)<<32);
        if(!n||n>(UINT64_C(1)<<48))return PAH_HBA_UNSUPPORTED;
        p->sector_bytes=sz;p->sectors=n;
    }
    p->ready=1;return PAH_HBA_OK;
}
static int match(const uint8_t*a,const uint8_t*b,size_t n){while(n--)if(*a++!=*b++)return 0;return 1;}
static void copy(void*v,const void*b,size_t n){uint8_t *d=v;const uint8_t*s=b;while(n--)*d++=*s++;}
static uint32_t crc32(const uint8_t*p,size_t n){uint32_t c=UINT32_MAX;while(n--){c^=*p++;for(unsigned i=0;i<8;i++)c=(c>>1)^(UINT32_C(0xedb88320)&(0u-(c&1u)));}return ~c;}
static int ata_text(const uint8_t *d,unsigned word,unsigned chars,const char *expected){
    unsigned len=0;while(expected[len]&&len<chars)len++;
    for(unsigned i=0;i<chars;i++)if(d[2*word+(i^1u)]!=(uint8_t)(i<len?expected[i]:' '))return 0;
    return len||!expected[0];
}
static int id_nonzero(const uint8_t *id){for(unsigned i=0;i<16;i++)if(id[i])return 1;return 0;}
static void serial_for(char out[21],const uint8_t id[16]){
    const char prefix[]="INHPST";for(unsigned i=0;i<6;i++)out[i]=prefix[i];
    for(unsigned i=0;i<7;i++){out[6+2*i]="0123456789ABCDEF"[id[i]>>4];out[7+2*i]="0123456789ABCDEF"[id[i]&15];}out[20]=0;
}
static int read_one(pah_session *s,uint64_t lba,uint8_t*out){
    if(!s->port.owns||s->port.poison||s->port.kind!=PAH_HBA_DISK||!s->port.ready||s->port.sector_bytes!=512||s->port.sectors!=2048||lba>=2048||!out)return 1;
    if(xfer(&s->port,0x25,lba,1,0,512)!=PAH_HBA_OK)return 1;
    copy(out,s->port.dma->data,512);return 0;
}
static int check_marker(pah_session *s){
    uint8_t b[512];if(read_one(s,0,b))return 0;
    if(!match(b,(const uint8_t*)"INHPST01",8)||le32(b+8)!=1||le32(b+12)!=512||
       le32(b+16)!=2048||le32(b+20)!=256||!match(b+24,s->id,16)||le32(b+508)!=crc32(b,508))return 0;
    for(unsigned i=40;i<508;i++)if(b[i])return 0;
    return 1;
}
static int configured(pah_session *s){
    return s->policy.qemu_virtual&&s->policy.dedicated&&s->policy.allow_write&&s->policy.expected_port==s->actual_port&&
       s->policy.cfg32&&s->policy.expected_port<32&&
       s->policy.cfg32(s->policy.cfgctx,0)==0x29228086u&&
       (s->policy.cfg32(s->policy.cfgctx,8)>>8)==0x010601u&&
       (s->policy.cfg32(s->policy.cfgctx,4)&6u)==6u;
}
static int check_ident(pah_session *s){
    if(p_ah_identify(&s->port)!=PAH_HBA_OK||s->port.sector_bytes!=512||s->port.sectors!=2048)return 0;
    char serial[21];serial_for(serial,s->id);
    const uint8_t*d=s->port.dma->data;
    return ata_text(d,10,20,serial)&&ata_text(d,27,40,"INH-DESK-PERSIST");
}
static int guard(pah_session *s){
    if(!s||!s->live||s->blocked)return 0;
    if(!configured(s)||!check_ident(s)||!check_marker(s)){s->blocked=1;return 0;}
    return 1;
}
static int dev_read(void*c,uint64_t lba,uint8_t*out){
    pah_session*s=c;if(!s||!s->live||s->blocked||read_one(s,lba,out)){if(s)s->blocked=1;return 1;}return 0;
}
static int dev_write(void*c,uint64_t lba,const uint8_t*in){
    pah_session*s=c;
    /* Persistent metadata at LBA0 and unused LBA515..2047 are not writable.
       The higher-level persist store restricts updates to the INACTIVE bank. */
    if(!s||!in||lba<1||lba>514||!guard(s)){if(s)s->blocked=1;return 1;}
    copy(s->port.dma->data,in,512);
    if(xfer(&s->port,0x35,lba,1,0,512)!=PAH_HBA_OK){s->blocked=1;return 1;}s->writes++;return 0;
}
static int dev_flush(void*c){
    pah_session*s=c;if(!guard(s))return 1;
    if(xfer(&s->port,0xea,0,0,0,0)!=PAH_HBA_OK){s->blocked=1;return 1;}s->flushes++;return 0;
}
enum pah_result pah_open(pah_session*s,const pah_policy*policy,const struct pah_ops*io,unsigned port,
                         struct pah_dma*mem,uint64_t bus,size_t extent,const uint8_t id[16],
                         persist_device*out){
    if(!s||!policy||!out||!id||!id_nonzero(id)||!io||!mem||s->live||s->port.owns)return PAH_ARGUMENT;
    zero(out,sizeof *out);zero(s,sizeof *s);s->policy=*policy;s->actual_port=port;copy(s->id,id,16);
    if(!policy->allow_write)return PAH_READ_ONLY;
    if(!configured(s))return PAH_POLICY;
    if(p_ah_init(&s->h,io)!=PAH_HBA_OK||p_ah_port_kind(&s->h,port)==PAH_HBA_CD||
       p_ah_open(&s->port,&s->h,port,mem,bus,extent)!=PAH_HBA_OK)return PAH_HW;
    if(!check_ident(s)){(void)pah_close(s);return PAH_IDENTITY;}
    if(!check_marker(s)){(void)pah_close(s);return PAH_MARKER;}
    s->live=1;*out=(persist_device){s,2048,dev_read,dev_write,dev_flush};return PAH_OK;
}
enum pah_result pah_close(pah_session*s){
    if(!s)return PAH_ARGUMENT;
    s->live=0;s->blocked=1;
    return !s->port.owns||p_ah_close(&s->port)==PAH_HBA_OK?PAH_OK:PAH_HW;
}
