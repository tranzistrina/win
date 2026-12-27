#include "win16_internal.h"

static unsigned asc_upper(unsigned c) {return c>='a'&&c<='z'?c-32:c;}
int w16i_nameok(const char *n) {
    if(!n||!*n)return 0;
    for(size_t i=0;i<=W16_NAME_MAX;++i) {
        unsigned c=(unsigned char)n[i];
        if(!c)return 1;
        if(c<33||c>126||c=='/'||c=='\\'||c==':')return 0;
    }
    return 0;
}
int w16i_eq(const char *a,const char *b) {
    while(*a && *b && asc_upper((unsigned char)*a)==asc_upper((unsigned char)*b)){++a;++b;}
    return !*a && !*b;
}
void w16i_namecpy(char *d,const char *s){do{*d++=*s;}while(*s++);}
w16_module *w16i_mod(w16_vm *v,uint16_t id){
    if(v&&id)for(unsigned i=0;i<W16_MAX_MODULES;++i)if(v->modules[i].id==id)return &v->modules[i];
    return 0;
}
w16_instance *w16i_ins(w16_vm *v,uint16_t id){
    if(v&&id)for(unsigned i=0;i<W16_MAX_INSTANCES;++i)if(v->instances[i].id==id)return &v->instances[i];
    return 0;
}
w16_task *w16i_task(w16_vm *v,uint16_t id){
    if(v&&id)for(unsigned i=0;i<W16_MAX_TASKS;++i)if(v->tasks[i].id==id)return &v->tasks[i];
    return 0;
}
w16_err w16i_set(w16_vm *v,w16_err e) {
    if(v){w16_task *t=w16i_task(v,v->current);if(t)t->err=e;else v->boot_err=e;}
    return e;
}
w16_err w16_last_error(const w16_vm *v) {
    if(!v)return W16_E_ARGUMENT;
    if(v->current) for(unsigned i=0;i<W16_MAX_TASKS;++i) if(v->tasks[i].id==v->current)return v->tasks[i].err;
    return v->boot_err;
}
const char *w16_error_name(w16_err e) {
    static const char *const n[]={"ok","argument","handle","selector","bounds","access","no-memory","table-full","ids-exhausted","locked","not-locked","lock-limit","discarded","flags","unterminated","duplicate","not-found","unsupported","stack-frame","return-address","busy"};
    return (unsigned)e<sizeof(n)/sizeof(n[0])?n[(unsigned)e]:"invalid-error";
}
w16_err w16_init(w16_vm *v,uint8_t *arena,uint32_t n) {
    if(!v || (n&&!arena))return W16_E_ARGUMENT;
    if(w16i_overlap(v,sizeof *v,arena,n))return W16_E_ACCESS;
    w16i_zero(v,sizeof *v);v->arena=arena;v->arena_size=n;
    /* Version identity, not a claim that DOS, BIOS or full Windows are present. */
    v->version=UINT32_C(0x05000a03);v->next_sel=32;v->next_obj=32;
    v->kernel=w16_module_add(v,"KERNEL");
    return v->kernel?W16_OK:w16_last_error(v);
}
static uint16_t oid(w16_vm *v,unsigned tag) {
    if(v->next_obj>8191u){w16i_set(v,W16_E_IDS);return 0;}
    return (uint16_t)((v->next_obj++<<3)|tag);
}
w16_handle w16_module_add(w16_vm *v,const char *name) {
    if(!v||!w16i_nameok(name)){w16i_set(v,W16_E_ARGUMENT);return 0;}
    if(v->busy){w16i_set(v,W16_E_BUSY);return 0;}
    unsigned empty=W16_MAX_MODULES;
    for(unsigned i=0;i<W16_MAX_MODULES;++i){
        if(!v->modules[i].id){if(empty==W16_MAX_MODULES)empty=i;}
        else if(w16i_eq(v->modules[i].name,name)){w16i_set(v,W16_E_DUPLICATE);return 0;}
    }
    if(empty==W16_MAX_MODULES){w16i_set(v,W16_E_TABLE);return 0;}
    uint16_t id=oid(v,1);if(!id)return 0;
    v->modules[empty].id=id;w16i_namecpy(v->modules[empty].name,name);w16i_set(v,W16_OK);return id;
}
w16_handle w16_module_find(w16_vm *v,const char *name){
    if(!v || !w16i_nameok(name)){w16i_set(v,W16_E_ARGUMENT);return 0;}
    for(unsigned i=0;i<W16_MAX_MODULES;++i)if(v->modules[i].id&&w16i_eq(v->modules[i].name,name)){
        w16i_set(v,W16_OK);return v->modules[i].id;
    }
    w16i_set(v,W16_E_NOT_FOUND);return 0;
}
w16_err w16_module_drop(w16_vm *v,w16_handle h){
    w16_module *m=w16i_mod(v,h);if(!m)return w16i_set(v,W16_E_HANDLE);
    if(v->busy||h==v->kernel)return w16i_set(v,W16_E_BUSY);
    for(unsigned i=0;i<W16_MAX_INSTANCES;++i)if(v->instances[i].id&&v->instances[i].module==h)return w16i_set(v,W16_E_BUSY);
    for(unsigned i=0;i<W16_MAX_HOOKS;++i)if(v->hooks[i].module==h)return w16i_set(v,W16_E_BUSY);
    w16i_zero(m,sizeof *m);return w16i_set(v,W16_OK);
}
w16_handle w16_instance_add(w16_vm *v,w16_handle m,uint16_t ds){
    if(!w16i_mod(v,m)){w16i_set(v,W16_E_HANDLE);return 0;}
    if(v->busy){w16i_set(v,W16_E_BUSY);return 0;}
    w16_region *r=w16i_seg(v,ds);
    if(!r || r->kind!=W16I_EXTERNAL || !(r->perm&W16_SEG_WRITE)){w16i_set(v,W16_E_SELECTOR);return 0;}
    for(unsigned i=0;i<W16_MAX_INSTANCES;++i)if(!v->instances[i].id){
        uint16_t id=oid(v,2);if(!id)return 0;
        v->instances[i].id=id;v->instances[i].module=m;v->instances[i].ds=ds;w16i_set(v,W16_OK);return id;
    }
    w16i_set(v,W16_E_TABLE);return 0;
}
w16_err w16_instance_drop(w16_vm *v,w16_handle h){
    w16_instance *p=w16i_ins(v,h);if(!p)return w16i_set(v,W16_E_HANDLE);
    if(v->busy)return w16i_set(v,W16_E_BUSY);
    for(unsigned i=0;i<W16_MAX_TASKS;++i)if(v->tasks[i].id&&v->tasks[i].instance==h)return w16i_set(v,W16_E_BUSY);
    w16i_zero(p,sizeof *p);return w16i_set(v,W16_OK);
}
w16_handle w16_task_add(w16_vm *v,w16_handle ins){
    if(!w16i_ins(v,ins)){w16i_set(v,W16_E_HANDLE);return 0;}
    if(v->busy){w16i_set(v,W16_E_BUSY);return 0;}
    for(unsigned i=0;i<W16_MAX_TASKS;++i)if(!v->tasks[i].id){
        uint16_t id=oid(v,3);if(!id)return 0;
        v->tasks[i].id=id;v->tasks[i].instance=ins;v->tasks[i].err=W16_OK;v->tasks[i].mode=0;
        w16i_set(v,W16_OK);return id;
    }
    w16i_set(v,W16_E_TABLE);return 0;
}
w16_err w16_task_switch(w16_vm *v,w16_handle h){
    if(!v)return W16_E_ARGUMENT;
    if(v->busy)return w16i_set(v,W16_E_BUSY);
    if(h&&!w16i_task(v,h))return w16i_set(v,W16_E_HANDLE);
    v->current=h;return W16_OK; /* scheduler action MUST NOT erase either task's diagnostic */
}
w16_err w16_task_drop(w16_vm *v,w16_handle h){
    w16_task *t=w16i_task(v,h);if(!t)return w16i_set(v,W16_E_HANDLE);
    if(v->busy||v->current==h)return w16i_set(v,W16_E_BUSY);
    w16i_zero(t,sizeof *t);return w16i_set(v,W16_OK);
}
w16_handle w16_current_task(w16_vm *v){
    if(!v||!v->current){w16i_set(v,W16_E_NOT_FOUND);return 0;}
    w16i_set(v,W16_OK);return v->current;
}
w16_handle w16_current_module(w16_vm *v){
    w16_task *t=v?w16i_task(v,v->current):0;w16_instance *i=t?w16i_ins(v,t->instance):0;
    if(!i){w16i_set(v,W16_E_NOT_FOUND);return 0;}
    w16i_set(v,W16_OK);return i->module;
}
uint16_t w16_set_error_mode(w16_vm *v,uint16_t mode){
    w16_task *t=v?w16i_task(v,v->current):0;
    if(!t){w16i_set(v,W16_E_NOT_FOUND);return 0;}
    uint16_t old=t->mode;t->mode=mode;w16i_set(v,W16_OK);return old;
}
uint32_t w16_version(w16_vm *v){if(!v)return 0;w16i_set(v,W16_OK);return v->version;}
