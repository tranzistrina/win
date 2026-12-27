#include "resapi.h"

static void clear(void *p,size_t n){uint8_t *d=p;while(n--)*d++=0;}
static w16_err set(resapi *s,w16_err e){if(s)s->error=e;return e;}
w16_err res_error(const resapi *s){return s?s->error:W16_E_ARGUMENT;}
static int overlap(const void *p,size_t n,const void *q,size_t m){
    if(!n||!m)return 0;
    uintptr_t a=(uintptr_t)p,b=(uintptr_t)q,top=(uintptr_t)-1;
    if(n-1>top-a||m-1>top-b)return 1;
    return a<=b?b-a<n:a-b<m;
}
static int live_module(const resapi *s,uint16_t h){
    if(h)for(unsigned i=0;i<W16_MAX_MODULES;++i)if(s->vm->modules[i].id==h)return 1;
    return 0;
}
static res_module *registered(resapi *s,uint16_t h){
    if(s&&h)for(unsigned i=0;i<RES_MAX_MODULES;++i)if(s->module[i].module==h)return &s->module[i];
    return 0;
}
static uint16_t resolve(resapi *s,uint16_t h){
    if(!s||!s->vm)return 0;
    if(!h)h=w16_current_module(s->vm);
    if(live_module(s,h))return h;
    if(h)for(unsigned i=0;i<W16_MAX_INSTANCES;++i)if(s->vm->instances[i].id==h){
        uint16_t m=s->vm->instances[i].module;return live_module(s,m)?m:0;
    }
    return 0;
}
w16_err res_init(resapi *s,w16_vm *v,uint8_t *pool,uint32_t n){
    if(!s||!v||!v->kernel||(n&&!pool))return W16_E_ARGUMENT;
    if(overlap(s,sizeof *s,v,sizeof *v)||overlap(s,sizeof *s,pool,n)||
       overlap(pool,n,v,sizeof *v)||overlap(pool,n,v->arena,v->arena_size)||
       overlap(s,sizeof *s,v->arena,v->arena_size))return W16_E_ACCESS;
    for(unsigned i=0;i<W16_MAX_REGIONS;++i)if(v->seg[i].sel&&
        (overlap(pool,n,v->seg[i].base,v->seg[i].size)||overlap(s,sizeof *s,v->seg[i].base,v->seg[i].size)))
        return W16_E_ACCESS;
    clear(s,sizeof *s);s->vm=v;s->pool=pool;s->capacity=n;s->next_token=32;return W16_OK;
}
w16_err res_register(resapi *s,w16_handle m,const ne_image *im){
    if(!s||!s->vm||!im||!im->valid||!im->file.p||!im->file.n)return set(s,W16_E_ARGUMENT);
    if(s->vm->busy)return set(s,W16_E_BUSY);
    if(!live_module(s,m))return set(s,W16_E_HANDLE);
    if(registered(s,m))return set(s,W16_E_DUPLICATE);
    if(overlap(s,sizeof *s,im,sizeof *im)||overlap(s,sizeof *s,im->file.p,im->file.n)||
       overlap(s->pool,s->capacity,im,sizeof *im)||overlap(s->pool,s->capacity,im->file.p,im->file.n))
       return set(s,W16_E_ACCESS);
    w16_vm *v=s->vm;
    if(overlap(v,sizeof *v,im,sizeof *im)||overlap(v,sizeof *v,im->file.p,im->file.n)||
       overlap(v->arena,v->arena_size,im,sizeof *im)||overlap(v->arena,v->arena_size,im->file.p,im->file.n))
       return set(s,W16_E_ACCESS);
    for(unsigned i=0;i<W16_MAX_REGIONS;++i)if(v->seg[i].sel&&(v->seg[i].perm&W16_SEG_WRITE)&&
        (overlap(v->seg[i].base,v->seg[i].size,im,sizeof *im)||overlap(v->seg[i].base,v->seg[i].size,im->file.p,im->file.n)))
        return set(s,W16_E_ACCESS);
    for(unsigned i=0;i<RES_MAX_MODULES;++i)if(!s->module[i].module){
        s->module[i].module=m;s->module[i].image=im;return set(s,W16_OK);
    }
    return set(s,W16_E_TABLE);
}
w16_err res_unregister(resapi *s,w16_handle m){
    if(!s||!s->vm)return set(s,W16_E_ARGUMENT);
    if(s->vm->busy)return set(s,W16_E_BUSY);
    res_module *mod=registered(s,m);if(!mod)return set(s,W16_E_HANDLE);
    for(unsigned i=0;i<RES_MAX_RECORDS;++i)if(s->record[i].module==m&&s->record[i].refs)return set(s,W16_E_BUSY);
    for(unsigned i=0;i<RES_MAX_RECORDS;++i)if(s->record[i].module==m)clear(&s->record[i],sizeof s->record[i]);
    clear(mod,sizeof *mod);return set(s,W16_OK);
}
static uint16_t new_id(resapi *s,unsigned tag){
    if(s->next_token>=8191u){set(s,W16_E_IDS);return 0;}
    return (uint16_t)((s->next_token++<<3)|tag);
}
static w16_err guest_id(resapi *s,w16_far p,ne_id *out,uint8_t name[RES_NAME_MAX+1]){
    out->name=(ne_view){0,0};out->number=0;
    if(!w16_sel(p)){
        if(w16_off(p)>0x7fffu)return W16_E_ARGUMENT;
        out->number=w16_off(p);return W16_OK;
    }
    uint32_t base=w16_off(p),len=0;
    for(;len<=RES_NAME_MAX;++len){
        if(base+len>=65536u)return W16_E_STRING;
        w16_err e=w16_mem_read(s->vm,w16_ptr(w16_sel(p),(uint16_t)(base+len)),name+len,1);
        if(e!=W16_OK)return e;
        if(!name[len])break;
    }
    if(!len||len>RES_NAME_MAX)return W16_E_STRING;
    /* Historical textual #N identifiers designate numeric resources. */
    if(name[0]=='#'){
        if(len==1)return W16_E_ARGUMENT;
        uint32_t n=0;
        for(uint32_t i=1;i<len;++i){
            if(name[i]<'0'||name[i]>'9')return W16_E_ARGUMENT;
            uint32_t d=name[i]-'0';if(n>(0x7fffu-d)/10u)return W16_E_ARGUMENT;
            n=n*10u+d;
        }
        out->number=(uint16_t)n;
    }else out->name=(ne_view){name,len};
    return W16_OK;
}
static unsigned upper(unsigned c){return c>='a'&&c<='z'?c-32:c;}
static int id_eq(ne_id a,ne_id b){
    if(!a.name.p||!b.name.p)return !a.name.p&&!b.name.p&&a.number==b.number;
    if(a.name.n!=b.name.n)return 0;
    for(size_t i=0;i<a.name.n;++i)if(upper(a.name.p[i])!=upper(b.name.p[i]))return 0;
    return 1;
}
static void resource_copy(ne_resource *d,const ne_resource *a){
    d->type.number=a->type.number;d->type.name.p=a->type.name.p;d->type.name.n=a->type.name.n;
    d->id.number=a->id.number;d->id.name.p=a->id.name.p;d->id.name.n=a->id.name.n;
    d->flags=a->flags;d->bytes.p=a->bytes.p;d->bytes.n=a->bytes.n;
}
static int same_resource(ne_resource *a,ne_resource *b){
    return a->bytes.p==b->bytes.p&&a->bytes.n==b->bytes.n&&id_eq(a->id,b->id)&&id_eq(a->type,b->type);
}
static ne_status find_resource(const ne_image *im,ne_id type,ne_id name,ne_resource *out){
    ne_status n=ne_find_resource(im,type,name,out);
    if(n!=NE_E_NOT_FOUND||(!type.name.p&&!name.name.p))return n;
    /* NE parser's lookup is exact. ASCII case-folding is the explicit
       compatibility policy for names not resolved by the exact lookup. */
    for(unsigned i=0;i<im->resource_count;++i){
        ne_resource r;n=ne_resource_at(im,(uint16_t)i,&r);if(n!=NE_OK)return n;
        if(id_eq(type,r.type)&&id_eq(name,r.id)){resource_copy(out,&r);return NE_OK;}
    }
    return NE_E_NOT_FOUND;
}
static w16_err ne_err(ne_status e){
    switch(e){case NE_OK:return W16_OK;case NE_E_NOT_FOUND:return W16_E_NOT_FOUND;
        case NE_E_UNSUPPORTED:return W16_E_UNSUPPORTED;case NE_E_RANGE:return W16_E_BOUNDS;
        default:return W16_E_ARGUMENT;}
}
w16_handle res_find(resapi *s,w16_handle module,w16_far name,w16_far type){
    if(!s||!s->vm)return 0;
    uint16_t m=resolve(s,module);res_module *mod=registered(s,m);
    if(!mod){set(s,W16_E_HANDLE);return 0;}
    ne_id t,n;uint8_t nb[RES_NAME_MAX+1],tb[RES_NAME_MAX+1];w16_err e=guest_id(s,name,&n,nb);
    if(e==W16_OK)e=guest_id(s,type,&t,tb);
    if(e!=W16_OK){set(s,e);return 0;}
    ne_resource r;ne_status ns=find_resource(mod->image,t,n,&r);
    if(ns!=NE_OK){set(s,ne_err(ns));return 0;}
    unsigned empty=RES_MAX_RECORDS;
    for(unsigned i=0;i<RES_MAX_RECORDS;++i){
        res_record *a=&s->record[i];
        if(a->module==m && same_resource(&a->resource,&r)){set(s,W16_OK);return a->info;}
        if(!a->module && empty==RES_MAX_RECORDS)empty=i;
    }
    if(empty==RES_MAX_RECORDS){set(s,W16_E_TABLE);return 0;}
    uint16_t h=new_id(s,4);if(!h)return 0;
    res_record *a=&s->record[empty];a->module=m;a->info=h;resource_copy(&a->resource,&r);set(s,W16_OK);return h;
}
static res_record *info(resapi *s,uint16_t m,uint16_t h){
    if(!m||!h||!registered(s,m))return 0;
    for(unsigned i=0;i<RES_MAX_RECORDS;++i)if(s->record[i].module==m&&s->record[i].info==h)return &s->record[i];
    return 0;
}
static res_record *loaded(resapi *s,uint16_t h){
    if(!s||!h)return 0;
    for(unsigned i=0;i<RES_MAX_RECORDS;++i)if(s->record[i].refs&&s->record[i].data==h)return &s->record[i];
    return 0;
}
static int available(resapi *s,uint32_t n,uint32_t *pout){
    uint32_t p=0;
    for(;;){
        if(p>s->capacity||n>s->capacity-p)return 0;
        unsigned i;
        for(i=0;i<RES_MAX_RECORDS;++i){
            res_record *r=&s->record[i];if(!r->refs)continue;
            uint32_t end=r->offset+(uint32_t)r->resource.bytes.n;
            if(p<end&&r->offset<p+n){p=end;break;}
        }
        if(i==RES_MAX_RECORDS){*pout=p;return 1;}
    }
}
static int mapping_live(resapi *s,res_record *r){
    return r->selector&&w16_mem_map(s->vm,w16_ptr(r->selector,0),(uint32_t)r->resource.bytes.n,W16_SEG_READ)==s->pool+r->offset;
}
w16_handle res_load(resapi *s,w16_handle module,w16_handle h){
    if(!s||!s->vm)return 0;
    uint16_t m=resolve(s,module);res_record *r=info(s,m,h);
    if(!r){set(s,W16_E_HANDLE);return 0;}
    if(r->refs){
        if(!mapping_live(s,r)){set(s,W16_E_SELECTOR);return 0;}
        if(r->refs==65535u){set(s,W16_E_LOCK_LIMIT);return 0;}
        ++r->refs;set(s,W16_OK);return r->data;
    }
    size_t sz=r->resource.bytes.n;uint32_t p=0;
    if(!sz||sz>W16_SEG_BYTES){set(s,W16_E_UNSUPPORTED);return 0;}
    if(!available(s,(uint32_t)sz,&p)){set(s,W16_E_NOMEM);return 0;}
    if(s->next_token>=8191u){set(s,W16_E_IDS);return 0;}
    uint16_t sel=w16_seg_bind(s->vm,s->pool+p,(uint32_t)sz,W16_SEG_READ);
    if(!sel){set(s,w16_last_error(s->vm));return 0;}
    for(size_t i=0;i<sz;++i)s->pool[p+i]=r->resource.bytes.p[i];
    r->offset=p;r->selector=sel;r->data=new_id(s,5);r->refs=1;set(s,W16_OK);return r->data;
}
w16_far res_lock(resapi *s,w16_handle h){
    res_record *r=loaded(s,h);
    if(!r||!live_module(s,r->module)){set(s,W16_E_HANDLE);return 0;}
    if(!mapping_live(s,r)){set(s,W16_E_SELECTOR);return 0;}
    set(s,W16_OK);return w16_ptr(r->selector,0);
}
uint16_t res_free(resapi *s,w16_handle h){
    res_record *r=loaded(s,h);if(!r){set(s,W16_E_HANDLE);return 1;}
    if(r->refs>1){--r->refs;set(s,W16_OK);return 0;}
    /* The trusted host may already have unmapped the selector. Never unmap an
       unrelated region or reuse a guest selector; retire this record normally. */
    if(mapping_live(s,r)){
        w16_err e=w16_seg_unbind(s->vm,r->selector);if(e!=W16_OK){set(s,e);return 1;}
    }else{ /* stale mapping is an explicit failure, not a claimed successful free */
        r->refs=0;r->data=0;r->selector=0;r->offset=0;
        set(s,W16_E_SELECTOR);return 1;
    }
    r->refs=0;r->data=0;r->selector=0;r->offset=0;set(s,W16_OK);return 0;
}
uint32_t res_size(resapi *s,w16_handle module,w16_handle h){
    if(!s||!s->vm)return 0;
    res_record *r=info(s,resolve(s,module),h);
    if(!r){set(s,W16_E_HANDLE);return 0;}
    set(s,W16_OK);return (uint32_t)r->resource.bytes.n;
}

