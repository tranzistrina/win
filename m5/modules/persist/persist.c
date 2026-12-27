#include "persist.h"

#define FORMAT_VERSION 1u
/* All unused bytes are zero, both headers independently CRC-protected. */
static const uint8_t disk_magic[8]={'I','N','H','P','S','T','0','1'};
static const uint8_t bank_magic[8]={'I','N','H','S','N','P','0','1'};
static uint32_t get32(const uint8_t *p){
    return (uint32_t)p[0] | ((uint32_t)p[1]<<8) | ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24);
}
static uint64_t get64(const uint8_t *p){return (uint64_t)get32(p)|((uint64_t)get32(p+4)<<32);}
static void put32(uint8_t *p,uint32_t n){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(n>>(8*i));}
static void put64(uint8_t *p,uint64_t n){put32(p,(uint32_t)n);put32(p+4,(uint32_t)(n>>32));}
static void cp(uint8_t *p,const uint8_t *q,size_t n){for(size_t i=0;i<n;++i)p[i]=q[i];}
static void zero(uint8_t *p,size_t n){for(size_t i=0;i<n;++i)p[i]=0;}
static int equal(const uint8_t *a,const uint8_t *b,size_t n){for(size_t i=0;i<n;++i)if(a[i]!=b[i])return 0;return 1;}
static int zeros(const uint8_t *p,size_t n){for(size_t i=0;i<n;++i)if(p[i])return 0;return 1;}
/* Reflected CRC-32/ISO-HDLC, polynomial 0xedb88320. Incremental raw state.
   Error detection, not authentication or protection against a maliciously
   manufactured clone of the marker. */
