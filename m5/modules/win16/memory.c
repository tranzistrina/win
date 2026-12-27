#include "win16_internal.h"

int w16i_overlap(const void *p,size_t n,const void *q,size_t m) {
    if(!n||!m)return 0;
    uintptr_t a=(uintptr_t)p,b=(uintptr_t)q,top=(uintptr_t)-1;
    if(n-1>top-a||m-1>top-b)return 1;
    return a<=b?b-a<n:a-b<m;
}
void w16i_zero(void *p,size_t n) {
    uint8_t *d=p;
    while(n--) *d++=0;
}
void w16i_copy(void *dst,const void *src,size_t n) {
    uint8_t *d=dst; const uint8_t *s=src;
    if(!n || d==s) return;
    /* uintptr_t is provided by both target ABIs; no unrelated-pointer ordering. */
    if((uintptr_t)d>(uintptr_t)s && (uintptr_t)d-(uintptr_t)s<n)
        while(n) { --n; d[n]=s[n]; }
    else for(size_t i=0;i<n;++i) d[i]=s[i];
}
w16_region *w16i_seg(w16_vm *v,uint16_t s) {
    if(v && s) for(unsigned i=0;i<W16_MAX_REGIONS;++i) if(v->seg[i].sel==s) return &v->seg[i];
    return 0;
}
/* Retire an entire x86 descriptor index on first use: a different TI/RPL
 * spelling is not an alias, and a freed guest pointer never names a new region. */
