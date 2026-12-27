#include "user_msg.h"
#define N(a) (sizeof(a)/sizeof((a)[0]))
enum { F_SEND=1,F_NCCREATE,F_CREATE,F_DESTROY,F_NCDESTROY,F_ABORTNC,F_ABORTDESTROY,F_ABORTFINAL,F_CLOSEDESTROY,F_CLOSEFINAL };
static uint16_t rd16(const uint8_t *p){return (uint16_t)(p[0]|((uint16_t)p[1]<<8));}
static uint32_t rd32(const uint8_t *p){return rd16(p)|((uint32_t)rd16(p+2)<<16);}
static void wr16(uint8_t *p,uint16_t x){p[0]=(uint8_t)x;p[1]=(uint8_t)(x>>8);}
static void wr32(uint8_t *p,uint32_t x){wr16(p,(uint16_t)x);wr16(p+2,(uint16_t)(x>>16));}
static void zeros(void *buf,size_t n){uint8_t *p=buf;while(n--)*p++=0;}
static bool same(const char *a,const char *b){
    unsigned x,y;do{x=(uint8_t)*a++;y=(uint8_t)*b++;if(x>='a'&&x<='z')x-=32;if(y>='a'&&y<='z')y-=32;
        if(x!=y)return false;}while(x);return true;
}
static void cpstr(uint8_t *d,const char *s){do{*d++=(uint8_t)*s;}while(*s++);}
static w16_err strin(w16_vm *v,w16_far fp,char *s,unsigned cap){
    for(unsigned i=0;i<cap;++i){
        if(w16_off(fp)+i>65535u)return W16_E_BOUNDS;
        w16_err e=w16_mem_read(v,fp+i,s+i,1);if(e!=W16_OK)return e;if(!s[i])return W16_OK;
    }return W16_E_STRING;
}
static um_window *win(um_state *u,uint16_t h){
    if(h)for(unsigned i=0;i<UM_WINDOWS;++i)if(u->wins[i].hwnd==h)return &u->wins[i];
    return 0;
}
static void erase(um_state *u,unsigned i){
    for(unsigned j=i+1;j<u->count;++j)u->queue[j-1]=u->queue[j];
    --u->count;
}
static void release_window(um_state *u,um_window *w){
    uint16_t h=w->hwnd;if(!h)return;
    for(unsigned i=0;i<u->count;) {if(u->queue[i].hwnd==h)erase(u,i);else ++i;}
    if(w->dc){(void)ug_release_dc(u->ug,w->dc);u->surfaces.release(u->surfaces.ctx,h);}
    (void)ug_unbind_window(u->ug,h);(void)wm_destroy(u->ug->wm,w->native);
    *w=(um_window){0};
}
bool um_post(um_state *u,uint16_t h,uint16_t m,uint16_t wp,uint32_t lp){
    if(!u||!u->installed||(h&&!win(u,h))||h==0xffff)return false;
    if(m==UM_QUIT && !h){um_post_quit(u,wp);return true;}
    if(u->count==UM_QUEUE)return false;
    u->queue[u->count++]=(um_msg){h,m,wp,lp,u->ug->ticks,0,0};return true;
}
bool um_key(um_state *u,uint16_t h,bool down,uint16_t vk,uint32_t kd){
    return h && um_post(u,h,down?UM_KEYDOWN:UM_KEYUP,vk,kd);
}
void um_post_quit(um_state *u,uint16_t code){if(u&&u->installed){u->quit=true;u->quitcode=code;}}
bool um_invalidate(um_state *u,uint16_t h){
    um_window *w=u&&u->installed?win(u,h):0;
    if(!w||w->dying)return false;
    if(wm_invalidate(u->ug->wm,w->native,0)!=WM_OK)return false;
    w->dirty=true;return true;
}
static bool match(um_msg a,uint16_t h,uint16_t lo,uint16_t hi){
    return a.msg==UM_QUIT||((!h||a.hwnd==h)&&((!lo&&!hi)||(lo<=a.msg&&a.msg<=hi)));
}
/* GetKeyState-style queue state: track KEY* only when admitted messages
   are removed. A physical key-up already queued behind 'A' must not change
   how that earlier KEYDOWN is translated. Bits distinguish both sides. */