static uint32_t crc(uint32_t state,const uint8_t *p,size_t n){
    for(size_t i=0;i<n;++i){
        state^=p[i];
        for(unsigned b=0;b<8;++b)state=(state>>1)^(0xedb88320u&(0u-(state&1u)));
    }
    return state;
}
static uint32_t checksum(const uint8_t *p,size_t n){return ~crc(UINT32_MAX,p,n);}
static int header_crc(const uint8_t *p){return get32(p+508)==checksum(p,508);}
static uint64_t base(const persist_store *s,unsigned bank){return 1u+(uint64_t)bank*(s->payload_sectors+1u);}
static persist_status identity(persist_store *s){
    if(s->dev.sectors!=s->total_sectors)return PERSIST_GEOMETRY;
    uint8_t *p=s->block;
    if(s->dev.read(s->dev.ctx,0,p))return PERSIST_IO;
    if(!equal(p,disk_magic,8) || !equal(p+24,s->id,PERSIST_ID_BYTES))return PERSIST_IDENTITY;
    if(!header_crc(p) || !zeros(p+40,468))return PERSIST_CORRUPT;
    if(get32(p+8)!=FORMAT_VERSION || get32(p+12)!=PERSIST_SECTOR ||
       get32(p+16)!=s->total_sectors || get32(p+20)!=s->payload_sectors)return PERSIST_GEOMETRY;
    return PERSIST_OK;
}
typedef struct {uint64_t generation;uint32_t checksum;unsigned valid;} bank_header;
static persist_status metadata(persist_store *s,unsigned bank,bank_header *h){
    const uint8_t *b=s->block;
    h->valid=0;h->generation=0;h->checksum=0;
    if(s->dev.read(s->dev.ctx,base(s,bank),s->block))return PERSIST_IO;
    if(!equal(b,bank_magic,8) || !header_crc(b) || get32(b+8)!=FORMAT_VERSION ||
       get32(b+12)!=bank || !equal(b+16,s->id,PERSIST_ID_BYTES) ||
       get32(b+32)!=s->total_sectors || get32(b+36)!=s->payload_sectors ||
       !zeros(b+52,456) || !get64(b+40))return PERSIST_OK; /* incomplete bank */
    h->generation=get64(b+40); h->checksum=get32(b+48);h->valid=1;
    return PERSIST_OK;
}
static persist_status payload(persist_store *s,unsigned bank,bank_header *h,uint8_t *out){
    if(!h->valid)return PERSIST_OK;
    uint64_t first=base(s,bank)+1;
    uint32_t state=UINT32_MAX;
    for(uint32_t i=0;i<s->payload_sectors;++i){
        if(s->dev.read(s->dev.ctx,first+i,s->block))return PERSIST_IO;
        state=crc(state,s->block,PERSIST_SECTOR);
        if(out)cp(out+(size_t)i*PERSIST_SECTOR,s->block,PERSIST_SECTOR);
    }
    if(~state!=h->checksum)h->valid=0;
    return PERSIST_OK;
}
static persist_status open_mode(persist_store *s,const persist_device *d,
                            const uint8_t id[PERSIST_ID_BYTES],uint32_t total,uint32_t count,int writable){
    if(!s)return PERSIST_ARGUMENT;
    s->live=0;s->blocked=1;
    if(!d || !id || zeros(id,PERSIST_ID_BYTES) || !d->read)return PERSIST_ARGUMENT;
    if(writable&&(!d->write || !d->flush))return PERSIST_READ_ONLY;
    if(!count || count>PERSIST_MAX_PAYLOAD_SECTORS ||
       total<3u+2u*count || total!=d->sectors)return PERSIST_GEOMETRY;
    s->dev=*d;if(!writable){s->dev.write=NULL;s->dev.flush=NULL;}s->payload_sectors=count;s->total_sectors=total;cp(s->id,id,PERSIST_ID_BYTES);
    persist_status e=identity(s);
    if(e!=PERSIST_OK)return e;
    bank_header h[2];
    for(unsigned b=0;b<2;++b){
        e=metadata(s,b,&h[b]);if(e!=PERSIST_OK)return e;
        e=payload(s,b,&h[b],NULL);if(e!=PERSIST_OK)return e;
    }
    if(!h[0].valid&&!h[1].valid)return PERSIST_CORRUPT;
    if(h[0].valid&&h[1].valid){
        if(h[0].generation==h[1].generation)return PERSIST_AMBIGUOUS;
        /* Valid transactions use consecutive generations. A far-apart pair
           may indicate a manually merged/rolled-back image: do not modify it. */
        uint64_t lo=h[0].generation<h[1].generation?h[0].generation:h[1].generation;
        uint64_t hi=h[0].generation>h[1].generation?h[0].generation:h[1].generation;
        if(hi-lo!=1)return PERSIST_AMBIGUOUS;
    }
    unsigned a=h[1].valid&&(!h[0].valid||h[1].generation>h[0].generation)?1u:0u;
    s->generation=h[a].generation;s->active_crc=h[a].checksum;
    s->active_bank=a;s->live=1;s->blocked=0;
    return PERSIST_OK;
}
persist_status persist_open(persist_store*s,const persist_device*d,const uint8_t id[PERSIST_ID_BYTES],
                            uint32_t total,uint32_t count){
    return open_mode(s,d,id,total,count,1);
}
persist_status persist_open_readonly(persist_store*s,const persist_device*d,const uint8_t id[PERSIST_ID_BYTES],
                            uint32_t total,uint32_t count){
    return open_mode(s,d,id,total,count,0);
}
static persist_status revalidate(persist_store *s){
    persist_status e=identity(s);
    if(e!=PERSIST_OK)return e;
    bank_header h;
    e=metadata(s,s->active_bank,&h);
    if(e!=PERSIST_OK)return e;
    if(!h.valid||h.generation!=s->generation||h.checksum!=s->active_crc)return PERSIST_STATE;
    return PERSIST_OK;
}
static persist_status failure(persist_store*s,persist_status e){s->blocked=1;return e;}
static int sized(persist_store*s,size_t n){return n==(size_t)s->payload_sectors*PERSIST_SECTOR;}
persist_status persist_load(persist_store*s,void*dst,size_t n){
    if(!s||!dst)return PERSIST_ARGUMENT;
    if(!s->live||s->blocked)return PERSIST_STATE;
    if(!sized(s,n))return PERSIST_ARGUMENT;
    persist_status e=revalidate(s);if(e!=PERSIST_OK)return failure(s,e);
    bank_header h={s->generation,s->active_crc,1};
    e=payload(s,s->active_bank,&h,dst);
    if(e!=PERSIST_OK)return failure(s,e);
    if(!h.valid)return failure(s,PERSIST_CORRUPT);
    return PERSIST_OK;
}
persist_status persist_commit(persist_store*s,const void*input,size_t n){
    if(!s||!input)return PERSIST_ARGUMENT;
    if(!s->live||s->blocked)return PERSIST_STATE;
    if(!sized(s,n))return PERSIST_ARGUMENT;
    if(!s->dev.write||!s->dev.flush)return PERSIST_READ_ONLY;
    if(s->generation==UINT64_MAX)return PERSIST_LIMIT;
    persist_status st=revalidate(s);if(st!=PERSIST_OK)return failure(s,st);
    /* Confirm that the currently committed bank remains readable before
       discarding the older fallback. This also fails safely on corruption. */
    bank_header h={s->generation,s->active_crc,1};
    st=payload(s,s->active_bank,&h,NULL);
    if(st!=PERSIST_OK)return failure(s,st);
    if(!h.valid)return failure(s,PERSIST_CORRUPT);
    const uint8_t*src=input;
    unsigned b=1u-s->active_bank;
    uint64_t first=base(s,b),generation=s->generation+1;
    /* 1: erase inactive commit record and durably order that erase. */
    zero(s->block,PERSIST_SECTOR);
    if(s->dev.write(s->dev.ctx,first,s->block)||s->dev.flush(s->dev.ctx))return failure(s,PERSIST_IO);
    /* 2: write only the inactive payload, then durably order the whole bank. */
    uint32_t state=UINT32_MAX;
    for(uint32_t i=0;i<s->payload_sectors;++i){
        cp(s->block,src+(size_t)i*PERSIST_SECTOR,PERSIST_SECTOR);
        state=crc(state,s->block,PERSIST_SECTOR);
        if(s->dev.write(s->dev.ctx,first+i+1u,s->block))return failure(s,PERSIST_IO);
    }
    if(s->dev.flush(s->dev.ctx))return failure(s,PERSIST_IO);
    uint32_t value=~state;
    /* 3: publish the new fully checksummed generation, then flush metadata. */
    zero(s->block,PERSIST_SECTOR);cp(s->block,bank_magic,8);
    put32(s->block+8,FORMAT_VERSION);put32(s->block+12,b);cp(s->block+16,s->id,PERSIST_ID_BYTES);
    put32(s->block+32,s->total_sectors);put32(s->block+36,s->payload_sectors);
    put64(s->block+40,generation);put32(s->block+48,value);put32(s->block+508,checksum(s->block,508));
    if(s->dev.write(s->dev.ctx,first,s->block)||s->dev.flush(s->dev.ctx))return failure(s,PERSIST_IO);
    s->generation=generation;s->active_bank=b;s->active_crc=value;
    return PERSIST_OK;
}
const char*persist_status_name(persist_status e){
    switch(e){
    case PERSIST_OK:return "ok";case PERSIST_ARGUMENT:return "invalid argument";
    case PERSIST_READ_ONLY:return "write/flush unavailable";case PERSIST_IDENTITY:return "wrong dedicated disk marker";
    case PERSIST_GEOMETRY:return "wrong disk geometry";case PERSIST_CORRUPT:return "corrupted snapshot";
    case PERSIST_IO:return "device I/O";case PERSIST_STATE:return "closed/blocked/changed store";
    case PERSIST_LIMIT:return "generation exhausted";case PERSIST_AMBIGUOUS:return "ambiguous snapshots";
    default:return "unknown";
    }
}