static int index_used(w16_vm *v,unsigned i) {return (v->used_selector_index[i>>3]&(1u<<(i&7u)))!=0;}
static w16_region *region_new(w16_vm *v,uint16_t requested) {
    if(!v)return 0;
    unsigned idx=requested>>3;
    if(requested && (!idx || index_used(v,idx))){
        w16i_set(v,idx?W16_E_DUPLICATE:W16_E_ARGUMENT);return 0;
    }
    for(unsigned i=0;i<W16_MAX_REGIONS;++i)if(!v->seg[i].sel){
        if(!requested){
            while(v->next_sel<8191u && index_used(v,v->next_sel))++v->next_sel;
            if(v->next_sel>=8191u){w16i_set(v,W16_E_IDS);return 0;}
            idx=v->next_sel++;requested=(uint16_t)((idx<<3)|7u);
        }
        v->used_selector_index[idx>>3]|=(uint8_t)(1u<<(idx&7u));
        w16_region *r=&v->seg[i];w16i_zero(r,sizeof *r);r->sel=requested;return r;
    }
    w16i_set(v,W16_E_TABLE);return 0;
}
static uint16_t bind_impl(w16_vm *v,uint16_t requested,uint8_t *p,uint32_t n,uint8_t perm) {
    if(!v || !p || !n || n>W16_SEG_BYTES || !perm || (perm&~7u)){w16i_set(v,W16_E_ARGUMENT);return 0;}
    if(w16i_overlap(v,sizeof *v,p,n)||w16i_overlap(v->arena,v->arena_size,p,n)){
        w16i_set(v,W16_E_ACCESS);return 0;
    }
    for(unsigned i=0;i<W16_MAX_REGIONS;++i)if(v->seg[i].kind==W16I_EXTERNAL &&
        w16i_overlap(v->seg[i].base,v->seg[i].size,p,n)){w16i_set(v,W16_E_ACCESS);return 0;}
    /* Two selector spellings of the same retired index must fail explicitly even
     * when they request nonoverlapping host storage. */
    w16_region *r=region_new(v,requested);if(!r)return 0;
    r->base=p;r->size=n;r->perm=perm;r->kind=W16I_EXTERNAL;w16i_set(v,W16_OK);return r->sel;
}
uint16_t w16_seg_bind(w16_vm *v,uint8_t *p,uint32_t n,uint8_t perm){return bind_impl(v,0,p,n,perm);}
w16_err w16_seg_bind_at(w16_vm *v,uint16_t s,uint8_t *p,uint32_t n,uint8_t perm){
    if(!s)return w16i_set(v,W16_E_ARGUMENT);
    return bind_impl(v,s,p,n,perm)?W16_OK:w16_last_error(v);
}
static int seg_busy(w16_vm *v,uint16_t s) {
    if(v->busy && (s==v->busy_ss || s==v->busy_cs || s==v->busy_ds)) return 1;
    for(unsigned i=0;i<W16_MAX_INSTANCES;++i) if(v->instances[i].id&&v->instances[i].ds==s) return 1;
    return 0;
}
w16_err w16_seg_unbind(w16_vm *v,uint16_t s) {
    w16_region *r=w16i_seg(v,s);
    if(!r || r->kind!=W16I_EXTERNAL) return w16i_set(v,W16_E_SELECTOR);
    if(seg_busy(v,s)) return w16i_set(v,W16_E_BUSY);
    for(unsigned i=0;i<W16_MAX_LOCALS;++i) if(v->local[i].sel==s) return w16i_set(v,W16_E_BUSY);
    w16i_zero(r,sizeof *r);return w16i_set(v,W16_OK);
}
static w16_region *global(w16_vm *v,uint16_t h) {
    if(v && h) for(unsigned i=0;i<W16_MAX_REGIONS;++i)
        if(v->seg[i].kind==W16I_GLOBAL && v->seg[i].handle==h) return &v->seg[i];
    w16i_set(v,W16_E_HANDLE);return 0;
}
w16_err w16i_span(w16_vm *v,w16_far p,uint32_t n,uint8_t perm,uint8_t **out) {
    w16_region *r=w16i_seg(v,w16_sel(p)); uint32_t o=w16_off(p);
    if(!perm || (perm&~7u)) return W16_E_ARGUMENT;
    if(!r) return W16_E_SELECTOR;
    if(!r->size) return W16_E_DISCARDED;
    if((r->perm&perm)!=perm) return W16_E_ACCESS;
    if(o>r->size || n>r->size-o) return W16_E_BOUNDS;
    if(out) *out=r->base+o;
    return W16_OK;
}
uint8_t *w16_mem_map(w16_vm *v,w16_far p,uint32_t n,uint8_t perm) {
    /* x86_bus.map is side-effect-free, including failures: fetching the next
     * instruction must not overwrite an application's previous diagnostic. */
    uint8_t *out=0;return w16i_span(v,p,n,perm,&out)==W16_OK?out:0;
}
w16_err w16_mem_check(w16_vm *v,w16_far p,uint32_t n,uint8_t perm) {
    return w16i_set(v,w16i_span(v,p,n,perm,0));
}
static w16_err read_perm(w16_vm *v,w16_far p,void *out,uint32_t n,uint8_t perm) {
    uint8_t *s=0;w16_err e;
    if(n && !out) return w16i_set(v,W16_E_ARGUMENT);
    e=w16i_span(v,p,n,perm,&s);
    if(e==W16_OK) w16i_copy(out,s,n);
    return w16i_set(v,e);
}
w16_err w16_mem_read(w16_vm *v,w16_far p,void *out,uint32_t n) {return read_perm(v,p,out,n,W16_SEG_READ);}
w16_err w16_mem_fetch(w16_vm *v,w16_far p,void *out,uint32_t n) {return read_perm(v,p,out,n,W16_SEG_EXEC);}
w16_err w16_mem_write(w16_vm *v,w16_far p,const void *in,uint32_t n) {
    uint8_t *d=0;w16_err e;
    if(n && !in) return w16i_set(v,W16_E_ARGUMENT);
    e=w16i_span(v,p,n,W16_SEG_WRITE,&d);
    if(e==W16_OK) w16i_copy(d,in,n);
    return w16i_set(v,e);
}
/* 8-byte aligned first-fit in caller arena; scanning descriptors coalesces holes implicitly. */
static int free_at(w16_vm *v,w16_region *ignore,uint32_t p,uint32_t n,uint32_t *next) {
    if(p>v->arena_size || n>v->arena_size-p) return -1;
    for(unsigned i=0;i<W16_MAX_REGIONS;++i) {
        w16_region *r=&v->seg[i];
        if(r==ignore || r->kind!=W16I_GLOBAL || !r->size) continue;
        if(p<r->start+r->size && r->start<p+n) {
            uint32_t end=r->start+r->size;
            if(end>UINT32_MAX-7) return -1;
            *next=(end+7u)&~7u;return 0;
        }
    }
    return 1;
}
static int first_fit(w16_vm *v,w16_region *ignore,uint32_t n,uint32_t *out) {
    uint32_t p=0,next=0;
    for(;;) {int q=free_at(v,ignore,p,n,&next);if(q<0)return 0;if(q){*out=p;return 1;}p=next;}
}
static uint16_t supported_alloc_flags(void) {
    return W16_GMEM_MOVEABLE|W16_GMEM_ZEROINIT|W16_GMEM_DISCARDABLE;
}
w16_handle w16_global_alloc(w16_vm *v,uint16_t f,uint32_t n) {
    uint32_t p=0;
    if(!v) return 0;
    if((f&~supported_alloc_flags()) || ((f&W16_GMEM_DISCARDABLE)&&!(f&W16_GMEM_MOVEABLE))) {
        w16i_set(v,W16_E_FLAGS);return 0;
    }
    if(n>W16_SEG_BYTES) {w16i_set(v,W16_E_UNSUPPORTED);return 0;}
    if(!n && !(f&W16_GMEM_MOVEABLE)) {w16i_set(v,W16_E_ARGUMENT);return 0;}
    if(n && !first_fit(v,0,n,&p)) {w16i_set(v,W16_E_NOMEM);return 0;}
    w16_region *r=region_new(v,0);if(!r)return 0;
    r->handle=(uint16_t)(r->sel-((f&W16_GMEM_MOVEABLE)?1u:0u));
    r->size=n;r->start=p;r->base=n?v->arena+p:0;r->perm=W16_SEG_READ|W16_SEG_WRITE;
    r->flags=f&(W16_GMEM_MOVEABLE|W16_GMEM_DISCARDABLE);r->kind=W16I_GLOBAL;
    /* Never expose uninitialized native arena bytes. Unspecified guest bytes may be zero. */
    if(n)w16i_zero(r->base,n);
    w16i_set(v,W16_OK);return r->handle;
}
w16_handle w16_global_realloc(w16_vm *v,w16_handle h,uint32_t n,uint16_t f) {
    w16_region *r=global(v,h);uint32_t p,next=0,old;
    if(!r) return 0;
    if(f&~(supported_alloc_flags()|W16_GMEM_MODIFY)) {w16i_set(v,W16_E_FLAGS);return 0;}
    if(seg_busy(v,r->sel)) {w16i_set(v,W16_E_BUSY);return 0;}
    if(f&W16_GMEM_MODIFY) {
        if((f&~(W16_GMEM_MODIFY|W16_GMEM_DISCARDABLE)) || !(r->flags&W16_GMEM_MOVEABLE) || r->locks) {
            w16i_set(v,r->locks?W16_E_LOCKED:W16_E_FLAGS);return 0;
        }
        r->flags=(r->flags&W16_GMEM_MOVEABLE)|(f&W16_GMEM_DISCARDABLE);
        w16i_set(v,W16_OK);return h;
    }
    if(f&W16_GMEM_DISCARDABLE) {w16i_set(v,W16_E_FLAGS);return 0;}
    if(n>W16_SEG_BYTES){w16i_set(v,W16_E_UNSUPPORTED);return 0;}
    if(r->locks){w16i_set(v,W16_E_LOCKED);return 0;}
    if(!n){
        if(!(f&W16_GMEM_MOVEABLE) || !(r->flags&W16_GMEM_DISCARDABLE)){w16i_set(v,W16_E_FLAGS);return 0;}
        r->size=0;r->start=0;r->base=0;w16i_set(v,W16_OK);return h;
    }
    old=r->size;p=r->start;
    if(!old || free_at(v,r,p,n,&next)!=1) {
        if(old && !(f&W16_GMEM_MOVEABLE) && !(r->flags&W16_GMEM_MOVEABLE)){w16i_set(v,W16_E_NOMEM);return 0;}
        if(!first_fit(v,r,n,&p)){w16i_set(v,W16_E_NOMEM);return 0;}
    }
    if(old) w16i_copy(v->arena+p,r->base,n<old?n:old);
    if(n>old) w16i_zero(v->arena+p+old,n-old);
    r->size=n;r->start=p;r->base=v->arena+p;w16i_set(v,W16_OK);return h;
}
w16_far w16_global_lock(w16_vm *v,w16_handle h) {
    w16_region *r=global(v,h);if(!r) return 0;
    if(!r->size){w16i_set(v,W16_E_DISCARDED);return 0;}
    if(r->flags&W16_GMEM_DISCARDABLE) {
        if(r->locks==255){w16i_set(v,W16_E_LOCK_LIMIT);return 0;}++r->locks;
    }
    w16i_set(v,W16_OK);return w16_ptr(r->sel,0);
}
uint16_t w16_global_unlock(w16_vm *v,w16_handle h) {
    w16_region *r=global(v,h);if(!r)return 0;
    if(r->flags&W16_GMEM_DISCARDABLE){
        if(!r->locks){w16i_set(v,W16_E_NOT_LOCKED);return 0;}--r->locks;
    }
    w16i_set(v,W16_OK);return r->locks!=0;
}
w16_handle w16_global_free(w16_vm *v,w16_handle h) {
    if(!h){w16i_set(v,W16_OK);return 0;}
    w16_region *r=global(v,h);if(!r)return h;
    if(r->locks || seg_busy(v,r->sel)){w16i_set(v,r->locks?W16_E_LOCKED:W16_E_BUSY);return h;}
    w16i_zero(r,sizeof *r);w16i_set(v,W16_OK);return 0;
}
uint32_t w16_global_size(w16_vm *v,w16_handle h) {
    w16_region *r=global(v,h);if(!r)return 0;w16i_set(v,W16_OK);return r->size;
}
uint16_t w16_global_flags(w16_vm *v,w16_handle h) {
    w16_region *r=global(v,h);if(!r)return 0x8000u;
    w16i_set(v,W16_OK);return (uint16_t)((r->flags&W16_GMEM_DISCARDABLE)|(!r->size?W16_GMEM_DISCARDED:0)|r->locks);
}
uint32_t w16_global_handle(w16_vm *v,uint16_t s) {
    w16_region *r=w16i_seg(v,s);
    if(!r||r->kind!=W16I_GLOBAL){w16i_set(v,W16_E_SELECTOR);return 0;}
    w16i_set(v,W16_OK);return w16_ptr(s,r->handle);
}
static w16_err cstr(w16_vm *v,w16_far p,uint8_t **bytes,uint32_t *n) {
    w16_err e=w16i_span(v,p,1,W16_SEG_READ,bytes);if(e!=W16_OK)return e;
    uint32_t rem=w16i_seg(v,w16_sel(p))->size-w16_off(p);
    for(uint32_t i=0;i<rem;++i) if(!(*bytes)[i]){*n=i;return W16_OK;}
    return W16_E_STRING;
}
uint16_t w16_lstrlen(w16_vm *v,w16_far p){
    uint8_t *s=0;uint32_t n=0;w16_err e=cstr(v,p,&s,&n);
    w16i_set(v,e);return e==W16_OK?(uint16_t)n:0;
}
w16_far w16_lstrcpy(w16_vm *v,w16_far dst,w16_far src){
    uint8_t *s=0,*d=0;uint32_t n=0;w16_err e=cstr(v,src,&s,&n);
    if(e==W16_OK)e=w16i_span(v,dst,n+1,W16_SEG_WRITE,&d);
    if(e==W16_OK)w16i_copy(d,s,n+1);
    w16i_set(v,e);return e==W16_OK?dst:0;
}