static void consume_key(um_state *u,const um_msg *m){
    if(m->msg!=UM_KEYDOWN&&m->msg!=UM_KEYUP)return;
    bool down=(m->msg==UM_KEYDOWN);unsigned bit=0;
    uint16_t vk=m->wp;unsigned scan=(m->lp>>16)&255u;bool ext=(m->lp&(1u<<24))!=0;
    switch(vk){
    case 0x10:bit=scan==0x36?2u:1u;break;
    case 0xa0:bit=1;break;case 0xa1:bit=2;break;
    case 0x11:bit=ext?8u:4u;break;
    case 0xa2:bit=4;break;case 0xa3:bit=8;break;
    case 0x12:bit=ext?32u:16u;break;
    case 0xa4:bit=16;break;case 0xa5:bit=32;break;
    case 0x14:
        if(down&&!u->caps_down && !(m->lp&(1u<<30)))u->caps_on=!u->caps_on;
        u->caps_down=down;return;
    default:return;
    }
    if(down)u->key_mods=(uint8_t)(u->key_mods|bit);
    else u->key_mods=(uint8_t)(u->key_mods&~bit);
}
static uint16_t us_ansi(um_state *u,uint16_t key){
    static const char digits[]=")!@#$%^&*(";
    struct punctuation {uint16_t vk;uint8_t plain,shifted;};
    static const struct punctuation marks[]={
        {0xba,59,58},{0xbb,61,43},{0xbc,44,60},{0xbd,45,95},{0xbe,46,62},{0xbf,47,63},
        {0xc0,96,126},{0xdb,91,123},{0xdc,92,124},{0xdd,93,125},{0xde,39,34}
    };
    bool shift=(u->key_mods&3u)!=0;
    if(u->key_mods&60u)return 0; /* Ctrl/Alt/system-key semantics not modeled */
    if(key>='A'&&key<='Z')return (shift!=u->caps_on)?key:(uint16_t)(key+32u);
    if(key>='0'&&key<='9')return shift?(uint8_t)digits[key-'0']:key;
    if(key==32||key==8||key==9||key==13)return key;
    for(unsigned i=0;i<N(marks);++i)if(marks[i].vk==key)return shift?marks[i].shifted:marks[i].plain;
    return 0;
}
static bool nextmsg(um_state *u,uint16_t h,uint16_t lo,uint16_t hi,bool remove,um_msg *r){
    for(unsigned i=0;i<u->count;++i)if(match(u->queue[i],h,lo,hi)){
        *r=u->queue[i];if(remove){consume_key(u,r);erase(u,i);}return true;}
    if(u->quit){*r=(um_msg){0,UM_QUIT,u->quitcode,0,u->ug->ticks,0,0};if(remove)u->quit=false;return true;}
    for(unsigned i=0;i<UM_WINDOWS;++i){um_window *w=&u->wins[i];wm_info info;
        if(!w->hwnd||!w->dirty||w->creating||w->dying||w->painting)continue;
        if(wm_query(u->ug->wm,w->native,&info)!=WM_OK||!(info.flags&WM_VISIBLE))continue;
        um_msg a={w->hwnd,UM_PAINT,0,0,u->ug->ticks,0,0};if(match(a,h,lo,hi)){*r=a;return true;}
    }return false;
}
static void packmsg(uint8_t *b,const um_msg *m){
    wr16(b,m->hwnd);wr16(b+2,m->msg);wr16(b+4,m->wp);wr32(b+6,m->lp);
    wr32(b+10,m->time);wr16(b+14,(uint16_t)m->x);wr16(b+16,(uint16_t)m->y);
}
static w16_err unpack(w16_vm *v,w16_far p,um_msg *m){
    uint8_t b[18];w16_err e=w16_mem_read(v,p,b,sizeof b);if(e!=W16_OK)return e;
    *m=(um_msg){rd16(b),rd16(b+2),rd16(b+4),rd32(b+6),rd32(b+10),(int16_t)rd16(b+14),(int16_t)rd16(b+16)};return W16_OK;
}
static bool proc_allowed(um_state *u,w16_far fp){
    if(w16_sel(fp)==u->gate_sel||w16_sel(fp)==APP_THUNK_SEL)return false;
    for(unsigned i=0;i<u->p->loaded.count;++i){
        ne_mapping *m=&u->p->maps[i];
        if(m->selector==w16_sel(fp)&&!(m->flags&NE_SEG_DATA))
            return w16_mem_check(&u->p->vm,fp,1,W16_SEG_EXEC)==W16_OK;
    }return false;
}
static w16_err registerclass(um_state *u,w16_far ptr,uint16_t ds,uint32_t *ret){
    uint8_t b[26];w16_vm *v=&u->p->vm;w16_err e=w16_mem_read(v,ptr,b,sizeof b);if(e!=W16_OK)return e;
    if((rd16(b)&~3u)||rd16(b+6)||rd16(b+8)||(rd16(b+10)&&rd16(b+10)!=u->p->instance)||
        rd16(b+12)||rd16(b+14)||rd16(b+16)||rd32(b+18))return W16_OK;
    if(!proc_allowed(u,rd32(b+2)))return W16_E_ACCESS;
    um_class c={0};e=strin(v,rd32(b+22),c.name,sizeof c.name);if(e!=W16_OK)return e;
    if(!c.name[0])return W16_OK;
    unsigned slot=UM_CLASSES;
    for(unsigned i=0;i<UM_CLASSES;++i){if(!u->classes[i].atom){if(slot==UM_CLASSES)slot=i;}
        else if(same(c.name,u->classes[i].name))return W16_OK;}
    if(slot==UM_CLASSES)return W16_OK;
    c.ds=ds;c.proc=rd32(b+2);c.atom=(uint16_t)(0xc000u+slot);
    u->classes[slot]=c;*ret=c.atom;return W16_OK;
}
static w16_err selectclass(um_state *u,w16_far name,unsigned *idx){
    *idx=UM_CLASSES;if(!w16_sel(name)){unsigned i=(unsigned)w16_off(name)-0xc000u;
        if(i<UM_CLASSES&&u->classes[i].atom)*idx=i;
        return W16_OK;}
    char s[UM_CLASS_LEN];w16_err e=strin(&u->p->vm,name,s,sizeof s);if(e!=W16_OK)return e;
    for(unsigned i=0;i<UM_CLASSES;++i)if(u->classes[i].atom&&same(s,u->classes[i].name)){*idx=i;break;}
    return W16_OK;
}
static bool room(um_state *u){return !u->pending.phase&&u->depth<UM_NEST;}
static void queuecall(um_state *u,unsigned phase,um_msg m){u->pending=(um_call){(uint8_t)phase,m};}
static w16_err createwindow(um_state *u,const w16_call *c,uint32_t *ret){
    const uint32_t *a=c->value;w16_vm *v=&u->p->vm;unsigned cls;
    w16_err e=selectclass(u,a[0],&cls);if(e!=W16_OK)return e;
    if(!room(u)||cls==UM_CLASSES||a[7]||a[8]||(a[9]&&a[9]!=u->p->instance)||(a[2]&~UINT32_C(0x90000000)))return W16_OK;
    int16_t x=(int16_t)a[3],y=(int16_t)a[4],cx=(int16_t)a[5],cy=(int16_t)a[6];
    if(cx<1||cy<1||x==INT16_MIN||y==INT16_MIN)return W16_OK;
    char title[UM_TITLE_LEN]={0};if(a[1]&&(e=strin(v,a[1],title,sizeof title))!=W16_OK)return e;
    if(a[10]&&(e=w16_mem_check(v,a[10],1,W16_SEG_READ))!=W16_OK)return e;
    unsigned slot=0;while(slot<UM_WINDOWS&&u->wins[slot].hwnd)++slot;if(slot==UM_WINDOWS)return W16_OK;
    wm_info info={WM_DESKTOP,{x,y,(int32_t)x+cx,(int32_t)y+cy},0xffffff,
        WM_FOCUSABLE|((a[2]&0x10000000u)?WM_VISIBLE:0),0};
    wm_handle native;if(wm_create(u->ug->wm,&info,&native)!=WM_OK)return W16_OK;
    uint16_t h=ug_bind_window(u->ug,native);if(!h){(void)wm_destroy(u->ug->wm,native);return W16_OK;}
    um_window *w=&u->wins[slot];*w=(um_window){.hwnd=h,.cls=(uint16_t)cls,.native=native,.width=cx,.height=cy,.creating=true};
    if(u->surfaces.lend){wm_surface sf;
        if(!u->surfaces.lend(u->surfaces.ctx,h,cx,cy,&sf)){release_window(u,w);return W16_OK;}
        w->dc=ug_bind_dc(u->ug,h,&sf);
        if(!w->dc){u->surfaces.release(u->surfaces.ctx,h);release_window(u,w);return W16_OK;}
    }
    uint8_t *b=u->scratch[u->depth];w16_far fp=w16_ptr(u->scratch_sel,(uint16_t)(u->depth*UM_CREATE_BYTES));
    wr32(b,a[10]);wr16(b+4,(uint16_t)a[9]);wr16(b+6,0);wr16(b+8,0);
    wr16(b+10,(uint16_t)cy);wr16(b+12,(uint16_t)cx);wr16(b+14,(uint16_t)y);wr16(b+16,(uint16_t)x);
    wr32(b+18,a[2]);wr32(b+22,fp+34u+UM_CLASS_LEN);wr32(b+26,fp+34);wr32(b+30,0);
    cpstr(b+34,u->classes[cls].name);cpstr(b+34+UM_CLASS_LEN,title);
    /* Delegate the title to the installed USER/GDI adapter, not a second title store. */
    w16_call sub={.module=u->user,.ordinal=37,.argc=2,.value={h,fp+34+UM_CLASS_LEN},.ds=c->ds};
    uint32_t ignored=0;e=u->title_proc(u->title_cookie,v,&sub,&ignored);
    if(e!=W16_OK){release_window(u,w);return e;}
    queuecall(u,F_NCCREATE,(um_msg){h,UM_NCCREATE,0,fp,0,0,0});*ret=h;return W16_OK;
}
static w16_err handle(void *cookie,w16_vm *v,const w16_call *c,uint32_t *r){
    um_state *u=cookie;const uint32_t *a=c->value;uint16_t hwnd=(uint16_t)a[0];um_window *w;um_msg m;w16_err e;
    if(!u||!u->installed||v!=&u->p->vm)return W16_E_ARGUMENT;
    *r=0;
    switch(c->ordinal){
    case 6:um_post_quit(u,(uint16_t)a[0]);return W16_OK;
    case 39:{ /* PAINTSTRUCT16: hdc,erase,rect,restore,incupdate,reserved[16] */
        w=win(u,hwnd);if(!w||!w->dc||w->painting)return W16_OK;
        uint8_t b[32]={0};wr16(b,w->dc);if(w->dirty){wr16(b+8,(uint16_t)w->width);wr16(b+10,(uint16_t)w->height);}
        e=w16_mem_write(v,a[1],b,sizeof b);if(e!=W16_OK)return e;
        w->painting=true;w->paintptr=a[1];w->dirty=false;*r=w->dc;return W16_OK;}
    case 40:{
        w=win(u,hwnd);if(!w||!w->painting)return W16_OK;
        uint8_t b[32];e=w16_mem_read(v,a[1],b,sizeof b);if(e!=W16_OK)return e;
        if(rd16(b)!=w->dc||a[1]!=w->paintptr)return W16_OK;
        w->painting=false;w->paintptr=0;*r=1;return W16_OK;}
    case 41:return createwindow(u,c,r);
    case 53:
        w=win(u,hwnd);if(!w||w->creating||w->dying||!room(u))return W16_OK;
        w->dying=true;queuecall(u,F_DESTROY,(um_msg){hwnd,UM_DESTROY,0,0,0,0,0});return W16_OK;
    case 57:return registerclass(u,a[0],c->ds,r);
    case 107: /* limited client-only DefWindowProc */
        w=win(u,hwnd);if(!w)return W16_OK;
        if(a[1]==UM_NCCREATE)*r=1;
        if(a[1]==UM_PAINT)w->dirty=false;
        if(a[1]==UM_CLOSE&&!w->creating&&!w->dying&&room(u)){
            w->dying=true;queuecall(u,F_CLOSEDESTROY,(um_msg){.hwnd=hwnd,.msg=UM_DESTROY});}
        return W16_OK;
    case 108: case 109:{
        bool get=c->ordinal==108;
        if((a[1]&&!win(u,(uint16_t)a[1]))||((a[2]||a[3])&&a[2]>a[3])||(!get && a[4]>1u)){
            *r=get?0xffffu:0;return W16_OK;}
        e=w16_mem_check(v,a[0],18,W16_SEG_WRITE);if(e!=W16_OK)return e;
        if(nextmsg(u,(uint16_t)a[1],(uint16_t)a[2],(uint16_t)a[3],get||a[4],&m)){
            uint8_t b[18];packmsg(b,&m);e=w16_mem_write(v,a[0],b,18);
            if(e!=W16_OK)return e;
            *r=(!get||m.msg!=UM_QUIT);
        }else if(get){u->waiting=true;u->waitptr=a[0];u->waithwnd=(uint16_t)a[1];
            u->waitlo=(uint16_t)a[2];u->waithi=(uint16_t)a[3];}
        return W16_OK;}
    case 110:*r=um_post(u,hwnd,(uint16_t)a[1],(uint16_t)a[2],a[3]);return W16_OK;
    case 111:
        w=win(u,hwnd);if(!w||!room(u))return W16_OK;
        queuecall(u,F_SEND,(um_msg){hwnd,(uint16_t)a[1],(uint16_t)a[2],a[3],u->ug->ticks,0,0});return W16_OK;
    case 113:{
        e=unpack(v,a[0],&m);if(e!=W16_OK)return e;
        if(m.msg!=UM_KEYDOWN||!win(u,m.hwnd))return W16_OK;
        uint16_t ch=us_ansi(u,m.wp);if(!ch)return W16_OK;
        *r=um_post(u,m.hwnd,UM_CHAR,ch,m.lp);return W16_OK;}
    case 114:e=unpack(v,a[0],&m);if(e!=W16_OK)return e;
        if(!m.hwnd||!win(u,m.hwnd)||!room(u))return W16_OK;
        queuecall(u,F_SEND,m);return W16_OK;
    case 125: /* whole client only, erase background unsupported */
        if(a[1]||a[2])return W16_OK;
        *r=um_invalidate(u,hwnd);return W16_OK;
    case 127:w=win(u,hwnd);if(w&&!a[1]){w->dirty=false;*r=1;}return W16_OK;
    default:return W16_E_UNSUPPORTED;
    }
}
#define W W16_ARG_WORD
#define D W16_ARG_DWORD
#define P W16_ARG_FAR
#define RW W16_RET_WORD
#define RD W16_RET_DWORD
static const struct {uint16_t ord;const char *name;w16_ret ret;unsigned n;w16_arg a[11];} api[]={
    {6,"PostQuitMessage",W16_RET_VOID,1,{W}},{39,"BeginPaint",RW,2,{W,P}},
    {40,"EndPaint",RW,2,{W,P}},{41,"CreateWindow",RW,11,{P,P,D,W,W,W,W,W,W,W,P}},
    {53,"DestroyWindow",RW,1,{W}},{57,"RegisterClass",RW,1,{P}},
    {107,"DefWindowProc",RD,4,{W,W,W,D}},{108,"GetMessage",RW,4,{P,W,W,W}},
    {109,"PeekMessage",RW,5,{P,W,W,W,W}},{110,"PostMessage",RW,4,{W,W,W,D}},
    {111,"SendMessage",RD,4,{W,W,W,D}},{113,"TranslateMessage",RW,1,{P}},
    {114,"DispatchMessage",RD,1,{P}},{125,"InvalidateRect",RW,3,{W,P,W}},
    {127,"ValidateRect",RW,2,{W,P}}
};
w16_err um_install(um_state *u,app_process *p,ug_state *ug,um_surfaces sf){
    if(!u||!p||!ug||p->state!=APP_LOADING||ug->vm!=&p->vm||!ug->user||
       !ug->wm||((sf.lend!=0)!=(sf.release!=0)))return W16_E_ARGUMENT;
    w16_vm *v=&p->vm;w16_hook save[2]={0};
    zeros(u,sizeof *u);u->p=p;u->ug=ug;u->user=ug->user;u->surfaces=sf;
    for(unsigned i=0;i<W16_MAX_HOOKS;++i){w16_hook *h=&v->hooks[i];
        if(h->module!=ug->user||h->cookie!=ug)continue;
        if(h->ordinal==37){u->title_proc=h->proc;u->title_cookie=h->cookie;}
        if(h->ordinal==6)save[0]=*h;
        if(h->ordinal==53)save[1]=*h;
    }
    if(!save[0].proc||!save[1].proc||!u->title_proc)return W16_E_NOT_FOUND;
    u->gatebyte=0xf4;u->gate_sel=w16_seg_bind(v,&u->gatebyte,1,W16_SEG_EXEC);
    if(!u->gate_sel)return w16_last_error(v);
    u->scratch_sel=w16_seg_bind(v,&u->scratch[0][0],sizeof u->scratch,W16_SEG_READ);
    if(!u->scratch_sel){w16_err e=w16_last_error(v);(void)w16_seg_unbind(v,u->gate_sel);return e;}
    w16_err e;unsigned removed=0,added=0;
    for(;removed<N(save);++removed)if((e=w16_hook_remove(v,ug->user,save[removed].ordinal))!=W16_OK)goto fail;
    for(;added<N(api);++added){
        e=w16_hook_add(v,ug->user,api[added].name,api[added].ord,api[added].ret,api[added].a,(uint8_t)api[added].n,handle,u);
        if(e!=W16_OK)goto fail;
    }
    u->installed=true;return W16_OK;
fail:
    while(added)(void)w16_hook_remove(v,ug->user,api[--added].ord);
    while(removed){w16_hook *h=&save[--removed];(void)w16_hook_add(v,ug->user,h->name,h->ordinal,h->ret,h->type,h->argc,h->proc,h->cookie);}
    (void)w16_seg_unbind(v,u->scratch_sel);(void)w16_seg_unbind(v,u->gate_sel);return e;
}
void um_cleanup(um_state *u){
    if(!u||!u->installed)return;
    for(unsigned i=0;i<UM_WINDOWS;++i)if(u->wins[i].hwnd)release_window(u,&u->wins[i]);
    zeros(u,sizeof *u);
}
static w16_err startcall(um_state *u){
    um_call c=u->pending;um_window *w=win(u,c.msg.hwnd);app_process *p=u->p;x86_cpu *x=&p->cpu;
    if(u->depth>=UM_NEST||!w)return W16_E_HANDLE;
    um_class *cls=&u->classes[w->cls];if(!proc_allowed(u,cls->proc))return W16_E_ACCESS;
    uint32_t sp=x->r[X86_SP]?x->r[X86_SP]:65536u;if(sp<14)return W16_E_FRAME;
    uint8_t b[14];wr16(b,0);wr16(b+2,u->gate_sel);wr32(b+4,c.msg.lp);
    wr16(b+8,c.msg.wp);wr16(b+10,c.msg.msg);wr16(b+12,w->hwnd);
    if(w16_mem_write(&p->vm,w16_ptr(x->s[X86_SS],(uint16_t)(sp-14)),b,sizeof b)!=W16_OK)return W16_E_FRAME;
    u->frames[u->depth++]=(um_frame){*x,c};
    x->r[X86_SP]=(uint16_t)(sp-14);x->s[X86_DS]=cls->ds;
    x->s[X86_CS]=w16_sel(cls->proc);x->ip=w16_off(cls->proc);
    u->pending=(um_call){0};
    if(u->callbacks!=UINT32_MAX)++u->callbacks;
    return W16_OK;
}
static w16_err finishcall(um_state *u){
    app_process *p=u->p;x86_cpu *x=&p->cpu;
    if(!u->depth||x->ip!=0)return W16_E_RETURN;
    um_frame *f=&u->frames[u->depth-1];
    if(x->s[X86_SS]!=f->resume.s[X86_SS]||x->r[X86_SP]!=f->resume.r[X86_SP]||
       (p->diag.fault.opcode!=0xca && p->diag.fault.opcode!=0xcb))return W16_E_RETURN;
    uint32_t val=x->r[X86_AX]|((uint32_t)x->r[X86_DX]<<16);um_call c=f->call;
    *x=f->resume;--u->depth;um_window *w=win(u,c.msg.hwnd);
    if(c.phase!=F_SEND&&!w)return W16_E_HANDLE;
    switch(c.phase){
    case F_SEND:x->r[X86_AX]=(uint16_t)val;x->r[X86_DX]=(uint16_t)(val>>16);break;
    case F_NCCREATE:
        if(!val){w->dying=true;queuecall(u,F_ABORTNC,(um_msg){.hwnd=w->hwnd,.msg=UM_NCDESTROY});}
        else {c.msg.msg=UM_CREATE;queuecall(u,F_CREATE,c.msg);}break;
    case F_CREATE:
        if(val==UINT32_MAX){w->dying=true;queuecall(u,F_ABORTDESTROY,(um_msg){.hwnd=w->hwnd,.msg=UM_DESTROY});}
        else {w->creating=false;w->dirty=true;x->r[X86_AX]=w->hwnd;}break;
    case F_DESTROY:case F_ABORTDESTROY:case F_CLOSEDESTROY:
        queuecall(u,c.phase==F_CLOSEDESTROY?F_CLOSEFINAL:c.phase==F_DESTROY?F_NCDESTROY:F_ABORTFINAL,
        (um_msg){.hwnd=w->hwnd,.msg=UM_NCDESTROY});break;
    case F_ABORTNC:case F_ABORTFINAL:case F_NCDESTROY:case F_CLOSEFINAL:
        if(c.phase==F_CLOSEFINAL)x->r[X86_DX]=0;
        release_window(u,w);x->r[X86_AX]=(uint16_t)(c.phase==F_NCDESTROY);break;
    default:return W16_E_ARGUMENT;
    }
    return W16_OK;
}
static um_result bad(um_state *u,w16_err e){
    u->fault=e;u->p->diag.abi=e;u->p->diag.status=APP_FAULT;u->p->diag.phase=APP_PHASE_RUN;
    u->p->state=APP_FAILED;return UM_FAULT;
}
um_result um_run(um_state *u,uint32_t budget,uint32_t *used){
    if(used)*used=0;
    if(!u||!u->installed||!u->p||u->p->state!=APP_RUNNABLE)return UM_FAULT;
    uint32_t n=0;app_process *p=u->p;
    for(;;){
        w16_err e;
        if(p->cpu.s[X86_CS]==u->gate_sel && (e=finishcall(u))!=W16_OK)return bad(u,e);
        if(u->pending.phase && (e=startcall(u))!=W16_OK)return bad(u,e);
        if(u->waiting){
            um_msg m;if(!nextmsg(u,u->waithwnd,u->waitlo,u->waithi,false,&m))return UM_WAIT;
            uint8_t b[18];packmsg(b,&m);
            if((e=w16_mem_write(&p->vm,u->waitptr,b,18))!=W16_OK)return bad(u,e);
            (void)nextmsg(u,u->waithwnd,u->waitlo,u->waithi,true,&m);
            p->cpu.r[X86_AX]=(uint16_t)(m.msg!=UM_QUIT);u->waiting=false;
        }
        if(n==budget)return UM_SLICE;
        uint32_t step=0;app_status s=app_run(p,1,&step);n+=step;if(used)*used=n;
        if(s==APP_STOP)return UM_EXIT;
        if(s!=APP_BUDGET){u->fault=p->diag.abi;return UM_FAULT;}
    }
}
