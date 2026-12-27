#include "ahci.h"
#include "pci_ahci.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define C(x) do { checks++; if(!(x)){fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#x);exit(1);} }while(0)
enum {HANG=1,TFES,SHORT,NO_LBA48,OVERSIZE,FOURK,BAD_CAP,ALT_SECT,ATAPI_4K,STUCK,COLD};
static unsigned checks;
static uint32_t le(const uint8_t*p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static void p32(uint8_t*p,uint32_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);p[2]=(uint8_t)(v>>16);p[3]=(uint8_t)(v>>24);}
static void p16(uint8_t*p,unsigned v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static uint32_t be(const uint8_t*p){return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
static void pbe(uint8_t*p,uint32_t v){p[0]=(uint8_t)(v>>24);p[1]=(uint8_t)(v>>16);p[2]=(uint8_t)(v>>8);p[3]=(uint8_t)v;}
static const uint64_t cap=(UINT64_C(1)<<43)+230;
static struct sim {
    struct ah_dma mem,shadow;
    uint32_t r[1024];struct ah_hba host;struct ah_port port;struct ah_ops ops;
    uint64_t bus,lba;unsigned issued,reads,relaxes,fences,dev_sync,cpu_sync,mode,kind,sector,dma_written;
} m;
static uint32_t read32(void*v,uint32_t o){struct sim*s=v;C(o%4==0&&o<sizeof(s->r));return s->r[o/4];}
static void syncdev(void*v,void*p,size_t n,enum ah_dir d){
    struct sim*s=v;size_t off=(uint8_t*)p-(uint8_t*)&s->mem;C(off<=sizeof(s->mem)&&n<=sizeof(s->mem)-off);
    if(d!=AH_FROM_DEVICE){memcpy((uint8_t*)&s->shadow+off,p,n);}
    s->dev_sync++;
}
static void synccpu(void*v,void*p,size_t n,enum ah_dir d){
    struct sim*s=v;size_t off=(uint8_t*)p-(uint8_t*)&s->mem;C(off<=sizeof(s->mem)&&n<=sizeof(s->mem)-off&&d!=AH_TO_DEVICE);
    memcpy(p,(uint8_t*)&s->shadow+off,n);s->cpu_sync++;
}
static void barr(void*v){((struct sim*)v)->fences++;}
static void relax(void*v){((struct sim*)v)->relaxes++;}
#define REG(off) (s->r[(off)/4])
#define PREG(off) REG(0x100+(off))
static uint8_t datum(uint64_t a,unsigned i){return (uint8_t)(a*7+(a>>32)+i*13+(i>>5));}
static void device(struct sim *s){
    s->issued++;C(PREG(24)&1);C(PREG(24)&16);C(s->dev_sync>=4&&s->fences>=2);
    struct ah_dma *dm=&s->shadow;
    uint8_t *h=dm->cl,*t=dm->table,*data=dm->data;
    uint64_t c=s->bus+offsetof(struct ah_dma,table),d=s->bus+offsetof(struct ah_dma,data);
    C(PREG(0)==(uint32_t)s->bus&&PREG(4)==(uint32_t)(s->bus>>32));
    C(le(h+8)==(uint32_t)c&&le(h+12)==c>>32);
    C(le(t+128)==(uint32_t)d&&le(t+132)==d>>32);
    C(le(t+136)==0 && !(le(t+140)&0xffc00000u));
    uint32_t sz=le(t+140)+1;
    C(sz&&sz<=sizeof(dm->data));C(t[0]==0x27&&t[1]==0x80);
    C(le(h)==(0x10005u|(t[2]==0xa0?0x20u:0u))); /* Exact W=0, ATAPI only on PACKET. */
    if(s->mode==HANG)return;
    if(s->mode==TFES){PREG(16)|=1u<<30;PREG(32)=0x41;return;}
    memset(data,0,sz);
    if(t[2]==0xec){
        C(s->kind==AH_DISK&&sz==512);p16(data,0x0040);p16(data+166,s->mode==NO_LBA48?0x4000:0x4400);
        uint64_t sectors=s->mode==BAD_CAP?(UINT64_C(1)<<48)+1:cap;
        p32(data+200,(uint32_t)sectors);p32(data+204,(uint32_t)(sectors>>32));
        if(s->mode==FOURK||s->mode==ALT_SECT){p16(data+212,0x5000);p32(data+234,s->mode==FOURK?2048u:512u);}
    }else if(t[2]==0xa1){
        C(s->kind==AH_CD&&sz==512);p16(data,0x8580);
    }else if(t[2]==0xa0&&t[64]==0x25){
        C(s->kind==AH_CD&&sz==8&&t[3]==1);pbe(data,s->mode==OVERSIZE?UINT32_MAX:123456);
        pbe(data+4,s->mode==ATAPI_4K?4096:2048);
    }else if(t[2]==0xa0||t[2]==0x25){
        uint64_t a;unsigned cnt;
        if(t[2]==0x25){
            C(s->kind==AH_DISK&&t[7]==0x40);cnt=(unsigned)t[12]|(unsigned)t[13]<<8;
            a=(uint64_t)t[4]|(uint64_t)t[5]<<8|(uint64_t)t[6]<<16|(uint64_t)t[8]<<24|(uint64_t)t[9]<<32|(uint64_t)t[10]<<40;
        }else{
            C(s->kind==AH_CD&&t[64]==0x28&&t[3]==1);a=be(t+66);cnt=(unsigned)t[71]<<8|t[72];
        }
        C(cnt*s->sector==sz);s->lba=a;s->reads++;for(unsigned i=0;i<sz;i++)data[i]=datum(a,i);
    }else {C(0);}
    p32(h+4,s->mode==SHORT?sz-1:sz);PREG(56)=0;PREG(32)=0x50;s->dma_written++;
}
static void write32(void*v,uint32_t o,uint32_t val){
    struct sim*s=v;C(o%4==0&&o<sizeof(s->r));
    if(o==0x118){uint32_t eng=(val&1?0x8000:0)|(val&16?0x4000:0);if(s->mode==STUCK)eng|=0xc000;
        PREG(24)=(val&~0xc000u)|eng;
        if(s->mode==COLD&&(val&16)&&!(val&1)){PREG(36)=s->kind==AH_CD?0xeb140101u:0x101;PREG(32)=0x50;}}
    else if(o==0x110||o==0x130){REG(o)&=~val;}
    else{REG(o)=val;if(o==0x138){C(val==1);device(s);}}
}
static void reset(unsigned kind){
    struct sim*s=&m;memset(s,0,sizeof(*s));s->bus=UINT64_C(0x241000000);s->kind=kind;
    s->sector=kind==AH_CD?2048:512;
    REG(0)=1u<<31;REG(4)=1u<<31;REG(12)=1;REG(16)=0x10301;
    PREG(36)=kind==AH_CD?0xeb140101u:0x101;PREG(40)=0x113;PREG(32)=0x50;
    s->ops=(struct ah_ops){s,read32,write32,syncdev,synccpu,barr,relax,sizeof s->r,8};
}
static enum ah_result init(void){return ah_init(&m.host,&m.ops);}
static enum ah_result openp(void){return ah_open(&m.port,&m.host,0,&m.mem,m.bus,sizeof m.mem);}
static void setup(unsigned kind){reset(kind);C(init()==AH_OK);C(openp()==AH_OK);}
static void basic(void){
    static unsigned char dest[4096];setup(AH_DISK);C(ah_identify(&m.port)==AH_OK);C(m.port.sectors==cap);
    uint64_t a=cap-8;C(ah_read_disk(&m.port,a,8,dest,sizeof dest)==AH_OK);C(m.lba==a);
    for(unsigned i=0;i<4096;i++)C(dest[i]==datum(a,i));
    C(ah_read_cd(&m.port,1,1,dest,sizeof dest)==AH_UNSUPPORTED);
    C(ah_read_disk(&m.port,cap,1,dest,sizeof dest)==AH_RANGE);C(ah_read_disk(&m.port,a,9,dest,sizeof dest)==AH_RANGE);
    C(ah_read_disk(&m.port,0,1,dest,511)==AH_RANGE);C(ah_read_disk(&m.port,0,9,dest,SIZE_MAX)==AH_RANGE);
    C(ah_read_disk(&m.port,0,1,&m.mem,512)==AH_BAD_ARG);C(ah_read_disk(&m.port,0,0,dest,sizeof dest)==AH_BAD_ARG);
    C(m.issued==2&&m.reads==1);C(ah_close(&m.port)==AH_OK);
    setup(AH_DISK);m.mode=FOURK;m.sector=4096;C(ah_identify(&m.port)==AH_OK);C(m.port.sector_bytes==4096);
    C(ah_read_disk(&m.port,0,1,dest,sizeof dest)==AH_OK);C(ah_close(&m.port)==AH_OK);
    setup(AH_CD);C(ah_identify(&m.port)==AH_OK);C(m.port.sector_bytes==2048&&m.port.sectors==123457);
    C(ah_read_cd(&m.port,8456,2,dest,sizeof dest)==AH_OK);
    for(unsigned i=0;i<4096;i++)C(dest[i]==datum(8456,i));
    C(ah_read_cd(&m.port,123456,2,dest,sizeof dest)==AH_RANGE);C(m.issued==3);C(ah_close(&m.port)==AH_OK);
}
static void faults(void){
    struct sim*s=&m;reset(AH_DISK);REG(4)=0;C(init()==AH_BUSY);
    reset(AH_DISK);REG(36)=1;REG(40)=1;C(init()==AH_BUSY);
    reset(AH_DISK);REG(12)=3;C(init()==AH_BAD_HW);
    reset(AH_DISK);REG(12)=1u<<31;C(init()==AH_BAD_HW); /* outside 4 KiB MMIO */
    reset(AH_DISK);REG(12)=2;C(init()==AH_OK);C(ah_port_kind(&m.host,0)==AH_NONE);
    reset(AH_DISK);C(init()==AH_OK);m.bus+=1;C(openp()==AH_BAD_ARG);
    reset(AH_DISK);REG(0)=0;C(init()==AH_OK);C(openp()==AH_DMA_ERROR);
    m.bus=UINT64_C(0xfffffc00);C(openp()==AH_DMA_ERROR);
    m.bus=UINT64_MAX-1023;C(openp()==AH_BAD_ARG);
    reset(AH_DISK);C(init()==AH_OK);PREG(56)=1;C(openp()==AH_BUSY);C(!m.port.owns&&m.issued==0);
    reset(AH_DISK);C(init()==AH_OK);PREG(40)=0x12;C(openp()==AH_NO_DEVICE);
    reset(AH_DISK);C(init()==AH_OK);m.mode=COLD;PREG(36)=UINT32_MAX;PREG(32)=0x7f;
    C(ah_port_present(&m.host,0));C(ah_port_kind(&m.host,0)==AH_NONE);C(openp()==AH_OK&&m.port.kind==AH_DISK);
    reset(AH_CD);C(init()==AH_OK);m.mode=COLD;PREG(36)=UINT32_MAX;PREG(32)=0x7f;C(openp()==AH_OK&&m.port.kind==AH_CD);
    reset(AH_DISK);C(init()==AH_OK);PREG(36)=0xc33c0101;C(openp()==AH_UNSUPPORTED&&!m.port.owns);
    setup(AH_DISK);m.mode=SHORT;C(ah_identify(&m.port)==AH_DMA_ERROR);C(m.port.poison);
    setup(AH_DISK);m.mode=HANG;C(ah_identify(&m.port)==AH_TIMEOUT);C(m.relaxes==m.ops.poll_budget);
    C(ah_identify(&m.port)==AH_POISONED);C(ah_close(&m.port)==AH_BUSY);C(m.port.owns);
    setup(AH_DISK);m.mode=TFES;C(ah_identify(&m.port)==AH_DEVICE_ERROR);C(ah_identify(&m.port)==AH_POISONED);
    setup(AH_DISK);PREG(32)=0x80;C(ah_identify(&m.port)==AH_TIMEOUT&&m.issued==0);
    setup(AH_DISK);PREG(52)=4;C(ah_identify(&m.port)==AH_BUSY&&m.issued==0);
    setup(AH_DISK);PREG(40)=0x123; /* link active (negotiated speed ignored) */ C(ah_identify(&m.port)==AH_OK);
    PREG(40)=0x213;C(ah_identify(&m.port)==AH_NO_DEVICE&&m.issued==1);
    setup(AH_DISK);m.mode=STUCK;C(ah_close(&m.port)==AH_TIMEOUT&&m.port.owns);
    for(unsigned i=0;i<3;i++){unsigned f[]={NO_LBA48,BAD_CAP,ALT_SECT};setup(AH_DISK);m.mode=f[i];C(ah_identify(&m.port)==AH_UNSUPPORTED&&!m.port.ready);}
    setup(AH_CD);m.mode=OVERSIZE;C(ah_identify(&m.port)==AH_UNSUPPORTED);
    setup(AH_CD);m.mode=ATAPI_4K;C(ah_identify(&m.port)==AH_UNSUPPORTED);
}
struct cfgmock {uint32_t v[8][16];unsigned visit;struct ah_pci found;uint64_t base;};
static int cfgread(void *v,uint64_t addr,uint32_t *val){
    struct cfgmock *c=v;C(addr>=c->base+(12u<<20)&&addr<c->base+(13u<<20));
    if(((addr>>15)&31)!=3){*val=UINT32_MAX;return 0;}
    *val=c->v[(addr>>12)&7][(addr&0xfff)/4];return 0;
}
static int visit(void *v,const struct ah_pci *d){struct cfgmock*c=v;c->visit++;c->found=*d;return 1;}
static void msum(uint8_t*b){unsigned n=le(b+4);b[9]=0;unsigned s=0;for(unsigned i=0;i<n;i++)s+=b[i];b[9]=(uint8_t)(0u-s);}
static void pci(void){
    unsigned char b[76]={0};memcpy(b,"MCFG",4);b[8]=1;p32(b+4,60);p32(b+44,0x10000000);b[54]=12;b[55]=12;msum(b);
    struct ah_ecam r[2];size_t n=0;C(ah_mcfg(b,sizeof b,r,2,&n)==AH_OK&&n==1);
    struct cfgmock c;memset(&c,0,sizeof c);c.base=r[0].base;
    for(unsigned i=0;i<8;i++)c.v[i][0]=UINT32_MAX;
    c.v[0][0]=0x12348086;c.v[0][3]=0x800000;c.v[5][0]=0x29228086;c.v[5][2]=0x01060101;
    c.v[5][1]=6;c.v[5][9]=0x32000000;C(ah_pci_scan(r,cfgread,visit,&c)==AH_OK&&c.visit==1);
    C(c.found.bar5==0x32000000&&c.found.slot==3&&c.found.function==5&&c.found.bus==12&&c.found.enabled);
    c.visit=0;c.v[5][8]=4;C(ah_pci_scan(r,cfgread,visit,&c)==AH_OK&&!c.visit);
    c.v[5][8]=0;c.v[5][9]=0x1001;C(ah_pci_scan(r,cfgread,visit,&c)==AH_OK&&!c.visit);
    C(ah_mcfg(b,59,r,2,&n)==AH_BAD_HW&&n==0);b[23]++;C(ah_mcfg(b,sizeof b,r,2,&n)==AH_BAD_HW);b[23]--;
    b[36]=1;msum(b);C(ah_mcfg(b,sizeof b,r,2,&n)==AH_BAD_HW);b[36]=0;
    p32(b+4,76);memcpy(b+60,b+44,16);msum(b);C(ah_mcfg(b,sizeof b,r,2,&n)==AH_BAD_HW&&n==0);
    b[70]=14;b[71]=14;msum(b);C(ah_mcfg(b,sizeof b,r,1,&n)==AH_RANGE);
    C(ah_mcfg(b,sizeof b,r,2,&n)==AH_OK&&n==2);
}
int main(void){basic();faults();pci();printf("PASS host C17 mock DMA/PCI: %u assertions, coherent ownership emulated with separate RAM shadows\n",checks);return 0;}
