#include "usergdi.h"
_Static_assert(UG_WINDOWS>=WM_MAX_WINDOWS,"window map fits compositor");

static ug_window *getwin(ug_state *u,uint16_t id){
    if(!u || !id) return NULL;
    for(size_t i=0;i<UG_WINDOWS;++i) if(u->windows[i].id==id){
        wm_info d;
        return wm_query(u->wm,u->windows[i].native,&d)==WM_OK?&u->windows[i]:NULL;
    }
    return NULL;
}
static void reap(ug_state *u){
    for(size_t i=0;i<UG_WINDOWS;++i) if(u->windows[i].id && !getwin(u,u->windows[i].id))
        u->windows[i].id=0;
    for(size_t i=0;i<UG_DCS;++i)
        if(u->dc[i].id && u->dc[i].hwnd && !getwin(u,u->dc[i].hwnd)) u->dc[i].id=0;
}
static ug_dc *getdc(ug_state *u,uint16_t id){
    if(!u || !id) return NULL;
    for(size_t i=0;i<UG_DCS;++i) if(u->dc[i].id==id)
        return !u->dc[i].hwnd || getwin(u,u->dc[i].hwnd)?&u->dc[i]:NULL;
    return NULL;
}
static uint16_t new_id(ug_state *u){
    if(u->next_id>=UINT16_MAX) return 0; /* 0 and FFFF reserved/never returned */
    return (uint16_t)u->next_id++;
}
bool ug_init(ug_state *u,w16_vm *v,wm_state *w){
    if(!u || !v || !w || !wm_surface_valid(&w->surface)) return false;
    volatile uint8_t *p=(volatile uint8_t *)u;
    for(size_t i=0;i<sizeof(*u);++i)p[i]=0;
    u->vm=v;u->wm=w;u->next_id=1;return true;
}
void ug_set_ticks(ug_state *u,uint32_t ms){if(u)u->ticks=ms;}
void ug_set_font(ug_state *u,wm_glyph_fn f,void *cookie){if(u){u->glyph=f;u->font=cookie;}}
uint16_t ug_bind_window(ug_state *u,wm_handle h){
    wm_info d;
    if(!u || u->wm->painting || wm_query(u->wm,h,&d)!=WM_OK) return 0;
    reap(u);size_t empty=UG_WINDOWS;
    for(size_t i=0;i<UG_WINDOWS;++i){
        if(!u->windows[i].id && empty==UG_WINDOWS) empty=i;
        else if(u->windows[i].id && u->windows[i].native==h) return u->windows[i].id;
    }
    if(empty==UG_WINDOWS) return 0;
    uint16_t id=new_id(u);if(!id)return 0;
    u->windows[empty].id=id;u->windows[empty].native=h;u->windows[empty].title[0]=0;
    return id;
}
wm_handle ug_native_window(ug_state *u,uint16_t h){ug_window *w=getwin(u,h);return w?w->native:0;}
const char *ug_title(ug_state *u,uint16_t h){ug_window *w=getwin(u,h);return w?w->title:NULL;}
bool ug_unbind_window(ug_state *u,uint16_t h){
    ug_window *w=getwin(u,h);if(!w || u->wm->painting) return false;
    (void)wm_invalidate(u->wm,w->native,NULL);w->id=0;reap(u);return true;
}
static bool intersects(const wm_surface *a,const wm_surface *b){
    uintptr_t x=(uintptr_t)a->pixels,y=(uintptr_t)b->pixels;
    return x<=y?y-x<a->words*sizeof(uint32_t):x-y<b->words*sizeof(uint32_t);
}
uint16_t ug_bind_dc(ug_state *u,uint16_t h,const wm_surface *s){
    if(!u || u->wm->painting || !wm_surface_valid(s) || intersects(&u->wm->surface,s))return 0;
    ug_window *w=getwin(u,h);
    if(h && !w)return 0;
    if(w){
        wm_info d;(void)wm_query(u->wm,w->native,&d);
        if(s->w!=d.bounds.r-d.bounds.l || s->h!=d.bounds.b-d.bounds.t)return 0;
    }
    reap(u);size_t empty=UG_DCS;
    for(size_t i=0;i<UG_DCS;++i){
        ug_dc *dc=&u->dc[i];
        if(!dc->id){if(empty==UG_DCS)empty=i;}
        else if((h && h==dc->hwnd) || intersects(s,&dc->target))return 0;
    }
    if(empty==UG_DCS)return 0;
    uint16_t id=new_id(u);if(!id)return 0;
    ug_dc *dc=&u->dc[empty];
    dc->id=id;dc->hwnd=h;dc->target=*s;dc->pen=dc->text=0;dc->brush=0xffffffu;dc->x=dc->y=0;
    if(w)(void)wm_invalidate(u->wm,w->native,NULL);
    return id;
}
bool ug_release_dc(ug_state *u,uint16_t id){
    ug_dc *dc=getdc(u,id);if(!dc || u->wm->painting)return false;
    ug_window *w=getwin(u,dc->hwnd);
    if(w)(void)wm_invalidate(u->wm,w->native,NULL);
    dc->id=0;return true;
}
static void move_words(uint32_t*d,const uint32_t*s,size_t n){
    if(d==s)return;
    if(d>s){while(n){--n;d[n]=s[n];}}
    else for(size_t i=0;i<n;++i)d[i]=s[i];
}
bool ug_move_resize(ug_state*u,uint16_t h,wm_rect bounds,uint32_t fill){
    if(!u||u->wm->painting||fill>0xffffffu)return false;
    ug_window*w=getwin(u,h);if(!w)return false;
    int64_t ww=(int64_t)bounds.r-bounds.l,hh=(int64_t)bounds.b-bounds.t;
    if(ww<=0||hh<=0||ww>WM_MAX_DIM||hh>WM_MAX_DIM)return false;
    ug_dc*dc=NULL;for(unsigned i=0;i<UG_DCS;++i)if(u->dc[i].id&&u->dc[i].hwnd==h){dc=&u->dc[i];break;}
    if(dc&&((size_t)ww>dc->target.words/(size_t)hh))return false;
    if(wm_set_bounds(u->wm,w->native,bounds)!=WM_OK)return false;
    if(dc){
        wm_surface*sf=&dc->target;size_t nw=(size_t)ww,nh=(size_t)hh,ow=(size_t)sf->w,oh=(size_t)sf->h;
        size_t rows=nh<oh?nh:oh,cols=nw<ow?nw:ow;
        if(nw>sf->stride){for(size_t y=rows;y;){--y;move_words(sf->pixels+y*nw,sf->pixels+y*sf->stride,cols);}}
        else {for(size_t y=0;y<rows;++y)move_words(sf->pixels+y*nw,sf->pixels+y*sf->stride,cols);}
        for(size_t y=0;y<nh;++y)for(size_t x=y<rows?cols:0;x<nw;++x)sf->pixels[y*nw+x]=fill;
        sf->w=(int32_t)nw;sf->h=(int32_t)nh;sf->stride=nw;
    }
    return true;
}
bool ug_clear_dc(ug_state*u,uint16_t hdc,uint32_t color){
    ug_dc*dc=getdc(u,hdc);if(!dc||color>0xffffffu||u->wm->painting)return false;
    wm_canvas c;if(!wm_canvas_for(&c,&dc->target))return false;
    wm_fill(&c,(wm_rect){0,0,dc->target.w,dc->target.h},color);
    ug_window*w=getwin(u,dc->hwnd);if(w)(void)wm_invalidate(u->wm,w->native,NULL);
    return true;
}
bool ug_dc_colors(ug_state *u,uint16_t id,uint32_t pen,uint32_t brush,uint32_t text){
    ug_dc *dc=getdc(u,id); if(!dc || u->wm->painting || (pen|brush|text)>0xffffffu)return false;
    dc->pen=pen;dc->brush=brush;dc->text=text;return true;
}
bool ug_take_quit(ug_state *u,uint16_t task,uint16_t *code){
    if(!u || !task || !code) return false;
    for(size_t i=0;i<W16_MAX_TASKS;++i)if(u->quit[i].task==task){
        *code=u->quit[i].code;u->quit[i].task=0;return true;
    }
    return false;
}
void ug_paint(void *cookie,wm_handle h,const wm_info *d,wm_canvas *c){
    ug_state *u=cookie;if(!u || !h || !d || !c)return;
    for(size_t i=0;i<UG_DCS;++i){
        ug_dc *dc=&u->dc[i];ug_window *w=dc->id?getwin(u,dc->hwnd):NULL;
        if(!w || w->native!=h)continue;
        int32_t ww=d->bounds.r-d->bounds.l,hh=d->bounds.b-d->bounds.t;
        if(ww>dc->target.w)ww=dc->target.w;
        if(hh>dc->target.h)hh=dc->target.h;
        (void)wm_blit(c,0,0,&dc->target,(wm_rect){0,0,ww,hh});
    }
}
static void put16(uint8_t *p,uint16_t x){p[0]=(uint8_t)x;p[1]=(uint8_t)(x>>8);}
static int32_t signed16(uint32_t v){return (v&0x8000u)?(int32_t)(v&0xffffu)-65536:(int32_t)(v&0xffffu);}
static uint32_t pack(int32_t x,int32_t y){return (uint32_t)(uint16_t)x|((uint32_t)(uint16_t)y<<16);}
static uint32_t swaprb(uint32_t c){return ((c&255u)<<16)|(c&0xff00u)|((c>>16)&255u);}
static w16_err read_title(w16_vm *v,w16_far ptr,char *out){
    if(!ptr)return W16_E_SELECTOR;
    uint32_t off=w16_off(ptr);
    for(size_t i=0;i<=UG_TITLE_MAX;++i){
        if(off+i>=65536u)return W16_E_BOUNDS;
        w16_err e=w16_mem_read(v,w16_ptr(w16_sel(ptr),(uint16_t)(off+i)),&out[i],1);
        if(e!=W16_OK)return e;
        if(!out[i])return W16_OK;
    }
    return W16_E_STRING;
}
static w16_err show(ug_state *u,ug_window *w,uint32_t cmd,uint32_t *r){
    wm_info d; (void)wm_query(u->wm,w->native,&d);
    *r=(d.flags&WM_VISIBLE)?1u:0u;
    bool activate=cmd==1 || cmd==5 || cmd==9;
    if(cmd!=0 && cmd!=4 && cmd!=8 && !activate)return W16_E_UNSUPPORTED;
    if(activate){
        /* Fixed-geometry top-level windows only; no minimize/maximize state.
           Preflight focus capacity before unhiding the window. */
        if(d.parent || !(d.flags&WM_FOCUSABLE))return W16_E_UNSUPPORTED;
        wm_handle old=wm_get_focus(u->wm);
        size_t needed=old==w->native?0u:old?2u:1u;
        if(needed>WM_QUEUE_CAPACITY-wm_pending(u->wm))return W16_E_BUSY;
    }
    wm_status s=wm_show(u->wm,w->native,cmd!=0);
    if(s!=WM_OK)return W16_E_BUSY;
    if(activate){
        (void)wm_raise(u->wm,w->native);
        (void)wm_set_focus(u->wm,w->native);
    }
    return W16_OK;
}
static w16_err user_proc(void *cookie,w16_vm *v,const w16_call *c,uint32_t *r){
    ug_state *u=cookie;if(v!=u->vm || c->module!=u->user)return W16_E_HANDLE;
    if(u->wm->painting)return W16_E_BUSY;
    const uint32_t *a=c->value;*r=0;
    if(c->ordinal==13){*r=u->ticks;return W16_OK;}
    if(c->ordinal==6){
        uint16_t task=w16_current_task(v);if(!task)return W16_E_NOT_FOUND;
        size_t empty=W16_MAX_TASKS;
        for(size_t i=0;i<W16_MAX_TASKS;++i){
            if(u->quit[i].task==task){u->quit[i].code=(uint16_t)a[0];return W16_OK;}
            if(!u->quit[i].task && empty==W16_MAX_TASKS)empty=i;
        }
        if(empty==W16_MAX_TASKS)return W16_E_TABLE;
        u->quit[empty].task=task;u->quit[empty].code=(uint16_t)a[0];return W16_OK;
    }
    ug_window *w=getwin(u,(uint16_t)a[0]);
    if(c->ordinal==47){*r=w!=NULL;return W16_OK;}
    if(!w)return (c->ordinal==42 || c->ordinal==53)?W16_OK:W16_E_HANDLE;
    switch(c->ordinal){
    case 33:{
        wm_info d;(void)wm_query(u->wm,w->native,&d);
        uint8_t rect[8]={0,0,0,0,0,0,0,0};
        put16(rect+4,(uint16_t)(d.bounds.r-d.bounds.l));put16(rect+6,(uint16_t)(d.bounds.b-d.bounds.t));
        return w16_mem_write(v,a[1],rect,8);
    }
    case 37:{
        char staged[UG_TITLE_MAX+1u]; w16_err e=read_title(v,a[1],staged);
        if(e!=W16_OK)return e;
        for(size_t i=0;i<=UG_TITLE_MAX;++i){w->title[i]=staged[i];if(!staged[i])break;}
        (void)wm_invalidate(u->wm,w->native,NULL);return W16_OK;
    }
    case 42:return show(u,w,a[1],r);
    case 53:
        if(wm_destroy(u->wm,w->native)!=WM_OK)return W16_E_BUSY;
        reap(u);*r=1;return W16_OK;
    default:return W16_E_UNSUPPORTED;
    }
}
static void changed(ug_state *u,ug_dc *dc){
    ug_window *w=getwin(u,dc->hwnd);if(w)(void)wm_invalidate(u->wm,w->native,NULL);
}
static w16_err gdi_proc(void *cookie,w16_vm *v,const w16_call *c,uint32_t *r){
    ug_state *u=cookie;if(v!=u->vm || c->module!=u->gdi)return W16_E_HANDLE;
    if(u->wm->painting)return W16_E_BUSY;
    const uint32_t *a=c->value;*r=c->ordinal==20 || c->ordinal==31?UG_COLOR_INVALID:0;
    ug_dc *dc=getdc(u,(uint16_t)a[0]);if(!dc)return W16_OK;
    wm_canvas cv;if(!wm_canvas_for(&cv,&dc->target))return W16_E_ARGUMENT;
    int32_t x=signed16(a[1]),y=signed16(a[2]);
    bool on=x>=0 && x<cv.s.w && y>=0 && y<cv.s.h;
    size_t off=on?(size_t)y*cv.s.stride+(size_t)x:0;
    switch(c->ordinal){
    case 20:*r=pack(dc->x,dc->y);dc->x=x;dc->y=y;return W16_OK;
    case 19:{
        /* wm_line includes both endpoints; Win16 LineTo excludes the ending point. */
        uint32_t before=on?cv.s.pixels[off]:0;
        wm_line(&cv,dc->x,dc->y,x,y,dc->pen);
        if(on)cv.s.pixels[off]=before;
        dc->x=x;dc->y=y;break;
    }
    case 27:{
        wm_rect rc={x,y,signed16(a[3]),signed16(a[4])};
        if(rc.r<=rc.l || rc.b<=rc.t)return W16_OK;
        wm_fill(&cv,rc,dc->brush);wm_frame(&cv,rc,dc->pen);break;
    }
    case 31:
        if(!on || a[3]>0xffffffu)return W16_OK; /* palette references unsupported */
        wm_pixel(&cv,x,y,swaprb(a[3]));*r=a[3];changed(u,dc);return W16_OK;
    case 33:{
        int32_t n=signed16(a[4]);
        if(n<0 || n>(int32_t)UG_TEXT_MAX)return W16_E_UNSUPPORTED;
        if(!n){*r=1;return W16_OK;}
        if(!u->glyph)return W16_E_UNSUPPORTED;
        uint8_t bytes[UG_TEXT_MAX]; uint32_t cps[UG_TEXT_MAX];
        w16_err e=w16_mem_read(v,a[3],bytes,(uint32_t)n);if(e!=W16_OK)return e;
        for(int32_t i=0;i<n;++i){if(bytes[i]>127u)return W16_E_UNSUPPORTED;cps[i]=bytes[i];}
        wm_text(&cv,x,y,cps,(size_t)n,u->glyph,u->font,dc->text);break;
    }
    default:return W16_E_UNSUPPORTED;
    }
    *r=1;changed(u,dc);return W16_OK;
}
static const uint16_t user_ord[]={6,13,33,37,42,47,53};
static const uint16_t gdi_ord[]={19,20,27,31,33};
w16_err ug_install(ug_state *u,uint16_t user,uint16_t gdi){
    if(!u || !user || !gdi || u->user || u->gdi)return W16_E_ARGUMENT;
    w16_vm *v=u->vm;
    if(w16_module_find(v,"USER")!=user || w16_module_find(v,"GDI")!=gdi)return W16_E_HANDLE;
    size_t i=0,j=0;w16_err e=W16_OK;
    for(;i<sizeof(user_ord)/sizeof(*user_ord);++i){
        e=w16_hook_known(v,user,user_ord[i],user_proc,u);if(e!=W16_OK)goto fail;
    }
    for(;j<sizeof(gdi_ord)/sizeof(*gdi_ord);++j){
        e=w16_hook_known(v,gdi,gdi_ord[j],gdi_proc,u);if(e!=W16_OK)goto fail;
    }
    u->user=user;u->gdi=gdi;return W16_OK;
fail:
    while(j)(void)w16_hook_remove(v,gdi,gdi_ord[--j]);
    while(i)(void)w16_hook_remove(v,user,user_ord[--i]);
    return e;
}
