#include "w31fat.h"

enum { SEC=512, DIRSZ=32, ENDPER=16, F_LONG=15, F_VOLUME=8, F_DIR=16 };
typedef struct { uint32_t sec; unsigned off; int valid; } pos;
typedef struct { uint8_t raw[32]; pos p; int lfn; } slot;
typedef struct {
    uint16_t start;
    uint32_t cl, left, idx;
    int previous_lfn, stopped, have_sector;
    uint32_t cached_sector;
} iter;
/* v->io is the directory iterator's sector buffer, but another operation or a
 * callback may reuse it; callers never assume it survives nested operations. */
static void zero(uint8_t *p,size_t n){while(n--) *p++=0;}
static void copy(uint8_t *d,const uint8_t *s,size_t n){while(n--) *d++=*s++;}
static int same(const uint8_t *a,const uint8_t *b,size_t n){while(n--) if(*a++!=*b++) return 0;return 1;}
static uint16_t r16(const uint8_t *p){return (uint16_t)((uint16_t)p[0]|((uint16_t)p[1]<<8));}
static uint32_t r32(const uint8_t *p){return (uint32_t)r16(p)|((uint32_t)r16(p+2)<<16);}
static void w16(uint8_t *p,uint32_t x){p[0]=(uint8_t)x;p[1]=(uint8_t)(x>>8);}
static void w32(uint8_t *p,uint32_t x){w16(p,x);w16(p+2,x>>16);}
static int mounted(const w31f_volume *v){return v && v->mounted;}
static int rd(w31f_volume *v,uint32_t s,uint8_t *b){
    if(s>=v->total) return W31F_ECORRUPT;
    return v->dev.read(v->dev.ctx,v->base+s,b)?W31F_EIO:0;
}
static int wr(w31f_volume *v,uint32_t s,const uint8_t *b){
    if(!v->dev.write || v->blocked) return W31F_EROFS;
    if(s>=v->total) return W31F_ECORRUPT;
    v->cache_ok=0;
    if(v->dev.write(v->dev.ctx,v->base+s,b)){v->blocked=1;return W31F_EIO;}
    return 0;
}
static int flush(w31f_volume *v){
    if(v->dev.sync && v->dev.sync(v->dev.ctx)){v->blocked=1;return W31F_EIO;}
    return 0;
}
static int bytefat(w31f_volume *v,uint32_t off,uint8_t *b){
    uint32_t s=v->fat_start+off/SEC; int e;
    if(off/SEC>=v->fat_secs) return W31F_ECORRUPT;
    if(!v->cache_ok || v->cache_sector!=s){
        v->cache_ok=0; if((e=rd(v,s,v->cache)))return e;v->cache_sector=s;v->cache_ok=1;
    }
    *b=v->cache[off%SEC];return 0;
}
static uint32_t foff(const w31f_volume *v,uint32_t cl){return v->bits==12?cl+cl/2:cl*2;}
static int getfat(w31f_volume *v,uint32_t cl,uint32_t *val){
    uint8_t a,b;uint32_t off=foff(v,cl),x;int e;
    if(cl>v->last)return W31F_ECORRUPT;
    if((e=bytefat(v,off,&a))||(e=bytefat(v,off+1,&b)))return e;
    x=(uint32_t)a|((uint32_t)b<<8);
    *val=v->bits==12?((cl&1)?x>>4:x&4095):x;
    return 0;
}
static uint32_t stop(const w31f_volume *v){return v->bits==12?0xff8u:0xfff8u;}
static uint32_t term(const w31f_volume *v){return stop(v)+7;}
static int valid(const w31f_volume *v,uint32_t cl){return cl>=2 && cl<=v->last;}
/* 0 means EOC here; free, reserved and bad are NOT terminators in live chains. */
static int next(w31f_volume *v,uint32_t cl,uint32_t *n){
    uint32_t x;int e;
    if(!valid(v,cl))return W31F_ECORRUPT;
    if((e=getfat(v,cl,&x)))return e;
    if(x>=stop(v)){*n=0;return 0;}
    if(!valid(v,x))return W31F_ECORRUPT;
    *n=x;return 0;
}
static int setfat(w31f_volume *v,uint32_t cl,uint32_t val){
    uint32_t off,sec,idx,i,s,x;int e;uint8_t *a,*b;
    if(!valid(v,cl))return W31F_ECORRUPT;
    off=foff(v,cl);sec=off/SEC;idx=off%SEC;
    if(sec>=v->fat_secs || (idx==511 && sec+1>=v->fat_secs))return W31F_ECORRUPT;
    for(i=0;i<v->nfats;i++){
        s=v->fat_start+i*v->fat_secs+sec;
        if((e=rd(v,s,v->io)))return e;
        a=v->io+idx;
        if(idx==511){if((e=rd(v,s+1,v->io2)))return e;b=v->io2;}else b=a+1;
        x=(uint32_t)*a|((uint32_t)*b<<8);
        if(v->bits==12)x=cl&1?((x&15)|(val<<4)):((x&0xf000u)|(val&4095));
        else x=val;
        *a=(uint8_t)x;*b=(uint8_t)(x>>8);
        if((e=wr(v,s,v->io)))return e;
        if(idx==511 && (e=wr(v,s+1,v->io2)))return e;
    }
    return 0;
}
static int fat_headers(w31f_volume *v){
    uint32_t a,b;int e;
    if((e=getfat(v,0,&a))||(e=getfat(v,1,&b)))return e;
    if(a!=((term(v)&~255u)|v->media))return W31F_ECORRUPT;
    if(v->bits==12)return b>=stop(v)?0:W31F_ECORRUPT;
    if((b&0x3fffu)<0x3ff8u)return W31F_ECORRUPT;
    return ((b&0xc000u)!=0xc000u)?W31F_EROFS:0;
}
int w31f_mount(w31f_volume *v,const w31f_dev *dev,int part){
    uint64_t base=0,limit,sizefat,dataoff;
    uint32_t total,fat,root,rs,cs,tot16,tot32; uint8_t *p,t,spc,nf,media;int e;
    if(!v)return W31F_EINVAL;
    v->mounted=0;v->blocked=0;v->cache_ok=0;
    if(!dev || !dev->read || !dev->sectors || part< -1 || part>3)return W31F_EINVAL;
    v->dev.ctx=dev->ctx;v->dev.sectors=dev->sectors;v->dev.read=dev->read;
    v->dev.write=dev->write;v->dev.sync=dev->sync;v->dev.timestamp=dev->timestamp;limit=dev->sectors;
    if(dev->read(dev->ctx,0,v->io))return W31F_EIO;
    if(part>=0){
        if(r16(v->io+510)!=0xaa55u)return W31F_EFORMAT;
        p=v->io+446+16*part;t=p[4];
        if(!(t==1||t==4||t==6||t==14||t==0xefu))return W31F_EUNSUPPORTED;
        if(p[0]!=0 && p[0]!=0x80u)return W31F_EFORMAT;
        base=r32(p+8);limit=r32(p+12);
        if(!base || !limit || base>dev->sectors || limit>dev->sectors-base)return W31F_EFORMAT;
        if(dev->read(dev->ctx,base,v->io))return W31F_EIO;
    }
    p=v->io;
    if(r16(p+510)!=0xaa55u)return W31F_EFORMAT;
    if(r16(p+11)!=512)return W31F_EUNSUPPORTED;
    spc=p[13];rs=r16(p+14);nf=p[16];root=r16(p+17);fat=r16(p+22);media=p[21];
    if(!spc || (spc&(uint8_t)(spc-1u)) || spc>128 || !rs || !nf || nf>4)return W31F_EFORMAT;
    if(!fat || !root)return W31F_EUNSUPPORTED;
    if(media!=0xf0 && media<0xf8)return W31F_EFORMAT;
    tot16=r16(p+19);tot32=r32(p+32);total=tot16?tot16:tot32;
    if((tot16 && tot32 && tot16!=tot32) || !total || total>limit)return W31F_EFORMAT;
    dataoff=(uint64_t)rs+(uint64_t)nf*fat+(root+15u)/16u;
    if(dataoff>=total)return W31F_EFORMAT;
    cs=(total-(uint32_t)dataoff)/spc;
    if(!cs || cs>=65525)return W31F_EUNSUPPORTED;
    v->bits=(uint8_t)(cs<4085?12:16);
    sizefat=((uint64_t)(cs+2)*v->bits+7)/8;
    if(sizefat>(uint64_t)fat*SEC)return W31F_EFORMAT;
    v->base=base;v->total=total;v->spc=spc;v->nfats=nf;v->root_entries=root;
    v->fat_start=rs;v->fat_secs=fat;v->root_start=rs+nf*fat;
    v->data_start=(uint32_t)dataoff;v->clusters=cs;v->media=media;v->last=cs+1;
    /* The numerical identifiers for reserved/bad/EOC must never be allocated,
     * even on a volume whose last data clusters reach the reserved band. */
    if(v->last>=stop(v)-8)v->last=stop(v)-9;
    if((e=fat_headers(v)) && e!=W31F_EROFS)return e;
    v->blocked=(uint8_t)(e==W31F_EROFS);v->mounted=1;return 0;
}
static uint32_t lba(const w31f_volume *v,uint32_t cl){return v->data_start+(cl-2u)*v->spc;}
static uint32_t need(const w31f_volume *v,uint32_t bytes){
    uint32_t unit=(uint32_t)v->spc*SEC;return bytes/unit+(bytes%unit!=0);
}
/* Optional global ownership map. A bounded walk always terminates (including
 * corrupted media); repeated ownership is caught immediately during audit. */
