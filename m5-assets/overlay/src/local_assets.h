#ifndef INH_LOCAL_ASSET_CONSUMER_H
#define INH_LOCAL_ASSET_CONSUMER_H
/* Explicit opt-in; trusted extractor-generated local table, not a runtime
 * parser or a Windows program. No private artwork in the source release. */
#ifdef INH_LOCAL_ASSETS
#include "wm.h"
#include "local_asset_user.h"
#define LOCAL_MAX_SIDE 1024u
#define LOCAL_MAX_PIXELS (1024u*768u)
typedef struct { const inh_asset_image *image; bool ok; } local_asset_check;
static bool local_image_valid(const inh_asset_image*a,unsigned max_side){
    if(!a||!a->w||!a->h||a->w>max_side||a->h>max_side||!a->xor_rgb||!a->and_mask||
       a->hotx>=a->w||a->hoty>=a->h||a->w>LOCAL_MAX_PIXELS/a->h||a->count!=(size_t)a->w*a->h)return false;
    static local_asset_check cache[32];static unsigned used;
    for(unsigned i=0;i<used;++i)if(cache[i].image==a)return cache[i].ok;
    bool ok=true;
    for(size_t i=0;i<a->count;++i)if(a->and_mask[i]>1||a->xor_rgb[i]>UINT32_C(0xffffff)){ok=false;break;}
    if(used<sizeof(cache)/sizeof(cache[0]))cache[used++]=(local_asset_check){a,ok};
    return ok;
}
static bool local_clip(wm_canvas*c,int64_t x,int64_t y,unsigned w,unsigned h,wm_rect*out){
    if(!c||!out||!w||!h||!wm_surface_valid(&c->s))return false;
    int64_t l=x+c->ox,t=y+c->oy,r=l+w,b=t+h;
    if(l<c->clip.l)l=c->clip.l;
    if(t<c->clip.t)t=c->clip.t;
    if(r>c->clip.r)r=c->clip.r;
    if(b>c->clip.b)b=c->clip.b;
    if(l<0)l=0;
    if(t<0)t=0;
    if(r>c->s.w)r=c->s.w;
    if(b>c->s.h)b=c->s.h;
    if(l>=r||t>=b)return false;
    *out=(wm_rect){(int32_t)l,(int32_t)t,(int32_t)r,(int32_t)b};return true;
}
static uint32_t local_composite(uint32_t dst,const inh_asset_image*a,size_t i){
    return ((dst&(a->and_mask[i]?UINT32_C(0xffffff):0u))^a->xor_rgb[i])&UINT32_C(0xffffff);
}
static void local_scaled(wm_canvas*c,const inh_asset_image*a,int64_t x,int64_t y,unsigned w,unsigned h){
    wm_rect p;if(!local_clip(c,x,y,w,h,&p))return;
    int64_t ox=x+c->ox,oy=y+c->oy;
    for(int yy=p.t;yy<p.b;++yy){
        size_t sy=(size_t)((uint64_t)(yy-oy)*a->h/h)*a->w;
        uint32_t*dst=c->s.pixels+(size_t)yy*c->s.stride+(size_t)p.l;
        for(int xx=p.l;xx<p.r;++xx,++dst){size_t i=sy+(size_t)((uint64_t)(xx-ox)*a->w/w);*dst=local_composite(*dst,a,i);}
    }
}
static bool local_asset_icon(wm_canvas*c,int x,int y,const char*slot){
    const inh_asset_image*a=inh_asset_find_image(slot);
    if(!local_image_valid(a,256))return false;
    unsigned w=32,h=32;
    if(a->w>a->h)h=32u*a->h/a->w;else if(a->h>a->w)w=32u*a->w/a->h;
    if(!w)w=1;
    if(!h)h=1;
    local_scaled(c,a,(int64_t)x+(32-(int)w)/2,(int64_t)y+(32-(int)h)/2,w,h);return true;
}
static bool local_asset_bitmap(wm_canvas*c,int x,int y,unsigned w,unsigned h,const char*slot){
    const inh_asset_image*a=inh_asset_find_image(slot);
    if(!local_image_valid(a,256))return false;
    local_scaled(c,a,x,y,w,h);return true;
}
static bool local_asset_cursor(wm_canvas*c,int x,int y){
    const inh_asset_image*a=inh_asset_find_image("CURSOR_ARROW");
    if(!local_image_valid(a,64))return false;
    local_scaled(c,a,(int64_t)x-a->hotx,(int64_t)y-a->hoty,a->w,a->h);return true;
}
/* Preserve existing UI cell geometry. Oversized imported glyphs are
 * nearest-neighbor normalized; no unsupported font program execution. */
static bool local_asset_glyph(const char*slot,uint32_t code,wm_glyph*out,unsigned max_w,unsigned max_h,unsigned max_advance){
    inh_asset_glyph g;
    if(!out||!max_w||max_w>32||!max_h||max_h>32||!max_advance||max_advance>32||
       !inh_asset_find_glyph(slot,code,&g)||!g.w||g.w>32||!g.h||g.h>32||!g.advance||g.advance>64)return false;
    uint32_t allowed=g.w==32?UINT32_MAX:(UINT32_C(1)<<g.w)-1u;
    for(unsigned i=0;i<g.h;++i)if(g.rows[i]&~allowed)return false;
    unsigned w=g.w>max_w?max_w:g.w,h=g.h>max_h?max_h:g.h,advance=g.advance>max_advance?max_advance:g.advance;
    if(w>advance)w=advance;
    out->w=(uint8_t)w;out->h=(uint8_t)h;out->advance=(uint8_t)advance;
    for(unsigned y=0;y<32;++y)out->rows[y]=0;
    for(unsigned y=0;y<h;++y){uint32_t row=g.rows[y*g.h/h];for(unsigned x=0;x<w;++x)if(row&(UINT32_C(1)<<(x*g.w/w)))out->rows[y]|=UINT32_C(1)<<x;}
    return true;
}
static void local_asset_background(void*ctx,wm_canvas*c){
    (void)ctx;const inh_asset_image*a=inh_asset_find_image("DESKTOP_BITMAP");
    if(!local_image_valid(a,LOCAL_MAX_SIDE))return;
    wm_rect r;if(!local_clip(c,0,0,(unsigned)c->s.w,(unsigned)c->s.h,&r))return;
    if(a->w>(unsigned)c->s.w||a->h>(unsigned)c->s.h){local_scaled(c,a,0,0,(unsigned)c->s.w,(unsigned)c->s.h);return;}
    for(int y=r.t;y<r.b;++y){size_t sy=(size_t)(y%(int)a->h)*a->w;uint32_t*dst=c->s.pixels+(size_t)y*c->s.stride+(size_t)r.l;
        for(int x=r.l;x<r.r;++x,++dst)*dst=local_composite(*dst,a,sy+(unsigned)x%a->w);
    }
}
#endif
#endif
