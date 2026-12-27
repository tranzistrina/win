#include "ne.h"

static uint16_t u16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}
static uint32_t u32(const uint8_t *p) {
    return (uint32_t)u16(p) | ((uint32_t)u16(p + 2) << 16);
}
static void put16(uint8_t *p, uint16_t x) {
    p[0] = (uint8_t)x; p[1] = (uint8_t)(x >> 8);
}
static int fits(size_t pos, size_t count, size_t end) {
    return pos <= end && count <= end - pos;
}
static size_t minz(size_t a, size_t b) { return a < b ? a : b; }
static ne_status fail(ne_error *e, ne_status k, size_t off, uint16_t seg) {
    if (e) { e->code=k; e->file_off=off; e->segment=seg; }
    return k;
}
static uint32_t size64(uint16_t s) { return s ? s : UINT32_C(65536); }
static int same(ne_view a, ne_view b) {
    size_t i;
    if (a.n != b.n) return 0;
    for (i=0;i<a.n;i++) if (a.p[i]!=b.p[i]) return 0;
    return 1;
}
static int pstr(const ne_image *im, size_t p, size_t end, ne_view *v) {
    if (!fits(p,1,end)) return 0;
    size_t n=im->file.p[p++];
    if (!n || !fits(p,n,end)) return 0;
    v->p=im->file.p+p; v->n=n; return 1;
}

/* Validate all bundles in linear time; lookup walks to the requested bundle. */
static ne_status entries_scan(const ne_image *im, uint16_t wanted,
                              ne_entry *out, uint16_t *total, ne_error *err) {
    size_t p=im->entries.begin, end=im->entries.end;
    unsigned ordinal=0;
    if (p==end) {
        if (total) *total=0;
        return wanted ? NE_E_NOT_FOUND : NE_OK;
    }
    while (p<end) {
        unsigned n=im->file.p[p++];
        if (!n) {
            if (total) *total=(uint16_t)ordinal;
            return wanted ? NE_E_NOT_FOUND : NE_OK;
        }
        if (!fits(p,1,end)) return fail(err,NE_E_RANGE,p,0);
        unsigned type=im->file.p[p++], width=type==255 ? 6 : (type ? 3 : 0);
        if (ordinal+n>NE_MAX_ENTRIES) return fail(err,NE_E_LIMIT,p-2,0);
        if (!fits(p,n*width,end)) return fail(err,NE_E_RANGE,p,0);
        for (unsigned j=0;j<n;j++,p+=width) {
            unsigned k=++ordinal;
            if (!width) {
                if (k==wanted) return NE_E_NOT_FOUND;
                continue;
            }
            if (wanted && wanted!=k) continue;
            const uint8_t *q=im->file.p+p;
            uint16_t seg=type==255 ? q[3] : (uint16_t)type;
            uint16_t off=u16(q+(type==255 ? 4 : 1));
            if (type==255 && u16(q+1)!=0x3fcd)
                return fail(err,NE_E_LAYOUT,p+1,seg);
            if (type!=254 && (!seg || seg>im->segment_count ||
                              off>=im->segments[seg-1].mem_len))
                return fail(err,NE_E_LAYOUT,p,seg);
            if (wanted) {
                out->ordinal=(uint16_t)k; out->segment=type==254 ? 0 : seg;
                out->offset=off; out->flags=q[0]; out->movable=(type==255);
                out->constant=(type==254);
                return NE_OK;
            }
        }
    }
    return fail(err,NE_E_LAYOUT,end,0); /* missing zero bundle count */
}

ne_status ne_entry_at(const ne_image *im, uint16_t ordinal, ne_entry *out) {
    if (!im || !im->valid || !out) return NE_E_ARGUMENT;
    if (!ordinal || ordinal>im->ordinal_count) return NE_E_NOT_FOUND;
    return entries_scan(im,ordinal,out,0,0);
}