static int chain(w31f_volume *v,uint32_t cl,int mark,uint32_t *len){
    uint32_t n=0,c=cl,anchor=cl,power=1,span=0;uint8_t m;int e;
    if(cl && !valid(v,cl))return W31F_ECORRUPT;
    while(c){
        if(++n>v->last-1u)return W31F_ECORRUPT;
        if(mark){m=(uint8_t)(1u<<(c&7));
          if(v->used[c>>3]&m)return W31F_ECORRUPT;
          v->used[c>>3]|=m;
        }
        if((e=next(v,c,&c)))return e;
        if(!mark && c){ /* Brent cycle detection; one FAT lookup per cluster. */
            if(c==anchor)return W31F_ECORRUPT;
            if(++span==power){anchor=c;power*=2;span=0;}
        }
    }
    *len=n;return 0;
}
static int namechar(unsigned ch){
    static const char other[]="$%'-_@~`!(){}^#&";size_t i;
    if((ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9'))return 1;
    for(i=0;other[i];i++)if(ch==(unsigned char)other[i])return 1;
    return 0;
}
static int shortname(const char *s,size_t len,uint8_t out[11]){
    size_t i,n=0;int ext=0;unsigned c;
    if(!len || len>12)return W31F_EINVAL;
    for(i=0;i<11;i++)out[i]=' ';
    for(i=0;i<len;i++){
        c=(unsigned char)s[i];if(c>='a'&&c<='z')c-='a'-'A';
        if(c=='.'){if(ext || !n || i+1==len)return W31F_EINVAL;ext=1;n=0;continue;}
        if(!namechar(c) || n>=(ext?3u:8u))return W31F_EINVAL;
        out[(ext?8u:0u)+n++]=(uint8_t)c;
    }
    /* DOS device names do not identify regular files in this API. */
    if((out[3]==' ' &&
        (same(out,(const uint8_t *)"CON",3)||same(out,(const uint8_t *)"PRN",3)||
         same(out,(const uint8_t *)"AUX",3)||same(out,(const uint8_t *)"NUL",3))) ||
       (out[4]==' ' && out[3]>='1' && out[3]<='9' &&
        (same(out,(const uint8_t *)"COM",3)||same(out,(const uint8_t *)"LPT",3))))
        return W31F_EINVAL;
    return 0;
}
static uint16_t firstcl(const uint8_t raw[32]){return r16(raw+26);}
static int dot(const uint8_t *p){
    unsigned i,k;if(p[0]!='.')return 0;k=p[1]=='.'?2:1;
    for(i=k;i<11;i++)if(p[i]!=' ')return 0;
    return (int)k;
}
static void decode(const uint8_t *p,w31f_entry *o){
    unsigned i,j=0;
    for(i=0;i<8&&p[i]!=' ';i++)o->name[j++]=(char)(!i&&p[i]==5?0xe5:p[i]);
    if(p[8]!=' '){o->name[j++]='.';for(i=8;i<11&&p[i]!=' ';i++)o->name[j++]=(char)p[i];}
    o->name[j]=0;o->attr=p[11];o->cluster=firstcl(p);o->size=r32(p+28);o->modified=r32(p+22);
}
static void iter0(iter *it,uint16_t start,uint32_t length){
    it->start=start;it->cl=start;it->left=length;it->idx=0;
    it->previous_lfn=0;it->stopped=0;it->have_sector=0;it->cached_sector=0;
}
static int iter_init(w31f_volume *v,iter *it,uint16_t start){
    uint32_t n=0;int e;
    if(start && (e=chain(v,start,0,&n)))return e;
    iter0(it,start,n);return 0;
}
/* Returns raw slots including deleted, marker 0, LFN, volume, dot entries;
 * p.valid==0 is EOF. Caller invalidates it->have_sector after other reads. */
static int iter_next(w31f_volume *v,iter *it,slot *s){
    uint32_t sec,capacity;unsigned off;int e;
    s->p.valid=0;if(it->stopped)return 0;
    if(!it->start){
        if(it->idx>=v->root_entries)return 0;
        sec=v->root_start+it->idx/ENDPER;
    }else{
        capacity=(uint32_t)v->spc*ENDPER;
        if(it->idx==capacity){
            if(it->left<=1)return 0;
            it->left--;it->idx=0;
            if((e=next(v,it->cl,&it->cl)))return e;
            if(!it->cl)return W31F_ECORRUPT;
        }
        sec=lba(v,it->cl)+it->idx/ENDPER;
    }
    off=(unsigned)(it->idx%ENDPER)*DIRSZ;it->idx++;
    if(!it->have_sector || it->cached_sector!=sec){
        if((e=rd(v,sec,v->io)))return e;
        it->have_sector=1;it->cached_sector=sec;
    }
    copy(s->raw,v->io+off,32);s->p.sec=sec;s->p.off=off;s->p.valid=1;
    s->lfn=it->previous_lfn;
    it->previous_lfn=s->raw[0]!=0xe5 && s->raw[11]==F_LONG;
    if(!s->raw[0])it->stopped=1;
    return 0;
}
static int live(const uint8_t *p){return p[0] && p[0]!=0xe5 && p[11]!=F_LONG && !(p[11]&F_VOLUME);}
static void storeslot(slot *dst,const slot *src){
    copy(dst->raw,src->raw,32);dst->p.sec=src->p.sec;dst->p.off=src->p.off;
    dst->p.valid=src->p.valid;dst->lfn=src->lfn;
}
static int find(w31f_volume *v,uint16_t dir,const uint8_t key[11],slot *got,slot *free_slot){
    iter it;slot s;int e;
    got->p.valid=0;if(free_slot)free_slot->p.valid=0;
    if((e=iter_init(v,&it,dir)))return e;
    for(;;){
        if((e=iter_next(v,&it,&s)))return e;
        if(!s.p.valid)return got->p.valid?0:W31F_ENOENT;
        if(!s.raw[0] || s.raw[0]==0xe5){
            /* Don't publish an alias immediately behind an orphan LFN run. */
            if(free_slot && !free_slot->p.valid && !s.lfn)storeslot(free_slot,&s);
            if(!s.raw[0])return got->p.valid?0:W31F_ENOENT;
        }else if(live(s.raw) && same(s.raw,key,11)){
            if(got->p.valid)return W31F_ECORRUPT;
            storeslot(got,&s);
        }
    }
}
static int sep(char c){return c=='/'||c=='\\';}
/* Paths anchored at root even without a leading slash. Repeated separators and
 * dot components rejected, no special DOS drive names or relative traversal. */
static int split(w31f_volume *v,const char *path,uint16_t *parent,uint8_t key[11],int *root){
    size_t n;unsigned depth=0;const char *q;char c;uint16_t dir=0;slot s;int e;
    if(!mounted(v)||!path)return W31F_EINVAL;
    if(sep(*path))path++;
    if(!*path){*root=1;*parent=0;return 0;}*root=0;
    for(;;){
        q=path;for(n=0;(c=*path)!=0&&!sep(c);n++,path++)if(n>=12)return W31F_EINVAL;
        if(++depth>W31F_DEPTH || (e=shortname(q,n,key)))return depth>W31F_DEPTH?W31F_EDEPTH:e;
        if(!c){*parent=dir;return 0;}
        path++;
        if(!*path)return W31F_EINVAL;
        if((e=find(v,dir,key,&s,0)))return e;
        if(!(s.raw[11]&F_DIR))return W31F_ENOTDIR;
        dir=firstcl(s.raw);if(!valid(v,dir))return W31F_ECORRUPT;
    }
}
static int lookup(w31f_volume *v,const char *path,slot *s,int *root){
    uint16_t dir;uint8_t key[11];int e=split(v,path,&dir,key,root);
    return e||*root?e:find(v,dir,key,s,0);
}
static int auditdir(w31f_volume *v,uint16_t dir,uint16_t parent,uint32_t n,unsigned depth){
    iter it;slot s;int e,k;uint32_t count=0,x;uint16_t c;
    if(depth>W31F_DEPTH)return W31F_EDEPTH;
    iter0(&it,dir,n);
    for(;;){
        if((e=iter_next(v,&it,&s)))return e;
        if(!s.p.valid){
            if(it.previous_lfn)return W31F_ECORRUPT;
            break;
        }
        if(dir && count<2){
            if(dot(s.raw)!=(int)count+1 || s.raw[11]!=F_DIR ||
               firstcl(s.raw)!=(count?parent:dir) || r32(s.raw+28)!=0)
                return W31F_ECORRUPT;
            count++;continue;
        }
        if(!s.raw[0] || s.raw[0]==0xe5){
            if(s.lfn)return W31F_ECORRUPT;
            if(!s.raw[0])break;
            continue;
        }
        if(s.raw[11]==F_LONG)continue;
        if(s.raw[11]&F_VOLUME){
            if(dir || (s.raw[11]&F_DIR) || firstcl(s.raw) || r32(s.raw+28))
                return W31F_ECORRUPT;
            continue;
        }
        k=dot(s.raw);
        if(k || s.raw[11]&0xc0u)return W31F_ECORRUPT;
        c=firstcl(s.raw);
        if((e=chain(v,c,1,&x)))return e;
        if(s.raw[11]&F_DIR){
            if(!c || r32(s.raw+28))return W31F_ECORRUPT;
            if((e=auditdir(v,c,dir,x,depth+1)))return e;
            it.have_sector=0;
        }else if(x!=need(v,r32(s.raw+28)))return W31F_ECORRUPT;
    }
    return dir && count<2?W31F_ECORRUPT:0;
}
static int audit(w31f_volume *v,uint32_t *free_count){
    uint32_t i,j,x,freec=0;int e;
    if(!mounted(v))return W31F_EINVAL;
    v->cache_ok=0;
    if((e=fat_headers(v)))return e;
    for(i=0;i<v->fat_secs && v->nfats>1;i++){
        if((e=rd(v,v->fat_start+i,v->io)))return e;
        for(j=1;j<v->nfats;j++){
            if((e=rd(v,v->fat_start+j*v->fat_secs+i,v->io2)))return e;
            if(!same(v->io,v->io2,SEC))return W31F_ECORRUPT;
        }
    }
    zero(v->used,(v->last>>3)+1u);
    if((e=auditdir(v,0,0,0,0)))return e;
    for(i=2;i<=v->last;i++){
        if((e=getfat(v,i,&x)))return e;
        if(!(v->used[i>>3]&(1u<<(i&7)))){
            if(x==0)freec++;
            else if(x!=stop(v)-1u)return W31F_ECORRUPT;
        }
    }
    if(free_count)*free_count=freec;
    return 0;
}
int w31f_check(w31f_volume *v){return audit(v,0);}
int w31f_stat(w31f_volume *v,const char *path,w31f_entry *out){
    slot s;int e,root;
    if(!out)return W31F_EINVAL;
    if((e=lookup(v,path,&s,&root)))return e;
    if(root){
        out->name[0]='/';out->name[1]=0;out->attr=F_DIR;out->cluster=0;out->size=0;out->modified=0;
    }else decode(s.raw,out);
    return 0;
}
int w31f_list(w31f_volume *v,const char *path,w31f_visit visit,void *ctx){
    iter it;slot s;int e,root;uint16_t c=0;w31f_entry ent;
    if(!visit)return W31F_EINVAL;
    if((e=lookup(v,path,&s,&root)))return e;
    if(!root){
        if(!(s.raw[11]&F_DIR))return W31F_ENOTDIR;
        c=firstcl(s.raw);if(!valid(v,c))return W31F_ECORRUPT;
    }
    if((e=iter_init(v,&it,c)))return e;
    for(;;){
        if((e=iter_next(v,&it,&s)))return e;
        if(!s.p.valid || !s.raw[0])return 0;
        if(live(s.raw) && !dot(s.raw)){decode(s.raw,&ent);visit(ctx,&ent);}
    }
}
int w31f_read(w31f_volume *v,const char *path,uint32_t offset,void *dst,size_t cap,size_t *nr){
    uint32_t c,n,sz,unit,skip,ofs,remain,secoff;
    size_t take;uint8_t *d=(uint8_t *)dst;slot s;int e,root;
    if(!nr)return W31F_EINVAL;
    *nr=0;if(!dst && cap)return W31F_EINVAL;
    if((e=lookup(v,path,&s,&root)))return e;
    if(root || s.raw[11]&F_DIR)return W31F_EISDIR;
    sz=r32(s.raw+28);c=firstcl(s.raw);
    if((e=chain(v,c,0,&n)))return e;
    if(n!=need(v,sz))return W31F_ECORRUPT;
    if(offset>=sz || !cap)return 0;
    remain=sz-offset;
    if(cap<remain)remain=(uint32_t)cap;
    unit=(uint32_t)v->spc*SEC;skip=offset/unit;ofs=offset%unit;
    while(skip--){if((e=next(v,c,&c)))return e;}
    while(remain){
        if(!valid(v,c))return W31F_ECORRUPT;
        secoff=ofs%SEC;
        if((e=rd(v,lba(v,c)+ofs/SEC,v->io)))return e;
        take=SEC-secoff;if(take>remain)take=remain;
        copy(d+*nr,v->io+secoff,take);
        *nr+=take;remain-=(uint32_t)take;ofs+=(uint32_t)take;
        if(ofs==unit && remain){if((e=next(v,c,&c)))return e;ofs=0;}
    }
    return 0;
}
static int writable(w31f_volume *v,uint32_t *freec){
    if(!mounted(v))return W31F_EINVAL;
    if(!v->dev.write || v->blocked)return W31F_EROFS;
    return audit(v,freec);
}
static uint32_t stamp(w31f_volume *v){return v->dev.timestamp?v->dev.timestamp(v->dev.ctx):0x00210000u;}
static void makeent(uint8_t raw[32],const uint8_t name[11],uint8_t attr,uint16_t cl,
                    uint32_t size,uint32_t time){
    zero(raw,32);copy(raw,name,11);raw[11]=attr;w32(raw+14,time);w16(raw+18,time>>16);
    w32(raw+22,time);w16(raw+26,cl);w32(raw+28,size);
}
static int putslot(w31f_volume *v,pos p,const uint8_t *raw){
    int e;if(!p.valid || p.off>480 || p.off%32)return W31F_ECORRUPT;
    if((e=rd(v,p.sec,v->io)))return e;
    copy(v->io+p.off,raw,32);return wr(v,p.sec,v->io);
}
static int alloc1(w31f_volume *v,uint32_t *hint,uint32_t *out){
    uint32_t x,c;int e;
    for(c=*hint;c<=v->last;c++){
        if((e=getfat(v,c,&x)))return e;
        if(!x){
            if((e=setfat(v,c,term(v))))return e;
            *hint=c+1;*out=c;return 0;
        }
    }
    return W31F_ENOSPC;
}
static int fillcluster(w31f_volume *v,uint32_t c,const uint8_t *data,uint32_t len){
    uint32_t i,n;int e;
    for(i=0;i<v->spc;i++){
        n=len>SEC?SEC:len;
        if(n==SEC){if((e=wr(v,lba(v,c)+i,data)))return e;}
        else{zero(v->io,SEC);if(n)copy(v->io,data,n);
             if((e=wr(v,lba(v,c)+i,v->io)))return e;}
        if(n){data+=n;len-=n;}
    }
    return 0;
}
static int release(w31f_volume *v,uint32_t c){
    uint32_t n,x=0;int e;
    while(c){
        if(++x>v->last-1u)return W31F_ECORRUPT;
        if((e=next(v,c,&n)) || (e=setfat(v,c,0)))return e;
        c=n;
    }
    return 0;
}
/* When consuming a 0x00 end marker, create the next terminator BEFORE
 * publishing this entry. Stale bytes beyond the original end stay invisible. */
static int after_end(w31f_volume *v,uint16_t dir,pos p){
    uint32_t sec=p.sec,idx=p.off/32,cl,n,base;int e;
    if(!dir){
        if((sec-v->root_start)*16+idx+1>=v->root_entries)return 0;
    }
    if(idx==15){
        idx=0;
        if(dir){
            cl=(sec-v->data_start)/v->spc+2;
            base=lba(v,cl);
            if(sec-base+1==v->spc){
                if((e=next(v,cl,&n)))return e;
                if(!n)return 0;
                sec=lba(v,n);
            }else sec++;
        }else sec++;
    }else idx++;
    if((e=rd(v,sec,v->io)))return e;
    if(!v->io[idx*32])return 0;
    v->io[idx*32]=0;return wr(v,sec,v->io);
}
static int reserveslot(w31f_volume *v,uint16_t dir,slot *s,uint32_t *hint){
    uint32_t c=dir,n,newcl;int e;
    if(s->p.valid)return s->raw[0]?0:after_end(v,dir,s->p);
    if(!dir)return W31F_ENOSPC;
    do{
        if((e=next(v,c,&n)))return e;
        if(n)c=n;
    }while(n);
    if((e=alloc1(v,hint,&newcl))||(e=fillcluster(v,newcl,0,0))||(e=flush(v)))return e;
    if((e=setfat(v,c,newcl)))return e;
    s->p.sec=lba(v,newcl);s->p.off=0;s->p.valid=1;return 0;
}
static int muterr(w31f_volume *v,int e){if(e)v->blocked=1;return e;}
int w31f_put(w31f_volume *v,const char *path,const void *data,uint32_t len,
             enum w31f_put_mode mode){
    uint16_t dir,old=0;uint8_t key[11],raw[32];slot hit,free_s;int e,root,exists;
    uint32_t freec,how,n,first=0,c,prev=0,hint=2,remaining=len,unit,tm;
    const uint8_t *p=(const uint8_t *)data;
    if((len&&!data) || (mode!=W31F_CREATE&&mode!=W31F_REPLACE&&mode!=W31F_UPSERT))
        return W31F_EINVAL;
    if((e=writable(v,&freec)) || (e=split(v,path,&dir,key,&root)))return e;
    if(root)return W31F_EISDIR;
    e=find(v,dir,key,&hit,&free_s);if(e&&e!=W31F_ENOENT)return e;exists=!e;
    if(exists){
        if(hit.raw[11]&F_DIR)return W31F_EISDIR;
        if(mode==W31F_CREATE)return W31F_EEXIST;
        if(hit.raw[11]&W31F_ATTR_RDONLY)return W31F_EROFS;
        old=firstcl(hit.raw);copy(raw,hit.raw,32);
    }else{
        if(mode==W31F_REPLACE)return W31F_ENOENT;
        if(!free_s.p.valid && !dir)return W31F_ENOSPC;
    }
    how=need(v,len);
    if((uint64_t)how+(!exists && !free_s.p.valid?1u:0u)>freec)return W31F_ENOSPC;
    tm=stamp(v);unit=(uint32_t)v->spc*SEC;
    while(remaining){
        n=remaining>unit?unit:remaining;
        if((e=alloc1(v,&hint,&c)) || (e=fillcluster(v,c,p,n)))return muterr(v,e);
        if(prev){if((e=setfat(v,prev,c)))return muterr(v,e);}else first=c;
        prev=c;p+=n;remaining-=n;
    }
    if(!exists){
        if((e=reserveslot(v,dir,&free_s,&hint)))return muterr(v,e);
        makeent(raw,key,W31F_ATTR_ARCHIVE,(uint16_t)first,len,tm);
    }else{raw[11]|=W31F_ATTR_ARCHIVE;w32(raw+22,tm);w16(raw+26,first);w32(raw+28,len);}
    if((e=flush(v)) || (e=putslot(v,exists?hit.p:free_s.p,raw)) ||
       (e=flush(v)) || (e=release(v,old)) || (e=flush(v)))return muterr(v,e);
    return 0;
}
int w31f_mkdir(w31f_volume *v,const char *path){
    static const uint8_t self[11]={'.',' ',' ',' ',' ',' ',' ',' ',' ',' ',' '};
    static const uint8_t up[11]={'.','.',' ',' ',' ',' ',' ',' ',' ',' ',' '};
    uint16_t dir;uint8_t key[11],raw[32];slot s,free_s;int e,root;
    uint32_t freec,first,hint=2,tm;
    if((e=writable(v,&freec)) || (e=split(v,path,&dir,key,&root)))return e;
    if(root)return W31F_EEXIST;
    e=find(v,dir,key,&s,&free_s);if(!e)return W31F_EEXIST;
    if(e!=W31F_ENOENT)return e;
    if((!free_s.p.valid&&!dir) || freec<1u+(free_s.p.valid?0u:1u))return W31F_ENOSPC;
    tm=stamp(v);
    if((e=alloc1(v,&hint,&first)) || (e=fillcluster(v,first,0,0)))return muterr(v,e);
    zero(v->io,SEC);makeent(v->io,self,F_DIR,(uint16_t)first,0,tm);
    makeent(v->io+32,up,F_DIR,dir,0,tm);
    if((e=wr(v,lba(v,first),v->io)) || (e=reserveslot(v,dir,&free_s,&hint)))return muterr(v,e);
    makeent(raw,key,F_DIR,(uint16_t)first,0,tm);
    if((e=flush(v)) || (e=putslot(v,free_s.p,raw)) || (e=flush(v)))return muterr(v,e);
    return 0;
}
static int remove1(w31f_volume *v,const char *path,int dirs){
    slot s,t;iter it;int e,root;uint16_t c;
    if((e=writable(v,0)) || (e=lookup(v,path,&s,&root)))return e;
    if(root)return W31F_EISDIR;
    if(s.lfn)return W31F_ELFN;
    if(s.raw[11]&W31F_ATTR_RDONLY)return W31F_EROFS;
    c=firstcl(s.raw);
    if(s.raw[11]&F_DIR){
        if(!dirs)return W31F_EISDIR;
        if((e=iter_init(v,&it,c)))return e;
        for(;;){if((e=iter_next(v,&it,&t)))return e;
            if(!t.p.valid || !t.raw[0])break;
            if(live(t.raw) && !dot(t.raw))return W31F_ENOTEMPTY;
        }
    }else if(dirs)return W31F_ENOTDIR;
    s.raw[0]=0xe5;
    if((e=putslot(v,s.p,s.raw)) || (e=flush(v)) || (e=release(v,c)) ||
       (e=flush(v)))return muterr(v,e);
    return 0;
}
int w31f_unlink(w31f_volume *v,const char *p){return remove1(v,p,0);}
int w31f_rmdir(w31f_volume *v,const char *p){return remove1(v,p,1);}
int w31f_rename(w31f_volume *v,const char *path,const char *newname){
    uint16_t dir;uint8_t old[11],key[11];slot s,other;int e,root;size_t n=0;
    if(!newname)return W31F_EINVAL;
    while(newname[n] && n<13)n++;
    if((e=shortname(newname,n,key)) || (e=writable(v,0)) ||
       (e=split(v,path,&dir,old,&root)))return e;
    if(root)return W31F_EISDIR;
    if((e=find(v,dir,old,&s,0)))return e;
    if(same(old,key,11))return 0;
    if(s.lfn)return W31F_ELFN;
    if(s.raw[11]&W31F_ATTR_RDONLY)return W31F_EROFS;
    e=find(v,dir,key,&other,0);if(!e)return W31F_EEXIST;
    if(e!=W31F_ENOENT)return e;
    copy(s.raw,key,11);s.raw[12]=0;
    if((e=putslot(v,s.p,s.raw)) || (e=flush(v)))return muterr(v,e);
    return 0;
}
const char *w31f_strerror(int e){
    static const char *const msg[]={"ok","invalid argument or DOS 8.3 name","device I/O error",
    "invalid FAT boot record or volume bounds","unsupported volume/layout","inconsistent FAT volume",
    "not found","already exists","read-only or dirty volume/file","disk or directory full",
    "not a directory","is a directory","directory not empty","directory depth limit",
    "cannot change an entry with a long filename"};
    return e>=0 && (size_t)e<sizeof(msg)/sizeof(msg[0])?msg[e]:"unknown FAT error";
}
