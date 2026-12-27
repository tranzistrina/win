#ifndef INH_WM_INTERNAL_H
#define INH_WM_INTERNAL_H
#include "wm.h"
static inline int64_t wm_i_max(int64_t a,int64_t b){return a>b?a:b;}
static inline int64_t wm_i_min(int64_t a,int64_t b){return a<b?a:b;}
static inline bool wm_i_empty(wm_rect r){return r.l>=r.r || r.t>=r.b;}
static inline wm_rect wm_i_inter(wm_rect a,wm_rect b){
    wm_rect r={(int32_t)wm_i_max(a.l,b.l),(int32_t)wm_i_max(a.t,b.t),
               (int32_t)wm_i_min(a.r,b.r),(int32_t)wm_i_min(a.b,b.b)};
    return wm_i_empty(r)?(wm_rect){0,0,0,0}:r;
}
static inline wm_rect wm_i_surface(const wm_surface *s){return (wm_rect){0,0,s->w,s->h};}
/* Translate in int64_t before intersecting: valid drawing coordinates include INT32_MIN. */
static inline wm_rect wm_i_project(wm_rect local,int32_t x,int32_t y,wm_rect clip){
    int64_t l=wm_i_max((int64_t)local.l+x,clip.l), t=wm_i_max((int64_t)local.t+y,clip.t);
    int64_t r=wm_i_min((int64_t)local.r+x,clip.r), b=wm_i_min((int64_t)local.b+y,clip.b);
    return l<r && t<b?(wm_rect){(int32_t)l,(int32_t)t,(int32_t)r,(int32_t)b}:(wm_rect){0,0,0,0};
}
#endif