static ne_status names_scan(const ne_image *im, ne_span tab, ne_view wanted,
                            ne_entry *result, ne_error *err) {
    size_t p=tab.begin; unsigned records=0;
    if (p==tab.end) return wanted.p ? NE_E_NOT_FOUND : NE_OK;
    while (p<tab.end) {
        ne_view name;
        if (!im->file.p[p]) return wanted.p ? NE_E_NOT_FOUND : NE_OK;
        if (++records>NE_MAX_ENTRIES+1u) return fail(err,NE_E_LIMIT,p,0);
        if (!pstr(im,p,tab.end,&name)) return fail(err,NE_E_RANGE,p,0);
        p+=1+name.n;
        if (!fits(p,2,tab.end)) return fail(err,NE_E_RANGE,p,0);
        uint16_t ord=u16(im->file.p+p); p+=2;
        if (ord>im->ordinal_count) return fail(err,NE_E_LAYOUT,p-2,0);
        if (ord && wanted.p && same(name,wanted))
            return entries_scan(im,ord,result,0,err);
    }
    return fail(err,NE_E_LAYOUT,p,0);
}
ne_status ne_find_export(const ne_image *im, ne_view name, ne_entry *out) {
    if (!im || !im->valid || !name.p || !name.n || !out) return NE_E_ARGUMENT;
    ne_status s=names_scan(im,im->residents,name,out,0);
    return s==NE_E_NOT_FOUND ? names_scan(im,im->nonresidents,name,out,0) : s;
}

static ne_status imp_string(const ne_image *im, uint16_t ofs, ne_view *result) {
    if (ofs>=im->imports.end-im->imports.begin ||
        !pstr(im,im->imports.begin+ofs,im->imports.end,result))
        return NE_E_LAYOUT;
    return NE_OK;
}
static ne_status module_at(const ne_image *im, uint16_t idx, ne_view *result) {
    if (!idx || idx>im->module_count) return NE_E_NOT_FOUND;
    return imp_string(im,u16(im->file.p+im->modules.begin+2u*(idx-1u)),result);
}
ne_status ne_module_name(const ne_image *im, uint16_t idx, ne_view *out) {
    if (!im || !im->valid || !out) return NE_E_ARGUMENT;
    return module_at(im,idx,out);
}

static int rid(const ne_image *im,uint16_t raw,size_t names,ne_id *out) {
    out->name=(ne_view){0,0}; out->number=0;
    if (raw & 0x8000) { out->number=(uint16_t)(raw & 0x7fff); return 1; }
    if (raw>=im->resources.end-im->resources.begin) return 0;
    size_t p=im->resources.begin+raw;
    return p>=names && pstr(im,p,im->resources.end,&out->name);
}
static int match_id(ne_id a,ne_id b) {
    if (!a.name.p || !b.name.p)
        return !a.name.p && !b.name.p && a.number==b.number;
    return same(a.name,b.name);
}
static ne_status resource_scan(const ne_image *im, int wanted, ne_resource *result,
                               uint16_t *count, ne_error *err,
                               const ne_id *want_type,const ne_id *want_id) {
    size_t b=im->resources.begin,end=im->resources.end;
    if (b==end) {
        if (count) *count=0;
        return wanted<0 && !want_type ? NE_OK : NE_E_NOT_FOUND;
    }
    if (!fits(b,4,end)) return fail(err,NE_E_RANGE,b,0);
    const uint8_t *src=im->file.p;
    unsigned shift=u16(src+b);
    if (shift>15) return fail(err,NE_E_UNSUPPORTED,b,0);
    size_t p=b+2; unsigned n=0;
    for (;;) {
        if (!fits(p,2,end)) return fail(err,NE_E_RANGE,p,0);
        uint16_t typ=u16(src+p); if (!typ) break;
        if (!fits(p,8,end)) return fail(err,NE_E_RANGE,p,0);
        unsigned num=u16(src+p+2); p+=8;
        if (!num) return fail(err,NE_E_LAYOUT,p-8,0);
        if (num>NE_MAX_RESOURCES-n) return fail(err,NE_E_LIMIT,p-6,0);
        if (!fits(p,num*12u,end)) return fail(err,NE_E_RANGE,p,0);
        n+=num; p+=num*12u;
    }
    if (count) *count=(uint16_t)n;
    size_t names=p+2; unsigned index=0;
    for (p=b+2;p<names-2;) {
        uint16_t typ=u16(src+p), num=u16(src+p+2);
        ne_id type;
        if (!rid(im,typ,names,&type)) return fail(err,NE_E_LAYOUT,p,0);
        p+=8;
        for (uint16_t i=0;i<num;i++,p+=12,index++) {
            size_t off=(size_t)u16(src+p)<<shift, len=(size_t)u16(src+p+2)<<shift;
            ne_id id;
            if (!rid(im,u16(src+p+6),names,&id)) return fail(err,NE_E_LAYOUT,p+6,0);
            if (!fits(off,len,im->file.n)) return fail(err,NE_E_RANGE,p,0);
            if (wanted==(int)index || (want_type && match_id(type,*want_type) && match_id(id,*want_id))) {
                result->type=type; result->id=id; result->flags=u16(src+p+4);
                result->bytes=(ne_view){src+off,len}; return NE_OK;
            }
        }
    }
    return wanted<0 && !want_type ? NE_OK : NE_E_NOT_FOUND;
}
ne_status ne_resource_at(const ne_image *im,uint16_t index,ne_resource *out) {
    if (!im || !im->valid || !out) return NE_E_ARGUMENT;
    if (index>=im->resource_count) return NE_E_NOT_FOUND;
    return resource_scan(im,(int)index,out,0,0,0,0);
}

