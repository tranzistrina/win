#include "pci_ahci.h"
static uint16_t ld16(const uint8_t *p){return (uint16_t)(p[0]|(unsigned)p[1]<<8);}
static uint32_t ld32(const uint8_t *p){return ld16(p)|(uint32_t)ld16(p+2)<<16;}
static uint64_t ld64(const uint8_t *p){return ld32(p)|(uint64_t)ld32(p+4)<<32;}
static int valid(const struct ah_ecam *r){
    return r->base && !(r->base&0xfffffu) && r->first_bus<=r->last_bus &&
        r->base<=UINT64_MAX-(((uint64_t)r->last_bus<<20)|0xfffffu);
}
enum ah_result ah_mcfg(const void *v,size_t n,struct ah_ecam *out,size_t cap,size_t *num){
    if(!num)return AH_BAD_ARG;
    *num=0;
    if(!v||!out||n<44)return AH_BAD_ARG;
    const uint8_t *b=v;if(b[0]!='M'||b[1]!='C'||b[2]!='F'||b[3]!='G')return AH_BAD_HW;
    uint32_t len=ld32(b+4);
    if(b[8]!=1||len<60||len>n||(len-44u)%16u||ld64(b+36))return AH_BAD_HW;
    size_t k=(len-44u)/16u;if(k>cap||k>256)return AH_RANGE;
    unsigned sum=0;for(size_t i=0;i<len;i++)sum+=b[i];if(sum&255u)return AH_BAD_HW;
    for(size_t i=0;i<k;i++){
        const uint8_t *p=b+44+16*i;struct ah_ecam r={ld64(p),ld16(p+8),p[10],p[11]};
        if(!valid(&r)||ld32(p+12))return AH_BAD_HW;
        uint64_t lo=r.base+((uint64_t)r.first_bus<<20),hi=r.base+(((uint64_t)r.last_bus<<20)|0xfffffu);
        for(size_t j=0;j<i;j++){
            const struct ah_ecam *q=out+j;
            if(q->segment==r.segment&&q->first_bus<=r.last_bus&&r.first_bus<=q->last_bus)return AH_BAD_HW;
            if(q->base+((uint64_t)q->first_bus<<20)<=hi&&lo<=q->base+(((uint64_t)q->last_bus<<20)|0xfffffu))return AH_BAD_HW;
        }
        out[i]=r;
    }
    *num=k;return AH_OK;
}
enum ah_result ah_pci_scan(const struct ah_ecam *r,ah_cfg32 cfg,ah_pci_visit visit,void *ctx){
    if(!r||!cfg||!visit||!valid(r))return AH_BAD_ARG;
    for(unsigned b=r->first_bus;b<=r->last_bus;b++)for(unsigned d=0;d<32;d++){
        unsigned last=0;
        for(unsigned f=0;f<=last;f++){
            uint64_t a=r->base+((uint64_t)b<<20)+((uint64_t)d<<15)+((uint64_t)f<<12);
            uint32_t id,hdr,cl,cmd,bar;
            if(cfg(ctx,a,&id))return AH_BAD_HW;
            if((id&0xffffu)==0xffffu)continue;
            if(cfg(ctx,a+12,&hdr))return AH_BAD_HW;
            if(!f&&(hdr&0x800000u))last=7;
            if(((hdr>>16)&0x7fu)!=0u)continue;
            if(cfg(ctx,a+8,&cl))return AH_BAD_HW;
            if((cl>>8)!=0x010601u)continue;
            /* Reject BAR5 when it is actually BAR4's 64-bit high half. */
            unsigned j;
            for(j=0;j<5;j++){
                if(cfg(ctx,a+0x10+4*j,&bar))return AH_BAD_HW;
                if((bar&7u)==4u)j++;
            }
            if(j!=5)continue;
            if(cfg(ctx,a+0x24,&bar)||cfg(ctx,a+4,&cmd))return AH_BAD_HW;
            if((bar&15u)||!bar||bar==0xfffffff0u)continue;
            struct ah_pci p={ (uint64_t)bar,r->segment,(uint16_t)id,(uint16_t)(id>>16),
                 (uint8_t)b,(uint8_t)d,(uint8_t)f,(uint8_t)((cmd&6)==6)};
            if(visit(ctx,&p))return AH_OK;
        }
    }
    return AH_OK;
}
