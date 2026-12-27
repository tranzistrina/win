#include "wm_int.h"

bool wm_surface_valid(const wm_surface *s){
    if(!s || !s->pixels || s->w<1 || s->h<1 || s->w>WM_MAX_DIM || s->h>WM_MAX_DIM) return false;
    size_t w=(size_t)s->w,h=(size_t)s->h;
    return s->words<=SIZE_MAX/sizeof(uint32_t) && s->stride>=w && s->words>=w &&
           h-1<=(s->words-w)/s->stride;
}
bool wm_canvas_for(wm_canvas *c,const wm_surface *s){
    if(!c || !wm_surface_valid(s)) return false;
    c->s=*s; c->ox=0; c->oy=0; c->clip=wm_i_surface(s);
    return true;
}
static wm_rect safe_clip(const wm_canvas *c){
    if(!c || !wm_surface_valid(&c->s)) return (wm_rect){0,0,0,0};
    return wm_i_inter(c->clip,wm_i_surface(&c->s));
}
void wm_clip(wm_canvas *c,wm_rect local){
    if(c) c->clip=wm_i_project(local,c->ox,c->oy,safe_clip(c));
}
static uint32_t *at(const wm_surface *s,int32_t x,int32_t y){
    return &s->pixels[(size_t)y*s->stride+(size_t)x];
}
void wm_pixel(wm_canvas *c,int32_t x,int32_t y,uint32_t color){
    wm_rect a=safe_clip(c); if(wm_i_empty(a)) return;
    int64_t xx=(int64_t)x+c->ox, yy=(int64_t)y+c->oy;
    if(xx>=a.l && xx<a.r && yy>=a.t && yy<a.b) *at(&c->s,(int32_t)xx,(int32_t)yy)=color;
}
void wm_fill(wm_canvas *c,wm_rect local,uint32_t color){
    if(!c) return;
    wm_rect r=wm_i_project(local,c->ox,c->oy,safe_clip(c));
    for(int32_t y=r.t;y<r.b;++y){
        uint32_t *p=at(&c->s,r.l,y);
        for(int32_t x=r.l;x<r.r;++x) *p++=color;
    }
}
void wm_frame(wm_canvas *c,wm_rect r,uint32_t color){
    if(wm_i_empty(r)) return;
    wm_fill(c,(wm_rect){r.l,r.t,r.r,r.t+1},color);
    wm_fill(c,(wm_rect){r.l,r.b-1,r.r,r.b},color);
    wm_fill(c,(wm_rect){r.l,r.t,r.l+1,r.b},color);
    wm_fill(c,(wm_rect){r.r-1,r.t,r.r,r.b},color);
}
static uint64_t magnitude(int64_t n){return (uint64_t)(n<0?-n:n);}
static void swap64(int64_t *a,int64_t *b){int64_t t=*a; *a=*b; *b=t;}
void wm_line(wm_canvas *c,int32_t x0,int32_t y0,int32_t x1,int32_t y1,uint32_t color){
    wm_rect a=safe_clip(c); if(wm_i_empty(a)) return;
    int64_t x=(int64_t)x0+c->ox, y=(int64_t)y0+c->oy;
    int64_t xe=(int64_t)x1+c->ox, ye=(int64_t)y1+c->oy;
    /* Canonicalise direction; sample only the major coordinates in the actual clip.
       Delta magnitudes <= UINT32_MAX, so k*minor + major/2 fits in uint64_t. */
    bool steep=magnitude(ye-y)>magnitude(xe-x);
    int64_t major_lo=steep?a.t:a.l, major_hi=steep?a.b:a.r;
    int64_t minor_lo=steep?a.l:a.t, minor_hi=steep?a.r:a.b;
    if(steep){swap64(&x,&y);swap64(&xe,&ye);}
    if(x>xe){swap64(&x,&xe);swap64(&y,&ye);}
    uint64_t major=(uint64_t)(xe-x), minor=magnitude(ye-y);
    int64_t low=wm_i_max(x,major_lo), high=wm_i_min(xe,major_hi-1);
    for(int64_t i=low;i<=high;++i){
        uint64_t off=major?(((uint64_t)(i-x)*minor+major/2u)/major):0;
        int64_t j=ye>=y?y+(int64_t)off:y-(int64_t)off;
        if(j>=minor_lo && j<minor_hi)
            *at(&c->s,(int32_t)(steep?j:i),(int32_t)(steep?i:j))=color;
    }
}
static size_t used_bytes(const wm_surface *s){
    return (((size_t)s->h-1u)*s->stride+(size_t)s->w)*sizeof(uint32_t);
}
/* Range comparison is on uintptr_t (never order unrelated C pointers). */
static bool can_blit(const wm_surface *d,const wm_surface *s){
    if(d->pixels==s->pixels) return d->stride==s->stride;
    uintptr_t x=(uintptr_t)d->pixels,y=(uintptr_t)s->pixels;
    return x<y?y-x>=used_bytes(d):x-y>=used_bytes(s);
}
bool wm_blit(wm_canvas *c,int32_t x,int32_t y,const wm_surface *s,wm_rect r){
    if(!c || !wm_surface_valid(&c->s) || !wm_surface_valid(s) || !can_blit(&c->s,s)) return false;
    wm_rect clip=safe_clip(c); if(wm_i_empty(r) || wm_i_empty(clip)) return true;
    int64_t dx=(int64_t)x+c->ox,dy=(int64_t)y+c->oy;
    int64_t i0=wm_i_max(0,wm_i_max(-(int64_t)r.l,clip.l-dx));
    int64_t j0=wm_i_max(0,wm_i_max(-(int64_t)r.t,clip.t-dy));
    int64_t i1=wm_i_min((int64_t)r.r-r.l,wm_i_min((int64_t)s->w-r.l,clip.r-dx));
    int64_t j1=wm_i_min((int64_t)r.b-r.t,wm_i_min((int64_t)s->h-r.t,clip.b-dy));
    if(i0>=i1 || j0>=j1) return true;
    int32_t sx=(int32_t)(r.l+i0), sy=(int32_t)(r.t+j0);
    int32_t tx=(int32_t)(dx+i0), ty=(int32_t)(dy+j0);
    int32_t w=(int32_t)(i1-i0),h=(int32_t)(j1-j0);
    bool same=c->s.pixels==s->pixels;
    for(int32_t j=0;j<h;++j){
        int32_t k=same && ty>sy?h-j-1:j;
        uint32_t *dst=at(&c->s,tx,ty+k); const uint32_t *src=at(s,sx,sy+k);
        if(same && ty==sy && tx>sx){for(int32_t i=w;i>0;--i) dst[i-1]=src[i-1];}
        else {for(int32_t i=0;i<w;++i) dst[i]=src[i];}
    }
    return true;
}
void wm_text(wm_canvas *c,int32_t x,int32_t y,const uint32_t *cp,size_t n,
             wm_glyph_fn lookup,void *font,uint32_t color){
    wm_rect r=safe_clip(c); if(wm_i_empty(r) || !cp || !lookup) return;
    int64_t xx=(int64_t)x+c->ox,yy=(int64_t)y+c->oy;
    if(yy>=r.b || yy+32<=r.t) return;
    for(size_t i=0;i<n && xx<r.r;++i){
        wm_glyph g;
        if(!lookup(font,cp[i],&g) || g.w>32 || g.h>32) continue;
        for(uint8_t row=0;row<g.h;++row) if(yy+row>=r.t && yy+row<r.b){
            uint32_t mask=g.rows[row];
            for(uint8_t col=0;col<g.w;++col) if((mask&(UINT32_C(1)<<col)) &&
                    xx+col>=r.l && xx+col<r.r)
                *at(&c->s,(int32_t)(xx+col),(int32_t)(yy+row))=color;
        }
        xx+=g.advance;
    }
}