ne_status ne_find_resource(const ne_image *im,ne_id type,ne_id id,ne_resource *out) {
    if (!im || !im->valid || !out || (type.name.p && !type.name.n) ||
        (id.name.p && !id.name.n)) return NE_E_ARGUMENT;
    return resource_scan(im,-1,out,0,0,&type,&id);
}

enum { T_SEG,T_RES,T_RNAME,T_MOD,T_IMP,T_ENT,T_COUNT };
static int overlap(size_t a, size_t ae, size_t b, size_t be) {
    return a<ae && b<be && a<be && b<ae;
}
static size_t segment_end(const ne_segment *s) {
    return s->file_off+s->file_len+((s->flags&NE_SEG_RELOC)?2u+8u*s->reloc_count:0u);
}
static unsigned fix_width(uint8_t kind) {
    switch (kind) { case 0: return 1; case 2: case 5: return 2; case 3: return 4; default: return 0; }
}
static ne_status check_fix(const ne_image *im, size_t pos, uint16_t src_seg,
                           ne_error *err) {
    const uint8_t *p=im->file.p+pos;
    unsigned width=fix_width(p[0]), type=p[1]&3;
    if (!width || (p[1]&~7u) || type==3)
        return fail(err,NE_E_UNSUPPORTED,pos,src_seg);
    /* Define additive offset/low-byte; reject selector/far additive rather
       than guessing how different loader variants combine a selector. */
    if ((p[1]&4) && (p[0]==2 || p[0]==3))
        return fail(err,NE_E_UNSUPPORTED,pos,src_seg);
    uint16_t at=u16(p+2), a=u16(p+4), b=u16(p+6);
    if (!fits(at,(p[1]&4) || width>=2 ? width : 2,
              im->segments[src_seg-1].mem_len))
        return fail(err,NE_E_RANGE,pos+2,src_seg);
    if (type==0) {
        if (p[5] || !a) return fail(err,NE_E_LAYOUT,pos+4,src_seg);
        if (a==255) {
            ne_entry ent;
            if (entries_scan(im,b,&ent,0,0)!=NE_OK || !b || ent.constant)
                return fail(err,NE_E_LAYOUT,pos+6,src_seg);
        } else if (a>im->segment_count || b>=im->segments[a-1].mem_len) {
            return fail(err,NE_E_LAYOUT,pos+4,src_seg);
        }
    } else {
        ne_view tmp;
        if (module_at(im,a,&tmp)!=NE_OK) return fail(err,NE_E_LAYOUT,pos+4,src_seg);
        if ((type==1 && !b) || (type==2 && imp_string(im,b,&tmp)!=NE_OK))
            return fail(err,NE_E_LAYOUT,pos+6,src_seg);
    }
    return NE_OK;
}
ne_status ne_parse(ne_image *out,const void *file,size_t size,ne_error *err) {
    const uint8_t *src=(const uint8_t *)file;
    if (out) out->valid=0;
    if (!out || !src) return fail(err,NE_E_ARGUMENT,0,0);
    if (size>NE_MAX_FILE) return fail(err,NE_E_LIMIT,0,0);
    if (!fits(0,64,size)) return fail(err,NE_E_RANGE,0,0);
    if (src[0]!='M' || src[1]!='Z') return fail(err,NE_E_MAGIC,0,0);
    size_t base=u32(src+60);
    if (base<64 || !fits(base,64,size)) return fail(err,NE_E_RANGE,60,0);
    const uint8_t *h=src+base;
    if (h[0]!='N' || h[1]!='E') return fail(err,NE_E_MAGIC,base,0);
    if (h[54]!=2) return fail(err,NE_E_UNSUPPORTED,base+54,0);
    out->file=(ne_view){src,size}; out->header_off=base; out->flags=u16(h+12);
    if (out->flags&0x0800u) return fail(err,NE_E_UNSUPPORTED,base+12,0); /* self-loader */
    out->auto_data=u16(h+14); out->init_heap=u16(h+16); out->init_stack=u16(h+18);
    out->ip=u16(h+20); out->cs=u16(h+22); out->sp=u16(h+24); out->ss=u16(h+26);
    out->segment_count=u16(h+28); out->module_count=u16(h+30);
    if (out->segment_count>NE_MAX_SEGMENTS || out->module_count>NE_MAX_MODULES)
        return fail(err,NE_E_LIMIT,base+28,0);
    if (out->auto_data>out->segment_count || out->cs>out->segment_count ||
        out->ss>out->segment_count || (!out->cs && out->ip) || (!out->ss && out->sp))
        return fail(err,NE_E_LAYOUT,base+14,0);
    unsigned shift=u16(h+50); if (!shift) shift=9;
    if (shift>15) return fail(err,NE_E_UNSUPPORTED,base+50,0);
    const unsigned field[T_COUNT]={34,36,38,40,42,4};
    size_t b[T_COUNT],e[T_COUNT]; int used[T_COUNT];
    for (unsigned i=0;i<T_COUNT;i++) {
        unsigned rel=u16(h+field[i]);
        if (rel && (rel<64 || !fits(base,rel,size)))
            return fail(err,NE_E_LAYOUT,base+field[i],0);
        b[i]=rel ? base+rel : 0;
    }
    size_t entlen=u16(h+6), nonlen=u16(h+32), nonstart=u32(h+44);
    if (nonlen && (nonstart<base+64 || !fits(nonstart,nonlen,size)))
        return fail(err,NE_E_RANGE,base+44,0);
    out->nonresidents=(ne_span){nonlen?nonstart:0,nonlen?nonstart+nonlen:0};
    used[T_SEG]=out->segment_count!=0;
    used[T_RES]=b[T_RES] && b[T_RES]!=b[T_RNAME];
    used[T_RNAME]=b[T_RNAME] && b[T_RNAME]!=b[T_MOD] && b[T_RNAME]!=b[T_IMP] &&
                  b[T_RNAME]!=b[T_ENT];
    used[T_MOD]=out->module_count!=0; used[T_IMP]=out->module_count!=0;
    used[T_ENT]=entlen!=0;
    for (unsigned i=0;i<T_COUNT;i++) if (used[i]) {
        if (!b[i]) return fail(err,NE_E_LAYOUT,base+field[i],0);
        for (unsigned j=0;j<i;j++) if (used[j] && b[j]==b[i])
            return fail(err,NE_E_LAYOUT,base+field[i],0);
    }
    if (used[T_SEG] && !fits(b[T_SEG],8u*out->segment_count,size))
        return fail(err,NE_E_RANGE,b[T_SEG],0);
    size_t first_data=size; unsigned fix_count=0; out->bytes_needed=0;
    for (uint16_t i=0;i<out->segment_count;i++) {
        size_t pos=b[T_SEG]+8u*i;
        const uint8_t *p=src+pos;
        ne_segment *s=&out->segments[i]; uint16_t id=(uint16_t)(i+1);
        uint16_t sector=u16(p); s->flags=u16(p+4); s->min_len=size64(u16(p+6));
        if (s->flags&(0x0008u|0x2000u)) return fail(err,NE_E_UNSUPPORTED,pos+4,id);
        s->file_off=(size_t)sector<<shift; s->file_len=sector?size64(u16(p+2)):0;
        s->mem_len=s->file_len>s->min_len ? s->file_len : s->min_len;
        if (id==out->auto_data) {
            if (!(s->flags&NE_SEG_DATA)) return fail(err,NE_E_LAYOUT,base+14,id);
            s->mem_len+=out->init_heap;
            if (id==out->ss) s->mem_len+=out->init_stack;
        }
        if (s->mem_len>65536) return fail(err,NE_E_LIMIT,pos+6,id);
        out->bytes_needed+=s->mem_len;
        s->reloc_off=0; s->reloc_count=0;
        if (!sector && (u16(p+2) || (s->flags&NE_SEG_RELOC)))
            return fail(err,NE_E_LAYOUT,pos,id);
        if (!fits(s->file_off,s->file_len,size)) return fail(err,NE_E_RANGE,pos,id);
        if (sector) {
            if (s->file_off<base+64) return fail(err,NE_E_LAYOUT,pos,id);
            first_data=minz(first_data,s->file_off);
        }
        size_t tail=s->file_off+s->file_len;
        if (s->flags&NE_SEG_RELOC) {
            if (!fits(tail,2,size)) return fail(err,NE_E_RANGE,tail,id);
            s->reloc_count=u16(src+tail); s->reloc_off=tail+2;
            if (s->reloc_count>NE_MAX_RELOCS-fix_count) return fail(err,NE_E_LIMIT,tail,id);
            fix_count+=s->reloc_count;
            if (!fits(tail+2,8u*s->reloc_count,size)) return fail(err,NE_E_RANGE,tail,id);
        }
        if (sector) {
            for (unsigned j=0;j<i;j++) {
                const ne_segment *prev=&out->segments[j];
                if (prev->file_len && overlap(s->file_off,segment_end(s),
                                              prev->file_off,segment_end(prev)))
                    return fail(err,NE_E_LAYOUT,pos,id);
            }
            if (nonlen && overlap(s->file_off,segment_end(s),nonstart,nonstart+nonlen))
                return fail(err,NE_E_LAYOUT,base+44,id);
        }
    }
    if (out->cs) {
        const ne_segment *s=&out->segments[out->cs-1];
        if ((s->flags&NE_SEG_DATA) || out->ip>=s->file_len)
            return fail(err,NE_E_LAYOUT,base+20,out->cs);
    }
    if (out->ss && (!(out->segments[out->ss-1].flags&NE_SEG_DATA) ||
                     out->sp>out->segments[out->ss-1].mem_len))
        return fail(err,NE_E_LAYOUT,base+24,out->ss);
    for (unsigned i=0;i<T_COUNT;i++) {
        if (!used[i]) { b[i]=e[i]=0; continue; }
        e[i]=first_data;
        if (nonlen) e[i]=minz(e[i],nonstart);
        for (unsigned j=0;j<T_COUNT;j++) if (used[j] && b[j]>b[i]) e[i]=minz(e[i],b[j]);
        if (b[i]>=e[i]) return fail(err,NE_E_LAYOUT,base+field[i],0);
    }
    if (used[T_SEG] && !fits(b[T_SEG],8u*out->segment_count,e[T_SEG]))
        return fail(err,NE_E_LAYOUT,b[T_SEG],0);
    if (used[T_ENT] && !fits(b[T_ENT],entlen,e[T_ENT])) return fail(err,NE_E_LAYOUT,b[T_ENT],0);
    if (used[T_MOD] && !fits(b[T_MOD],2u*out->module_count,e[T_MOD]))
        return fail(err,NE_E_LAYOUT,b[T_MOD],0);
    out->entries=(ne_span){b[T_ENT],b[T_ENT]+entlen};
    out->resources=(ne_span){b[T_RES],e[T_RES]};
    out->residents=(ne_span){b[T_RNAME],e[T_RNAME]};
    out->modules=(ne_span){b[T_MOD],b[T_MOD]+2u*out->module_count};
    out->imports=(ne_span){b[T_IMP],e[T_IMP]};
    ne_status r=entries_scan(out,0,0,&out->ordinal_count,err); if (r) return r;
    r=names_scan(out,out->residents,(ne_view){0,0},0,err); if (r) return r;
    r=names_scan(out,out->nonresidents,(ne_view){0,0},0,err); if (r) return r;
    r=resource_scan(out,-1,0,&out->resource_count,err,0,0); if (r) return r;
    for (uint16_t i=1;i<=out->module_count;i++) {
        ne_view name;
        if (module_at(out,i,&name)!=NE_OK)
            return fail(err,NE_E_LAYOUT,out->modules.begin+2u*(i-1u),0);
    }
    for (uint16_t i=0;i<out->segment_count;i++) {
        const ne_segment *s=&out->segments[i];
        for (unsigned j=0;j<s->reloc_count;j++) {
            r=check_fix(out,s->reloc_off+8u*j,(uint16_t)(i+1),err); if (r) return r;
        }
    }
    out->valid=1; return fail(err,NE_OK,0,0);
}

