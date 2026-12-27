#include "win16_internal.h"

/* Local handles are DGROUP-relative words. Handle identities must not alias
 * after free: fixed objects and two-byte movable handle cells use an ascending
 * non-reused prefix; movable payloads use a reusable, descending region. */
w16_err w16_local_attach(w16_vm *v,uint16_t ds,uint32_t first,uint32_t end) {
    w16_region *r=w16i_seg(v,ds);
    if(!r || r->kind!=W16I_EXTERNAL) return w16i_set(v,W16_E_SELECTOR);
    if((r->perm&(W16_SEG_READ|W16_SEG_WRITE))!=(W16_SEG_READ|W16_SEG_WRITE))return w16i_set(v,W16_E_ACCESS);
    if(!first || (first&1u) || first>=end || end>r->size) return w16i_set(v,W16_E_BOUNDS);
    if(r->heap) return w16i_set(v,W16_E_DUPLICATE);
    r->local_bump=first;r->local_end=end;r->heap=1;return w16i_set(v,W16_OK);
}
static w16_local *lookup(w16_vm *v,uint16_t ds,w16_handle h) {
    w16_region *r=w16i_seg(v,ds);
    if(!r||!r->heap) {w16i_set(v,W16_E_SELECTOR);return 0;}
    if(h)for(unsigned i=0;i<W16_MAX_LOCALS;++i) {
        w16_local *l=&v->local[i];if(l->sel==ds && l->handle==h)return l;
    }
    w16i_set(v,W16_E_HANDLE);return 0;
}
static uint32_t first_payload(w16_vm *v,w16_region *r) {
    uint32_t low=r->local_end;
    for(unsigned i=0;i<W16_MAX_LOCALS;++i){
        w16_local *l=&v->local[i];
        if(l->sel==r->sel && (l->flags&W16_GMEM_MOVEABLE) && l->size && l->off<low)low=l->off;
    }
    return low;
}
static int payload_slot(w16_vm *v,w16_region *r,uint32_t limit,uint32_t n,uint32_t *off) {
    uint32_t top=r->local_end;
    for(;;){
        if(top<limit || n>top-limit)return 0;
        uint32_t p=(top-n)&~1u;
        if(p<limit)return 0;
        unsigned i;
        for(i=0;i<W16_MAX_LOCALS;++i){
            w16_local *l=&v->local[i];
            if(l->sel==r->sel && (l->flags&W16_GMEM_MOVEABLE) && l->size &&
               p<(uint32_t)l->off+l->size && l->off<p+n){top=l->off;break;}
        }
        if(i==W16_MAX_LOCALS){*off=p;return 1;}
    }
}
w16_handle w16_local_alloc(w16_vm *v,uint16_t ds,uint16_t f,uint16_t n) {
    w16_region *r=w16i_seg(v,ds);uint32_t lo,after,p=0;unsigned i;
    if(!r||!r->heap){w16i_set(v,W16_E_SELECTOR);return 0;}
    if(f&~(W16_GMEM_MOVEABLE|W16_GMEM_ZEROINIT)){w16i_set(v,W16_E_FLAGS);return 0;}
    if(!n&&!(f&W16_GMEM_MOVEABLE)){w16i_set(v,W16_E_ARGUMENT);return 0;}
    for(i=0;i<W16_MAX_LOCALS && v->local[i].sel;++i){}
    if(i==W16_MAX_LOCALS){w16i_set(v,W16_E_TABLE);return 0;}
    lo=r->local_bump;after=lo+((f&W16_GMEM_MOVEABLE)?2u:(((uint32_t)n+1u)&~1u));
    if(after>first_payload(v,r)){w16i_set(v,W16_E_NOMEM);return 0;}
    if(f&W16_GMEM_MOVEABLE) {
        if(n && !payload_slot(v,r,after,n,&p)){w16i_set(v,W16_E_NOMEM);return 0;}
    } else p=lo;
    w16_local *l=&v->local[i];l->sel=ds;l->flags=f&W16_GMEM_MOVEABLE;
    l->handle=(uint16_t)lo;l->off=(uint16_t)p;l->size=n;l->locks=0;r->local_bump=after;
    if(n)w16i_zero(r->base+p,n);
    if(f&W16_GMEM_MOVEABLE) {r->base[lo]=(uint8_t)p;r->base[lo+1]=(uint8_t)(p>>8);}
    w16i_set(v,W16_OK);return l->handle;
}
uint16_t w16_local_lock(w16_vm *v,uint16_t ds,w16_handle h) {
    w16_local *l=lookup(v,ds,h);if(!l)return 0;
    if(!l->size){w16i_set(v,W16_E_DISCARDED);return 0;}
    if(l->flags&W16_GMEM_MOVEABLE){
        if(l->locks==255){w16i_set(v,W16_E_LOCK_LIMIT);return 0;}++l->locks;
    }
    w16i_set(v,W16_OK);return l->off;
}
uint16_t w16_local_unlock(w16_vm *v,uint16_t ds,w16_handle h) {
    w16_local *l=lookup(v,ds,h);if(!l)return 0;
    if(l->flags&W16_GMEM_MOVEABLE){
        if(!l->locks){w16i_set(v,W16_E_NOT_LOCKED);return 0;}--l->locks;
    }
    w16i_set(v,W16_OK);return l->locks!=0;
}
w16_handle w16_local_free(w16_vm *v,uint16_t ds,w16_handle h){
    if(!h){w16i_set(v,W16_OK);return 0;}
    w16_local *l=lookup(v,ds,h);if(!l)return h;
    if(l->locks){w16i_set(v,W16_E_LOCKED);return h;}
    if(l->flags&W16_GMEM_MOVEABLE)w16i_zero(w16i_seg(v,ds)->base+l->handle,2);
    w16i_zero(l,sizeof *l);w16i_set(v,W16_OK);return 0;
}
uint16_t w16_local_size(w16_vm *v,uint16_t ds,w16_handle h) {
    w16_local *l=lookup(v,ds,h);if(!l)return 0;
    w16i_set(v,W16_OK);return l->size;
}
w16_handle w16_local_handle(w16_vm *v,uint16_t ds,uint16_t off) {
    w16_region *r=w16i_seg(v,ds);if(!r||!r->heap){w16i_set(v,W16_E_SELECTOR);return 0;}
    if(off)for(unsigned i=0;i<W16_MAX_LOCALS;++i){
        w16_local *l=&v->local[i];if(l->sel==ds&&l->off==off){w16i_set(v,W16_OK);return l->handle;}
    }
    w16i_set(v,W16_E_HANDLE);return 0;
}
