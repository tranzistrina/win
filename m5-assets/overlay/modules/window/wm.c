#include "wm_int.h"

_Static_assert(WM_MAX_WINDOWS<256u,"handle index must fit in eight bits");
_Static_assert(WM_QUEUE_CAPACITY>=3u,"focus + button transaction must fit");
/* Keep required accesses at their declared natural widths. In an MMU-off
 * guest a combined, misaligned 64-bit load/store can fault. Volatile scalar
 * destinations also prevent compilers lowering these copies to libc memcpy. */
static void copy_info(volatile wm_info *d,const wm_info *s){
    d->parent=s->parent;
    d->bounds.l=s->bounds.l; d->bounds.t=s->bounds.t;
    d->bounds.r=s->bounds.r; d->bounds.b=s->bounds.b;
    d->color=s->color; d->flags=s->flags; d->tag=s->tag;
}
static void copy_message(volatile wm_message *d,const wm_message *s){
    d->kind=s->kind; d->target=s->target; d->x=s->x; d->y=s->y;
    d->a=s->a; d->b=s->b;
}
static wm_handle handle_for(const wm_state *w,size_t i){
    return (w->slots[i].generation<<8)|(uint32_t)(i+1);
}
static const wm_slot *slot_for(const wm_state *w,wm_handle h){
    unsigned n=h&255u;
    if(!w || n==0 || n>WM_MAX_WINDOWS) return NULL;
    const wm_slot *s=&w->slots[n-1];
    return s->live && s->generation==(h>>8)?s:NULL;
}
static wm_slot *mut_slot(wm_state *w,wm_handle h){
    return slot_for(w,h)?&w->slots[(h&255u)-1u]:NULL;
}
static bool good_rect(wm_rect r){
    int64_t ww=(int64_t)r.r-r.l, hh=(int64_t)r.b-r.t;
    return r.l>=-32768 && r.l<=32767 && r.t>=-32768 && r.t<=32767 &&
           ww>0 && ww<=WM_MAX_DIM && hh>0 && hh<=WM_MAX_DIM;
}
static wm_rect translated(wm_rect r,int32_t dx,int32_t dy){
    return (wm_rect){r.l+dx,r.t+dy,r.r+dx,r.b+dy};
}
wm_status wm_screen_bounds(const wm_state *w,wm_handle h,wm_rect *abs,wm_rect *visible){
    if(!w || (!abs && !visible)) return WM_INVALID;
    if(!h){
        if(abs) *abs=wm_i_surface(&w->surface);
        if(visible) *visible=wm_i_surface(&w->surface);
        return WM_OK;
    }
    const wm_slot *s=slot_for(w,h); if(!s) return WM_INVALID;
    wm_rect raw=s->info.bounds, vis=(s->info.flags&WM_VISIBLE)?raw:(wm_rect){0,0,0,0};
    for(wm_handle p=s->info.parent;p;){
        s=slot_for(w,p);
        if(!s) return WM_INVALID;
        wm_rect parent=s->info.bounds; /* <=64 ancestors at <=32768 per coordinate */
        raw=translated(raw,parent.l,parent.t);
        if(s->info.flags&WM_VISIBLE){
            vis=wm_i_inter(vis,(wm_rect){0,0,parent.r-parent.l,parent.b-parent.t});
            if(!wm_i_empty(vis)) vis=translated(vis,parent.l,parent.t);
        } else vis=(wm_rect){0,0,0,0};
        p=s->info.parent;
    }
    if(abs) *abs=raw;
    if(visible) *visible=wm_i_inter(vis,wm_i_surface(&w->surface));
    return WM_OK;
}
static bool under(const wm_state *w,wm_handle h,wm_handle root){
    if(!root) return true;
    while(h){
        if(h==root) return true;
        const wm_slot *s=slot_for(w,h);
        if(!s) return false;
        h=s->info.parent;
    }
    return false;
}
static size_t index_of(const wm_state *w,wm_handle h){
    size_t i=0;
    for(;i<w->count;++i) if(handle_for(w,w->order[i])==h) break;
    return i;
}
static size_t end_subtree(const wm_state *w,size_t i){
    wm_handle root=handle_for(w,w->order[i++]);
    while(i<w->count && under(w,handle_for(w,w->order[i]),root)) ++i;
    return i;
}
static void add_damage(wm_state *w,wm_rect r){
    if(wm_i_empty(r)) return;
    if(wm_i_empty(w->dirty)) w->dirty=r;
    else {
        w->dirty=(wm_rect){(int32_t)wm_i_min(w->dirty.l,r.l),(int32_t)wm_i_min(w->dirty.t,r.t),
                           (int32_t)wm_i_max(w->dirty.r,r.r),(int32_t)wm_i_max(w->dirty.b,r.b)};
    }
}
static void expose(wm_state *w,wm_handle h){
    wm_rect r; if(wm_screen_bounds(w,h,NULL,&r)==WM_OK) add_damage(w,r);
}
static size_t ring_pos(const wm_state *w,size_t i){return (w->qhead+i)%WM_QUEUE_CAPACITY;}
static void enqueue(wm_state *w,wm_message e){copy_message(&w->queue[ring_pos(w,w->qcount)],&e); ++w->qcount;}
static bool admit(wm_state *w,size_t n){
    if(n<=WM_QUEUE_CAPACITY-w->qcount) return true;
    if(w->rejections!=UINT32_MAX) ++w->rejections;
    return false;
}
static bool visible_chain(const wm_state *w,wm_handle h){
    while(h){
        const wm_slot *s=slot_for(w,h);
        if(!s || !(s->info.flags&WM_VISIBLE)) return false;
        h=s->info.parent;
    }
    return true; /* distinct from on-screen (a fully obscured window may retain focus) */
}
static size_t focus_count(const wm_state *w,wm_handle h){
    return w->focus==h?0u:(size_t)(w->focus!=0)+(size_t)(h!=0);
}
static void change_focus(wm_state *w,wm_handle h){
    if(w->focus==h) return;
    if(w->focus){enqueue(w,(wm_message){WM_EV_FOCUS_OUT,w->focus,0,0,h,0});expose(w,w->focus);}
    wm_handle old=w->focus;
    w->focus=h;
    if(h){enqueue(w,(wm_message){WM_EV_FOCUS_IN,h,0,0,old,0});expose(w,h);}
}
wm_status wm_init(wm_state *w,const wm_surface *s,uint32_t bg){
    if(!w || !wm_surface_valid(s)) return WM_INVALID;
    wm_surface keep=*s;
    volatile unsigned char *p=(volatile unsigned char *)w;
    for(size_t i=0;i<sizeof(*w);++i) p[i]=0; /* no implicit libc call */
    for(size_t i=0;i<WM_MAX_WINDOWS;++i) w->slots[i].generation=1;
    w->surface=keep; w->desktop_color=bg; w->dirty=wm_i_surface(&keep);
    return WM_OK;
}
wm_status wm_create(wm_state *w,const wm_info *d,wm_handle *out){
    if(!w || !d || !out || !good_rect(d->bounds) || (d->flags&~(uint32_t)(WM_VISIBLE|WM_FOCUSABLE)) ||
       (d->parent && !slot_for(w,d->parent))) return WM_INVALID;
    if(w->painting) return WM_BUSY;
    size_t i=0;
    while(i<WM_MAX_WINDOWS && (w->slots[i].live || w->slots[i].generation==0)) ++i;
    if(i==WM_MAX_WINDOWS) return WM_FULL;
    size_t position=d->parent?end_subtree(w,index_of(w,d->parent)):w->count;
    for(size_t k=w->count;k>position;--k) w->order[k]=w->order[k-1];
    w->order[position]=(uint8_t)i; ++w->count; copy_info(&w->slots[i].info,d); w->slots[i].live=true;
    wm_handle h=handle_for(w,i); expose(w,h); *out=h; return WM_OK;
}
wm_status wm_destroy(wm_state *w,wm_handle h){
    if(!slot_for(w,h)) return WM_INVALID;
    if(w->painting) return WM_BUSY;
    expose(w,h);
    size_t pos=index_of(w,h),end=end_subtree(w,pos),kept=0;
    if(w->focus && under(w,w->focus,h)) w->focus=0; /* dead recipient cannot observe FOCUS_OUT */
    if(w->capture && under(w,w->capture,h)) w->capture=0;
    for(size_t j=0;j<w->qcount;++j){
        wm_message e=w->queue[ring_pos(w,j)];
        if(!under(w,e.target,h)){
            if((e.kind==WM_EV_FOCUS_IN || e.kind==WM_EV_FOCUS_OUT) && under(w,e.a,h)) e.a=0;
            copy_message(&w->queue[ring_pos(w,kept++)],&e);
        }
    }
    w->qcount=kept;
    for(size_t j=pos;j<end;++j){
        wm_slot *s=&w->slots[w->order[j]]; s->live=false;
        s->generation=s->generation==UINT32_C(0xFFFFFF)?0:s->generation+1; /* retire on wrap */
    }
    for(size_t j=end;j<w->count;++j) w->order[pos+j-end]=w->order[j];
    w->count-=end-pos;
    return WM_OK;
}
wm_status wm_query(const wm_state *w,wm_handle h,wm_info *out){
    const wm_slot *s=slot_for(w,h); if(!s || !out) return WM_INVALID;
    copy_info(out,&s->info); return WM_OK;
}
wm_status wm_set_bounds(wm_state *w,wm_handle h,wm_rect r){
    wm_slot *s=mut_slot(w,h); if(!s || !good_rect(r)) return WM_INVALID;
    if(w->painting) return WM_BUSY;
    expose(w,h); s->info.bounds=r; expose(w,h); return WM_OK;
}
wm_status wm_show(wm_state *w,wm_handle h,bool show){
    wm_slot *s=mut_slot(w,h); if(!s) return WM_INVALID;
    if(w->painting) return WM_BUSY;
    if(!!(s->info.flags&WM_VISIBLE)==show) return WM_OK;
    if(!show){
        if(w->focus && under(w,w->focus,h)){
            if(!admit(w,1)) return WM_FULL;
            change_focus(w,0);
        }
        if(w->capture && under(w,w->capture,h)) w->capture=0;
        expose(w,h); s->info.flags&=~(uint32_t)WM_VISIBLE;
    } else {s->info.flags|=WM_VISIBLE; expose(w,h);}
    return WM_OK;
}
wm_status wm_set_color(wm_state *w,wm_handle h,uint32_t color){
    if(!w || (h && !slot_for(w,h))) return WM_INVALID;
    if(w->painting) return WM_BUSY;
    if(h) mut_slot(w,h)->info.color=color; else w->desktop_color=color;
    expose(w,h); return WM_OK;
}
static wm_status restack(wm_state *w,wm_handle h,bool raise){
    const wm_slot *s=slot_for(w,h); if(!s) return WM_INVALID;
    if(w->painting) return WM_BUSY;
    size_t start=index_of(w,h),end=end_subtree(w,start),n=end-start,pos;
    if(s->info.parent){
        size_t par=index_of(w,s->info.parent);
        pos=raise?end_subtree(w,par)-n:par+1;
    } else pos=raise?w->count-n:0;
    if(pos!=start){
        uint8_t tmp[WM_MAX_WINDOWS];
        for(size_t j=0;j<n;++j) tmp[j]=w->order[start+j];
        if(pos<start){for(size_t j=start;j>pos;--j) w->order[j+n-1]=w->order[j-1];}
        else {for(size_t j=start;j<pos;++j) w->order[j]=w->order[j+n];}
        for(size_t j=0;j<n;++j) w->order[pos+j]=tmp[j];
        expose(w,h);
    }
    return WM_OK;
}
wm_status wm_raise(wm_state *w,wm_handle h){return restack(w,h,true);}
wm_status wm_lower(wm_state *w,wm_handle h){return restack(w,h,false);}
wm_handle wm_at(const wm_state *w,int32_t x,int32_t y){
    if(!w) return 0;
    for(size_t i=w->count;i>0;--i){
        wm_handle h=handle_for(w,w->order[i-1]); wm_rect r;
        if(wm_screen_bounds(w,h,NULL,&r)==WM_OK && x>=r.l && x<r.r && y>=r.t && y<r.b)
            return h;
    }
    return 0;
}
wm_handle wm_order_at(const wm_state *w,size_t i){return (w && i<w->count)?handle_for(w,w->order[i]):0;}
wm_status wm_set_focus(wm_state *w,wm_handle h){
    if(!w) return WM_INVALID;
    if(w->painting) return WM_BUSY;
    if(h){
        const wm_slot *s=slot_for(w,h);
        if(!s || !(s->info.flags&WM_FOCUSABLE) || !visible_chain(w,h)) return WM_INVALID;
    }
    if(!admit(w,focus_count(w,h))) return WM_FULL;
    change_focus(w,h); return WM_OK;
}
wm_status wm_set_capture(wm_state *w,wm_handle h){
    if(!w || (h && (!slot_for(w,h) || !visible_chain(w,h)))) return WM_INVALID;
    if(w->painting) return WM_BUSY;
    w->capture=h; return WM_OK;
}
wm_handle wm_get_focus(const wm_state *w){return w?w->focus:0;}
wm_handle wm_get_capture(const wm_state *w){return w?w->capture:0;}
size_t wm_pending(const wm_state *w){return w?w->qcount:0;}
uint32_t wm_rejected(const wm_state *w){return w?w->rejections:0;}
static wm_status post(wm_state *w,wm_message e){
    if(!w) return WM_INVALID;
    if(w->painting) return WM_BUSY;
    if(!admit(w,1)) return WM_FULL;
    enqueue(w,e);return WM_OK;
}
wm_status wm_post(wm_state *w,wm_handle h,uint32_t a,uint32_t b){
    if(!slot_for(w,h)) return WM_INVALID;
    return post(w,(wm_message){WM_EV_USER,h,0,0,a,b});
}
wm_status wm_poll(wm_state *w,wm_message *out){
    if(!w || !out) return WM_INVALID;
    if(w->painting) return WM_BUSY;
    if(w->qcount){
        copy_message(out,&w->queue[w->qhead]); w->qhead=ring_pos(w,1); --w->qcount; return WM_OK;
    }
    if(!w->announced && !wm_i_empty(w->dirty)){
        wm_rect r=w->dirty;
        *out=(wm_message){WM_EV_REPAINT,0,r.l,r.t,(uint32_t)(r.r-r.l),(uint32_t)(r.b-r.t)};
        w->announced=true;
        return WM_OK;
    }
    return WM_EMPTY;
}
wm_status wm_input_key(wm_state *w,bool down,uint32_t key,uint32_t mods){
    if(!w) return WM_INVALID;
    if(!w->focus) return WM_NO_TARGET;
    return post(w,(wm_message){down?WM_EV_KEY_DOWN:WM_EV_KEY_UP,w->focus,0,0,key,mods});
}
wm_status wm_input_text(wm_state *w,uint32_t cp,uint32_t mods){
    if(!w || cp>UINT32_C(0x10ffff) || (cp>=UINT32_C(0xd800) && cp<=UINT32_C(0xdfff))) return WM_INVALID;
    if(!w->focus) return WM_NO_TARGET;
    return post(w,(wm_message){WM_EV_TEXT,w->focus,0,0,cp,mods});
}
static int32_t sat32(int64_t v){
    if(v<INT32_MIN) return INT32_MIN;
    if(v>INT32_MAX) return INT32_MAX;
    return (int32_t)v;
}
wm_status wm_input_pointer(wm_state *w,wm_event k,int32_t x,int32_t y,uint32_t button,uint32_t mods){
    if(!w || (k!=WM_EV_POINTER_MOVE && k!=WM_EV_BUTTON_DOWN && k!=WM_EV_BUTTON_UP)) return WM_INVALID;
    if(w->painting) return WM_BUSY;
    wm_handle h=w->capture?w->capture:wm_at(w,x,y);
    wm_rect raw={0,0,0,0};
    if(h && wm_screen_bounds(w,h,&raw,NULL)!=WM_OK) return WM_INVALID;
    wm_message e={k,h,sat32((int64_t)x-raw.l),sat32((int64_t)y-raw.t),button,mods};
    if(k==WM_EV_POINTER_MOVE && w->qcount){
        wm_message *last=&w->queue[ring_pos(w,w->qcount-1)];
        if(last->kind==k && last->target==h && last->a==button && last->b==mods){
            copy_message(last,&e);return WM_OK;
        }
    }
    bool activate=k==WM_EV_BUTTON_DOWN && !w->capture;
    wm_handle candidate=w->focus,top=h;
    if(activate){
        candidate=h;
        while(candidate && !(slot_for(w,candidate)->info.flags&WM_FOCUSABLE))
            candidate=slot_for(w,candidate)->info.parent;
        while(top && slot_for(w,top)->info.parent) top=slot_for(w,top)->info.parent;
    }
    if(!admit(w,1+focus_count(w,candidate))) return WM_FULL;
    if(activate){
        if(top) (void)wm_raise(w,top);
        change_focus(w,candidate);
    }
    enqueue(w,e);return WM_OK;
}
wm_status wm_invalidate(wm_state *w,wm_handle h,const wm_rect *r){
    wm_rect raw,vis;
    if(!w || wm_screen_bounds(w,h,&raw,&vis)!=WM_OK) return WM_INVALID;
    if(w->painting) return WM_BUSY;
    add_damage(w,r?wm_i_project(*r,raw.l,raw.t,vis):vis);
    return WM_OK;
}
bool wm_damage(const wm_state *w,wm_rect *r){
    if(!w || wm_i_empty(w->dirty)) return false;
    if(r) *r=w->dirty;
    return true;
}
#ifdef INH_LOCAL_ASSETS
static wm_status render_impl(wm_state *w,wm_painter draw,void *user,wm_background background){
#else
wm_status wm_render(wm_state *w,wm_painter draw,void *user){
#endif
    if(!w) return WM_INVALID;
    if(w->painting) return WM_BUSY;
    if(wm_i_empty(w->dirty)) return WM_EMPTY;
    w->painting=true; wm_rect dmg=w->dirty;
    wm_canvas c; (void)wm_canvas_for(&c,&w->surface); c.clip=dmg;
    wm_fill(&c,dmg,w->desktop_color);
#ifdef INH_LOCAL_ASSETS
    if(background)background(user,&c);
#endif
    for(size_t i=0;i<w->count;++i){
        size_t j=w->order[i]; wm_handle h=handle_for(w,j); wm_rect raw,vis;
        (void)wm_screen_bounds(w,h,&raw,&vis); vis=wm_i_inter(dmg,vis);
        if(wm_i_empty(vis)) continue;
        (void)wm_canvas_for(&c,&w->surface);
        c.ox=raw.l; c.oy=raw.t; c.clip=vis;
        wm_fill(&c,(wm_rect){0,0,raw.r-raw.l,raw.b-raw.t},w->slots[j].info.color);
        if(draw) draw(user,h,&w->slots[j].info,&c);
    }
    w->dirty=(wm_rect){0,0,0,0};w->announced=false;w->painting=false;
    return WM_OK;
}

#ifdef INH_LOCAL_ASSETS
wm_status wm_render(wm_state*w,wm_painter draw,void*user){return render_impl(w,draw,user,NULL);}
wm_status wm_render_with_background(wm_state*w,wm_painter draw,void*user,wm_background background){return render_impl(w,draw,user,background);}
#endif