static int mark_bytes(ne_workspace *wk, size_t pos, unsigned n) {
    for (unsigned i=0;i<n;i++) {
        size_t k=pos+i; uint8_t mask=(uint8_t)(1u<<(k&7u));
        if (wk->touched[k>>3]&mask) return 0;
        wk->touched[k>>3]|=mask;
    }
    return 1;
}
static uint8_t original_byte(const ne_image *im, const ne_segment *s, size_t p) {
    return p<s->file_len ? im->file.p[s->file_off+p] : 0;
}
static ne_status fix_seg(const ne_image *im, uint16_t i, ne_mapping *maps,
                         ne_workspace *wk, ne_resolver resolve, void *user, ne_error *err) {
    const ne_segment *s=&im->segments[i];
    for (size_t j=0;j<(s->mem_len+7u)/8u;j++) wk->touched[j]=0;
    for (unsigned k=0;k<s->reloc_count;k++) {
        size_t pos=s->reloc_off+8u*k;
        const uint8_t *p=im->file.p+pos;
        unsigned source=p[0], type=p[1]&3u, add=p[1]&4u, width=fix_width((uint8_t)source);
        uint16_t at=u16(p+2), a=u16(p+4), b=u16(p+6);
        ne_far target={0,0};
        if (!type) {
            if (a==255) {
                ne_entry ent;
                if (ne_entry_at(im,b,&ent)!=NE_OK || ent.constant)
                    return fail(err,NE_E_LAYOUT,pos+6,(uint16_t)(i+1));
                a=ent.segment; b=ent.offset;
            }
            target=(ne_far){maps[a-1].selector,b};
        } else {
            ne_view mod={0,0}, name={0,0};
            if (module_at(im,a,&mod)!=NE_OK || (type==2 && imp_string(im,b,&name)!=NE_OK))
                return fail(err,NE_E_LAYOUT,pos+4,(uint16_t)(i+1));
            if (!resolve || !resolve(user,mod,type==1?b:0,name,&target) || !target.selector)
                return fail(err,NE_E_IMPORT,pos,(uint16_t)(i+1));
        }
        for (;;) {
            /* Unaltered file bytes define links. A bit per patched byte
               detects cycles, duplicate records, and partial overlap. */
            unsigned read_width=(!add && width<2u)?2u:width;
            if (!fits(at,read_width,s->mem_len)) return fail(err,NE_E_RANGE,pos+2,(uint16_t)(i+1));
            if (!mark_bytes(wk,at,width)) return fail(err,NE_E_CHAIN,pos+2,(uint16_t)(i+1));
            uint16_t next=0xffffu;
            if (!add) next=(uint16_t)(original_byte(im,s,at) |
                             ((uint16_t)original_byte(im,s,(size_t)at+1u)<<8));
            uint8_t *dst=maps[i].bytes+at;
            switch (source) {
            case 0: dst[0]=(uint8_t)(target.offset+(add?dst[0]:0)); break;
            case 2: put16(dst,target.selector); break;
            case 3: put16(dst,target.offset); put16(dst+2,target.selector); break;
            case 5: put16(dst,(uint16_t)(target.offset+(add?u16(dst):0))); break;
            default: return fail(err,NE_E_UNSUPPORTED,pos,(uint16_t)(i+1));
            }
            if (add || next==0xffffu) break;
            at=next;
        }
    }
    return NE_OK;
}
ne_status ne_load(const ne_image *im,uint16_t first,ne_mapping *maps,size_t map_count,
                  void *arena,size_t capacity,ne_workspace *wk,ne_resolver resolve,
                  void *user,ne_loaded *out,ne_error *err) {
    if (out) { out->maps=0; out->count=0; out->bytes_used=0; out->ds=0;
        out->entry=(ne_far){0,0}; out->stack=(ne_far){0,0}; }
    if (!im || !im->valid || !out || !wk ||
        (im->segment_count && (!arena || !maps || !first)))
        return fail(err,NE_E_ARGUMENT,0,0);
    if (im->segment_count && (unsigned)first+8u*(im->segment_count-1u)>65535u)
        return fail(err,NE_E_LIMIT,0,0);
    if (map_count<im->segment_count || capacity<im->bytes_needed)
        return fail(err,NE_E_NOMEM,0,0);
    size_t top=0;
    for (uint16_t i=0;i<im->segment_count;i++) {
        const ne_segment *s=&im->segments[i]; uint8_t *dest=(uint8_t *)arena+top;
        maps[i]=(ne_mapping){(uint16_t)(first+8u*i),s->flags,dest,s->mem_len};
        size_t j=0;
        for (;j<s->file_len;j++) dest[j]=im->file.p[s->file_off+j];
        for (;j<s->mem_len;j++) dest[j]=0;
        top+=s->mem_len;
    }
    for (uint16_t i=0;i<im->segment_count;i++) if (im->segments[i].reloc_count) {
        ne_status r=fix_seg(im,i,maps,wk,resolve,user,err); if (r) return r;
    }
    out->count=im->segment_count; out->maps=maps; out->bytes_used=top;
    if (im->cs) out->entry=(ne_far){maps[im->cs-1].selector,im->ip};
    if (im->auto_data) out->ds=maps[im->auto_data-1].selector;
    if (im->ss) {
        const ne_segment *stack=&im->segments[im->ss-1];
        uint16_t sp=im->sp;
        if (!sp && im->ss==im->auto_data)
            sp=(uint16_t)(stack->mem_len-im->init_heap);
        out->stack=(ne_far){maps[im->ss-1].selector,sp};
    }
    return fail(err,NE_OK,0,0);
}
const char *ne_status_name(ne_status k) {
    switch (k) {
    case NE_OK: return "ok"; case NE_E_ARGUMENT: return "argument";
    case NE_E_MAGIC: return "signature"; case NE_E_RANGE: return "out of range";
    case NE_E_LAYOUT: return "invalid layout"; case NE_E_LIMIT: return "limit";
    case NE_E_UNSUPPORTED: return "unsupported"; case NE_E_IMPORT: return "unresolved import";
    case NE_E_NOMEM: return "not enough space"; case NE_E_CHAIN: return "duplicate fixup or cycle";
    case NE_E_NOT_FOUND: return "not found"; default: return "unknown";
    }
}
