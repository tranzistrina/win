#include "ne_resources.h"

static uint16_t rw(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1]<<8));
}
static int room(size_t p,size_t n,size_t end) {
    return p<=end && n<=end-p;
}
ne_status ne_string_slot(ne_view block,unsigned slot,ne_view *out) {
    if (!out || !block.p || slot>=16) return NE_E_ARGUMENT;
    size_t p=0; ne_view pick={0,0};
    for (unsigned i=0;i<16;i++) {
        if (!room(p,1,block.n)) return NE_E_RANGE;
        size_t n=block.p[p++];
        if (!room(p,n,block.n)) return NE_E_RANGE;
        if (i==slot) pick=(ne_view){block.p+p,n};
        p+=n;
    }
    *out=pick; return NE_OK;
}
ne_status ne_load_string(const ne_image *im,uint16_t id,ne_view *out) {
    if (!out) return NE_E_ARGUMENT;
    ne_resource r; ne_id type={6,{0,0}}, block={(uint16_t)(1u+(id>>4)),{0,0}};
    ne_status s=ne_find_resource(im,type,block,&r);
    return s==NE_OK ? ne_string_slot(r.bytes,id&15u,out) : s;
}
ne_status ne_menu_decode(ne_view data,ne_menu_item *rows,size_t cap,size_t *count) {
    uint16_t chain[NE_MENU_MAX_DEPTH]; uint8_t last[NE_MENU_MAX_DEPTH];
    if (count) *count=0;
    if (!data.p || !count || (!rows && cap)) return NE_E_ARGUMENT;
    if (!room(0,4,data.n)) return NE_E_RANGE;
    if (rw(data.p) || rw(data.p+2)) return NE_E_UNSUPPORTED;
    size_t p=4,n=0; unsigned depth=0;
    for (;;) {
        if (n==NE_MENU_MAX_ITEMS) return NE_E_LIMIT;
        if (!room(p,2,data.n)) return NE_E_RANGE;
        uint16_t flags=rw(data.p+p), cmd=0; p+=2;
        if (!(flags&16)) {
            if (!room(p,2,data.n)) return NE_E_RANGE;
            cmd=rw(data.p+p);p+=2;
        }
        size_t string=p;
        while (p<data.n && data.p[p]) p++;
        if (p==data.n) return NE_E_RANGE;
        ne_view title={data.p+string,p-string};p++;
        if (rows) {
            if (n>=cap) return NE_E_NOMEM;
            rows[n]=(ne_menu_item){flags,cmd,depth?chain[depth-1]:(uint16_t)NE_MENU_ROOT,(uint8_t)depth,title};
        }
        uint16_t index=(uint16_t)n++;
        if (flags&16u) {
            if (depth==NE_MENU_MAX_DEPTH) return NE_E_LIMIT;
            chain[depth]=index; last[depth++]=(uint8_t)((flags&0x80u)!=0);
        } else if (flags&0x80u) {
            while (depth && last[depth-1]) depth--;
            if (!depth) break;
            depth--; /* closing a popup that itself had a following sibling */
        }
    }
    *count=n; return NE_OK; /* trailing bytes allowed for alignment */
}
ne_status ne_accel_decode(ne_view data,ne_accel *rows,size_t cap,size_t *count) {
    if (count) *count=0;
    if (!data.p || !count || (!rows && cap)) return NE_E_ARGUMENT;
    size_t p=0,n=0;
    for (;;) {
        if (!room(p,5,data.n)) return NE_E_RANGE;
        if (n>=NE_MAX_RESOURCES) return NE_E_LIMIT;
        uint8_t flags=data.p[p];
        if (rows) {
            if (n>=cap) return NE_E_NOMEM;
            rows[n]=(ne_accel){flags,rw(data.p+p+1),rw(data.p+p+3)};
        }
        n++; p+=5;
        if (flags&0x80u) { *count=n; return NE_OK; }
    }
}