/* Hook failure due to malformed native adapter input traps; guest API failures
 * instead return the documented sentinel normally. Adapter detail is res_error. */
static w16_err proc(void *cookie,w16_vm *v,const w16_call *c,uint32_t *value){
    resapi *s=cookie;if(!s||s->vm!=v||!value||!c)return W16_E_ARGUMENT;
    uint16_t h=(uint16_t)c->value[0];
    switch(c->ordinal){
    case 60:*value=res_find(s,h,c->value[1],c->value[2]);break;
    case 61:*value=res_load(s,h,(uint16_t)c->value[1]);break;
    case 62:*value=res_lock(s,h);break;
    case 63:*value=res_free(s,h);break;
    case 65:*value=res_size(s,h,(uint16_t)c->value[1]);break;
    default:return W16_E_UNSUPPORTED;
    }
    return W16_OK;
}
typedef struct {uint16_t ord;const char *name;w16_ret ret;uint8_t n;w16_arg a[3];} sig;
#define W W16_ARG_WORD
#define P W16_ARG_FAR
#define RW W16_RET_WORD
static const sig api[]={
 {60,"FindResource",RW,3,{W,P,P}},{61,"LoadResource",RW,2,{W,W}},
 {62,"LockResource",W16_RET_FAR,1,{W}},{63,"FreeResource",RW,1,{W}},
 {65,"SizeofResource",W16_RET_DWORD,2,{W,W}}
};
#define APIS (sizeof api/sizeof api[0])
w16_err res_install(resapi *s){
    if(!s||!s->vm)return set(s,W16_E_ARGUMENT);
    if(s->vm->busy)return set(s,W16_E_BUSY);
    if(s->installed)return set(s,W16_E_DUPLICATE);
    w16_vm *v=s->vm;unsigned i;
    for(i=0;i<APIS;++i){
        w16_err e=w16_hook_add(v,v->kernel,api[i].name,api[i].ord,api[i].ret,api[i].a,api[i].n,proc,s);
        if(e!=W16_OK){while(i){--i;(void)w16_hook_remove(v,v->kernel,api[i].ord);}return set(s,e);}
    }
    s->installed=1;return set(s,W16_OK);
}
w16_err res_uninstall(resapi *s){
    if(!s||!s->vm||!s->installed)return set(s,W16_E_ARGUMENT);
    if(s->vm->busy)return set(s,W16_E_BUSY);
    for(unsigned i=0;i<RES_MAX_MODULES;++i)if(s->module[i].module)return set(s,W16_E_BUSY);
    /* Confirm ownership of every entry before removing any. */
    w16_vm *v=s->vm;
    for(unsigned n=0;n<APIS;++n){
        unsigned i;
        for(i=0;i<W16_MAX_HOOKS;++i){w16_hook *h=&v->hooks[i];
            if(h->module==v->kernel&&h->ordinal==api[n].ord&&h->cookie==s&&h->proc==proc)break;}
        if(i==W16_MAX_HOOKS)return set(s,W16_E_HANDLE);
    }
    for(unsigned n=0;n<APIS;++n)(void)w16_hook_remove(v,v->kernel,api[n].ord);
    s->installed=0;return set(s,W16_OK);
}
