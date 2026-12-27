#include "win16_internal.h"

typedef struct {uint16_t ord;const char *name;w16_ret ret;uint8_t argc;w16_arg a[W16_MAX_ARGS];} contract;
#define W W16_ARG_WORD
#define D W16_ARG_DWORD
#define P W16_ARG_FAR
#define RW W16_RET_WORD
#define RD W16_RET_DWORD
#define RP W16_RET_FAR
/* ABI identities, not native implementation pointers. Declarations are in Pascal source order. */
static const contract kernel[]={
 {3,"GetVersion",RD,0,{0}}, {5,"LocalAlloc",RW,2,{W,W}}, {7,"LocalFree",RW,1,{W}},
 {8,"LocalLock",RW,1,{W}}, {9,"LocalUnlock",RW,1,{W}}, {10,"LocalSize",RW,1,{W}},
 {11,"LocalHandle",RW,1,{W}}, {15,"GlobalAlloc",RW,2,{W,D}}, {16,"GlobalReAlloc",RW,3,{W,D,W}},
 {17,"GlobalFree",RW,1,{W}}, {18,"GlobalLock",RP,1,{W}}, {19,"GlobalUnlock",RW,1,{W}},
 {20,"GlobalSize",RD,1,{W}}, {21,"GlobalHandle",RD,1,{W}}, {22,"GlobalFlags",RW,1,{W}},
 {36,"GetCurrentTask",RW,0,{0}}, {47,"GetModuleHandle",RW,1,{P}},
 {88,"lstrcpy",RP,2,{P,P}}, {90,"lstrlen",RW,1,{P}}, {107,"SetErrorMode",RW,1,{W}},
 {152,"GetNumTasks",RW,0,{0}}
};
static const contract file_abi[]={
 {81,"_lclose",RW,1,{W}}, {82,"_lread",RW,3,{W,P,W}}, {83,"_lcreat",RW,2,{P,W}},
 {84,"_llseek",RD,3,{W,D,W}}, {85,"_lopen",RW,2,{P,W}}, {86,"_lwrite",RW,3,{W,P,W}}
};
static const contract user_abi[]={
 {1,"MessageBox",RW,4,{W,P,P,W}}, {6,"PostQuitMessage",W16_RET_VOID,1,{W}},
 {13,"GetTickCount",RD,0,{0}}, {33,"GetClientRect",W16_RET_VOID,2,{W,P}},
 {37,"SetWindowText",W16_RET_VOID,2,{W,P}}, {42,"ShowWindow",RW,2,{W,W}},
 {47,"IsWindow",RW,1,{W}}, {53,"DestroyWindow",RW,1,{W}}
};
static const contract gdi_abi[]={
 {19,"LineTo",RW,3,{W,W,W}}, {20,"MoveTo",RD,3,{W,W,W}},
 {27,"Rectangle",RW,5,{W,W,W,W,W}}, {31,"SetPixel",RD,4,{W,W,W,D}},
 {33,"TextOut",RW,5,{W,W,W,P,W}}
};
#define NUM(a) (sizeof(a)/sizeof((a)[0]))
static const contract *find(const contract *a,size_t n,const char *name,uint16_t ord) {
    for(size_t i=0;i<n;++i)if((name&&w16i_eq(a[i].name,name))||(ord&&a[i].ord==ord))return &a[i];
    return 0;
}
static w16_hook *gethook(w16_vm *v,uint16_t m,const char *name,uint16_t ord){
    for(unsigned i=0;i<W16_MAX_HOOKS;++i){w16_hook *h=&v->hooks[i];
        if(h->module==m && ((name&&w16i_eq(name,h->name))||(ord&&ord==h->ordinal)))return h;
    }return 0;
}
w16_err w16_export_resolve(w16_vm *v,w16_handle m,const char *name,uint16_t ord,uint16_t *out){
    if(!out || ((name!=0)==(ord!=0)) || (name&&!w16i_nameok(name)))return w16i_set(v,W16_E_ARGUMENT);
    if(!w16i_mod(v,m))return w16i_set(v,W16_E_HANDLE);
    const contract *s=(m==v->kernel)?find(kernel,NUM(kernel),name,ord):0;
    w16_hook *h=s?0:gethook(v,m,name,ord);
    if(!s&&!h)return w16i_set(v,W16_E_UNSUPPORTED);
    *out=s?s->ord:h->ordinal;return w16i_set(v,W16_OK);
}
static const contract *known(w16_vm *v,w16_module *m,const char *name,uint16_t ord) {
    if(m->id==v->kernel)return find(file_abi,NUM(file_abi),name,ord);
    if(w16i_eq(m->name,"USER"))return find(user_abi,NUM(user_abi),name,ord);
    if(w16i_eq(m->name,"GDI"))return find(gdi_abi,NUM(gdi_abi),name,ord);
    return 0;
}
w16_err w16_hook_add(w16_vm *v,w16_handle m,const char *name,uint16_t ord,w16_ret ret,
                     const w16_arg *args,uint8_t argc,w16_proc proc,void *cookie) {
    w16_module *mod=w16i_mod(v,m);if(!mod)return w16i_set(v,W16_E_HANDLE);
    if(v->busy)return w16i_set(v,W16_E_BUSY);
    if(!proc||!ord||!w16i_nameok(name)||argc>W16_MAX_ARGS||(argc&&!args)||(unsigned)ret>W16_RET_FAR)
        return w16i_set(v,W16_E_ARGUMENT);
    for(unsigned j=0;j<argc;++j)if(args[j]!=W&&args[j]!=D&&args[j]!=P)return w16i_set(v,W16_E_ARGUMENT);
    if((m==v->kernel && find(kernel,NUM(kernel),name,ord)) || gethook(v,m,name,ord))return w16i_set(v,W16_E_DUPLICATE);
    const contract *k=known(v,mod,name,ord);
    if(k){
        if(!w16i_eq(k->name,name)||k->ord!=ord||k->ret!=ret||k->argc!=argc)return w16i_set(v,W16_E_ARGUMENT);
        for(unsigned j=0;j<argc;++j)if(k->a[j]!=args[j])return w16i_set(v,W16_E_ARGUMENT);
    }
    for(unsigned i=0;i<W16_MAX_HOOKS;++i)if(!v->hooks[i].module){
        w16_hook *h=&v->hooks[i];h->module=m;h->ordinal=ord;w16i_namecpy(h->name,name);
        h->ret=ret;h->argc=argc;for(unsigned j=0;j<argc;++j)h->type[j]=args[j];
        h->proc=proc;h->cookie=cookie;return w16i_set(v,W16_OK);
    }
    return w16i_set(v,W16_E_TABLE);
}
w16_err w16_hook_known(w16_vm *v,w16_handle m,uint16_t ord,w16_proc p,void *cookie){
    w16_module *mod=w16i_mod(v,m);if(!mod)return w16i_set(v,W16_E_HANDLE);
    const contract *k=known(v,mod,0,ord);if(!k)return w16i_set(v,W16_E_UNSUPPORTED);
    return w16_hook_add(v,m,k->name,k->ord,k->ret,k->a,k->argc,p,cookie);
}
w16_err w16_hook_remove(w16_vm *v,w16_handle m,uint16_t o){
    if(!w16i_mod(v,m))return w16i_set(v,W16_E_HANDLE);
    if(v->busy)return w16i_set(v,W16_E_BUSY);
    w16_hook *h=gethook(v,m,0,o);if(!h)return w16i_set(v,W16_E_NOT_FOUND);
    w16i_zero(h,sizeof *h);return w16i_set(v,W16_OK);
}
static uint32_t guest_mod(w16_vm *v,w16_far p) {
    if(!p)return w16_current_module(v);
    if(!w16_sel(p)){
        w16_module *m=w16i_mod(v,w16_off(p));w16_instance *i=w16i_ins(v,w16_off(p));
        if(m||i){w16i_set(v,W16_OK);return m?m->id:i->module;}
        w16i_set(v,W16_E_HANDLE);return 0;
    }
    char n[W16_NAME_MAX+1];uint16_t len=w16_lstrlen(v,p);
    if(w16_last_error(v)!=W16_OK)return 0;
    if(len>W16_NAME_MAX){w16i_set(v,W16_E_ARGUMENT);return 0;}
    if(w16_mem_read(v,p,n,(uint32_t)len+1)!=W16_OK)return 0;
    return w16_module_find(v,n);
}
static uint32_t native_kernel(w16_vm *v,const w16_call *c){
    const uint32_t *a=c->value;uint16_t x=(uint16_t)a[0];
    switch(c->ordinal){
    case 3:return w16_version(v); case 5:return w16_local_alloc(v,c->ds,x,(uint16_t)a[1]);
    case 7:return w16_local_free(v,c->ds,x);case 8:return w16_local_lock(v,c->ds,x);
    case 9:return w16_local_unlock(v,c->ds,x);case 10:return w16_local_size(v,c->ds,x);
    case 11:return w16_local_handle(v,c->ds,x);case 15:return w16_global_alloc(v,x,a[1]);
    case 16:return w16_global_realloc(v,x,a[1],(uint16_t)a[2]);case 17:return w16_global_free(v,x);
    case 18:return w16_global_lock(v,x);case 19:return w16_global_unlock(v,x);
    case 20:return w16_global_size(v,x);case 21:return w16_global_handle(v,x);case 22:return w16_global_flags(v,x);
    case 36:return w16_current_task(v);case 47:return guest_mod(v,a[0]);case 88:return w16_lstrcpy(v,a[0],a[1]);
    case 90:return w16_lstrlen(v,a[0]);case 107:return w16_set_error_mode(v,x);
    case 152:{uint16_t n=0;for(unsigned i=0;i<W16_MAX_TASKS;++i)if(v->tasks[i].id)++n;w16i_set(v,W16_OK);return n;}
    default:w16i_set(v,W16_E_UNSUPPORTED);return 0;
    }
}
static uint16_t le16(const uint8_t *p){return (uint16_t)(p[0]|((uint16_t)p[1]<<8));}
static w16_err dispatch(w16_vm *v,w16_regs *r,uint16_t m,const char *name,uint16_t ord){
    if(!v||!r)return w16i_set(v,W16_E_ARGUMENT);
    if(v->busy)return w16i_set(v,W16_E_BUSY);
    uint16_t found=0;w16_err e=w16_export_resolve(v,m,name,ord,&found);if(e!=W16_OK)return e;
    const contract *s=(m==v->kernel)?find(kernel,NUM(kernel),0,found):0;
    w16_hook *h=s?0:gethook(v,m,0,found);
    if(!s&&!h)return w16i_set(v,W16_E_UNSUPPORTED);
    w16_call c;w16i_zero(&c,sizeof c);c.module=m;c.ordinal=found;c.ds=r->ds;
    c.name=s?s->name:h->name;c.argc=s?s->argc:h->argc;
    w16_ret ret=s?s->ret:h->ret;uint32_t len=4,pos=4,value=0;
    for(unsigned i=0;i<c.argc;++i){c.type[i]=s?s->a[i]:h->type[i];len+=(c.type[i]==W?2u:4u);}
    uint8_t *frame=0;
    if(w16i_span(v,w16_ptr(r->ss,r->sp),len,W16_SEG_READ,&frame)!=W16_OK)return w16i_set(v,W16_E_FRAME);
    uint16_t ip=le16(frame),cs=le16(frame+2);
    if(w16i_span(v,w16_ptr(cs,ip),1,W16_SEG_EXEC,0)!=W16_OK)return w16i_set(v,W16_E_RETURN);
    for(unsigned i=c.argc;i>0;){--i;c.value[i]=le16(frame+pos);pos+=2;
        if(c.type[i]!=W){c.value[i]|=(uint32_t)le16(frame+pos)<<16;pos+=2;}
    }
    v->busy=1;v->busy_ss=r->ss;v->busy_cs=cs;v->busy_ds=r->ds;
    if(s){value=native_kernel(v,&c);e=W16_OK;}
    else{w16i_set(v,W16_OK);e=h->proc(h->cookie,v,&c,&value);}
    v->busy=0;v->busy_ss=0;v->busy_cs=0;v->busy_ds=0;
    if(e!=W16_OK)return w16i_set(v,e);
    if(ret!=W16_RET_VOID)r->ax=(uint16_t)value;
    if(ret==RD||ret==RP)r->dx=(uint16_t)(value>>16);
    r->sp=(uint16_t)((uint32_t)r->sp+len);r->ip=ip;r->cs=cs;
    return W16_OK; /* a guest-visible API failure still returned normally */
}
w16_err w16_dispatch_name(w16_vm *v,w16_regs *r,w16_handle m,const char *n){return dispatch(v,r,m,n,0);}
w16_err w16_dispatch_ord(w16_vm *v,w16_regs *r,w16_handle m,uint16_t o){return dispatch(v,r,m,0,o);}
