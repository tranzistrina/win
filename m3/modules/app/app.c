#include "app.h"

static void zero(void *a,size_t n) {
    uint8_t *p=a; while(n--) *p++=0;
}
static int overlaps(const void *p,size_t n,const void *q,size_t m) {
    if (!n || !m) return 0;
    uintptr_t a=(uintptr_t)p,b=(uintptr_t)q,top=(uintptr_t)-1;
    if (n-1>top-a || m-1>top-b) return 1;
    return a<=b ? b-a<n : a-b<m;
}
static int name_copy(char out[W16_NAME_MAX+1],ne_view in) {
    size_t i;
    for(i=0;i<in.n && i<W16_NAME_MAX;i++) {
        unsigned c=in.p[i];
        if(c<33 || c>126 || c=='/' || c=='\\' || c==':') break;
        out[i]=(char)c;
    }
    out[i]=0; return i==in.n && i!=0;
}
static void inc(uint64_t *n,uint32_t count) {
    if (*n>UINT64_MAX-count) *n=UINT64_MAX; else *n+=count;
}
static app_status reset_vm(app_process *p) {
    if (p->service_live && p->services.cleanup)
        p->services.cleanup(p->services.ctx,&p->vm);
    p->service_live=0; p->services=(app_services){0};
    /* No stale module/task/selector, including guest global/local heap objects.
       Fresh VM, not a series of unbinds that could fail on live locals. */
    w16_err err=w16_init(&p->vm,p->heap,p->heap_size);
    zero(&p->cpu,sizeof p->cpu);
    zero(&p->bus,sizeof p->bus);
    zero(&p->image,sizeof p->image);
    zero(&p->loaded,sizeof p->loaded);
    zero(p->maps,sizeof p->maps);
    zero(p->imports,sizeof p->imports);
    zero(p->thunk,sizeof p->thunk);
    zero(&p->scheduler,sizeof p->scheduler);
    zero(&p->slot,sizeof p->slot);
    p->task=0;p->module=0;p->instance=0;p->guest_task=0;
    p->import_count=0;p->budget=0;p->last_used=0;
    p->instructions=0;p->slices=0;p->api_calls=0;
    p->exit_code=0;p->exit_requested=0;
    if(err!=W16_OK) {p->diag.abi=err;p->state=APP_FAILED;return APP_E_ABI;}
    p->state=APP_EMPTY;return APP_OK;
}
app_status app_init(app_process *p,void *arena,size_t cap,void *heap,uint32_t heap_cap) {
    if(!p || !arena || !cap || !heap || !heap_cap ||
       overlaps(p,sizeof *p,arena,cap) || overlaps(p,sizeof *p,heap,heap_cap) ||
       overlaps(arena,cap,heap,heap_cap)) return APP_E_ARGUMENT;
    zero(p,sizeof *p);
    p->arena=arena;p->heap=heap;p->arena_size=cap;p->heap_size=heap_cap;
    return reset_vm(p);
}
static app_status reject(app_process *p,app_status status) {
    app_status r=reset_vm(p);
    if(r!=APP_OK) status=r;
    p->diag.status=status;return status;
}
static int resolve(void *opaque,ne_view module,uint16_t ord,ne_view name,ne_far *target) {
    app_process *p=opaque;
    p->diag.import_ordinal=ord;
    int m=name_copy(p->diag.import_module,module),n=1;
    p->diag.import_name[0]=0;
    if(name.p) n=name_copy(p->diag.import_name,name);
    if(!m || !n) {p->diag.abi=W16_E_ARGUMENT;return 0;}
    w16_handle mod=w16_module_find(&p->vm,p->diag.import_module);
    if(!mod) {p->diag.abi=w16_last_error(&p->vm);return 0;}
    uint16_t found=0;
    p->diag.abi=w16_export_resolve(&p->vm,mod,name.p?p->diag.import_name:0,ord,&found);
    if(p->diag.abi!=W16_OK || !found) return 0;
    uint16_t i;
    for(i=0;i<p->import_count;i++)
        if(p->imports[i].module==mod && p->imports[i].ordinal==found) break;
    if(i==p->import_count) {
        if(i==APP_MAX_IMPORTS) {p->diag.abi=W16_E_TABLE;return 0;}
        p->imports[i]=(app_import){mod,found};
        p->thunk[2u*i]=0xcd;p->thunk[2u*i+1u]=APP_THUNK_INT;
        p->import_count++;
    }
    *target=(ne_far){APP_THUNK_SEL,(uint16_t)(i*2u)};
    return 1;
}
static uint8_t *guest_map(void *opaque,uint16_t s,uint16_t o,uint32_t n,x86_access access) {
    app_process *p=opaque;
    uint8_t perm=access==X86_READ ? W16_SEG_READ :
                 access==X86_WRITE ? W16_SEG_WRITE : W16_SEG_EXEC;
    if(s==APP_THUNK_SEL && access==X86_EXEC) {
        /* x86_fault.{cs,ip} is initialized before every decoder pass.
           An outside branch target must be aligned; the only valid inside
           instruction fetches are its own two bytes. */
        if(p->diag.fault.cs==APP_THUNK_SEL) {
            uint16_t start=p->diag.fault.ip;
            if((start&1u) || start/2u>=p->import_count ||
               o<start || (uint32_t)o+n>(uint32_t)start+2u) return 0;
        } else if(o&1u) return 0;
    }
    return w16_mem_map(&p->vm,w16_ptr(s,o),n,perm);
}
static x86_result guest_int(void *opaque,x86_cpu *c,uint8_t vector) {
    app_process *p=opaque;
    if(vector==0x21u && (c->r[X86_AX]>>8)==0x4cu && c->s[X86_CS]!=APP_THUNK_SEL) {
        p->exit_requested=1;p->exit_code=(uint8_t)c->r[X86_AX];return X86_STOP;
    }
    uint16_t at=p->diag.fault.ip;
    if(vector!=APP_THUNK_INT || c->s[X86_CS]!=APP_THUNK_SEL ||
       p->diag.fault.cs!=APP_THUNK_SEL || (at&1u) ||
       at/2u>=p->import_count || c->ip!=at+2u ||
       p->thunk[at]!=0xcdu || p->thunk[at+1u]!=APP_THUNK_INT)
        return X86_INTERRUPT;
    /* A thunk cannot be a legitimate far-return address: its sole
       instruction dispatches a service and returns to executable guest code. */
    uint8_t *frame=w16_mem_map(&p->vm,w16_ptr(c->s[X86_SS],c->r[X86_SP]),4,W16_SEG_READ);
    if (!frame) {p->diag.abi=W16_E_FRAME;return X86_INTERRUPT;}
    uint16_t return_cs=(uint16_t)(frame[2]|((uint16_t)frame[3]<<8));
    if(return_cs==APP_THUNK_SEL) {p->diag.abi=W16_E_RETURN;return X86_INTERRUPT;}
    app_import imp=p->imports[at/2u];
    w16_regs r={.ax=c->r[X86_AX],.dx=c->r[X86_DX],.ss=c->s[X86_SS],
                .sp=c->r[X86_SP],.cs=c->s[X86_CS],.ip=c->ip,.ds=c->s[X86_DS]};
    p->diag.abi=w16_dispatch_ord(&p->vm,&r,imp.module,imp.ordinal);
    if(p->diag.abi!=W16_OK) return X86_INTERRUPT;
    c->r[X86_AX]=r.ax;c->r[X86_DX]=r.dx;c->r[X86_SP]=r.sp;c->s[X86_CS]=r.cs;c->ip=r.ip;
    inc(&p->api_calls,1);return X86_OK;
}
static task_action guest_slice(task_scheduler *s,task_handle h,void *opaque,
                               task_wake why,uint32_t events) {
    (void)s;(void)h;(void)why;(void)events;
    app_process *p=opaque;
    if(p->state!=APP_RUNNING) return task_exit(-1);
    inc(&p->slices,1);
    p->diag.cpu=x86_run(&p->cpu,&p->bus,p->budget,&p->last_used);
    inc(&p->instructions,p->last_used);
    return p->diag.cpu==X86_BUDGET ? task_yield() :
        task_exit(p->diag.cpu==X86_STOP && p->exit_requested ? (int32_t)p->exit_code : -1);
}

app_status app_load(app_process *p,const void *bytes,size_t size,const char *module,
                    const app_services *services) {
    if(!p || !bytes || !size || !module) return APP_E_ARGUMENT;
    if(p->state!=APP_EMPTY) return APP_E_STATE;
    if(overlaps(p,sizeof *p,bytes,size) || overlaps(p->arena,p->arena_size,bytes,size) ||
       overlaps(p->heap,p->heap_size,bytes,size)) return APP_E_ARGUMENT;
    char mod[W16_NAME_MAX+1]; size_t i=0;
    while(i<W16_NAME_MAX && module[i]) {mod[i]=module[i];i++;}
    if(module[i]) return APP_E_ARGUMENT;
    mod[i]=0;if(!i)return APP_E_ARGUMENT;
    app_services conf=services?*services:(app_services){0};
    p->state=APP_LOADING;zero(&p->diag,sizeof p->diag);
    p->diag.phase=APP_PHASE_PARSE;
    if(ne_parse(&p->image,bytes,size,&p->diag.ne)!=NE_OK) return reject(p,APP_E_NE);
    /* Standalone EXE with writable automatic DGROUP and stack, not DLL.
       Leave room for the RX thunk segment and runtime heap allocations. */
    ne_image *im=&p->image;
    if(!im->cs || !im->ss || !im->auto_data || (im->flags&0x8000u) ||
       im->segment_count>APP_MAX_SEGMENTS || im->bytes_needed>p->arena_size ||
       (im->segments[im->auto_data-1].flags&0x0080u) ||
       (im->segments[im->ss-1].flags&0x0080u))
        return reject(p,APP_E_LAYOUT);
    p->diag.phase=APP_PHASE_SETUP;
    p->services=conf;p->service_live=1;
    if(conf.configure) {
        p->diag.abi=conf.configure(conf.ctx,&p->vm);
        if(p->diag.abi!=W16_OK) return reject(p,APP_E_ABI);
    }
    p->diag.phase=APP_PHASE_LINK;
    ne_status n=ne_load(im,APP_FIRST_SEL,p->maps,APP_MAX_SEGMENTS,p->arena,
                       p->arena_size,&p->scratch,resolve,p,&p->loaded,&p->diag.ne);
    if(n!=NE_OK) return reject(p,n==NE_E_IMPORT?APP_E_IMPORTS:APP_E_NE);
    p->diag.import_module[0]=p->diag.import_name[0]=0;p->diag.import_ordinal=0;
    p->diag.phase=APP_PHASE_MAP;
    /* SP=0 represents a 64 KiB stack top, not offset zero in a short stack.
       A short stack with SP below the smallest far-call frame is not useful. */
    uint32_t stack_limit=p->maps[im->ss-1].length;
    if((!p->loaded.stack.offset && stack_limit!=65536u) ||
       (p->loaded.stack.offset && p->loaded.stack.offset<4u))
        return reject(p,APP_E_LAYOUT);
    for(unsigned j=0;j<p->loaded.count;j++) {
        ne_mapping *m=&p->maps[j];
        uint8_t perm;
        if(m->flags&NE_SEG_DATA)
            perm=(uint8_t)(W16_SEG_READ|((m->flags&0x0080u)?0u:W16_SEG_WRITE));
        else perm=(uint8_t)(W16_SEG_EXEC|((m->flags&0x0080u)?0u:W16_SEG_READ));
        p->diag.abi=w16_seg_bind_at(&p->vm,m->selector,m->bytes,m->length,perm);
        if(p->diag.abi!=W16_OK) return reject(p,APP_E_ABI);
    }
    if(p->import_count) {
        p->diag.abi=w16_seg_bind_at(&p->vm,APP_THUNK_SEL,p->thunk,2u*p->import_count,
                                   W16_SEG_READ|W16_SEG_EXEC);
        if(p->diag.abi!=W16_OK) return reject(p,APP_E_ABI);
    }
    /* A local-heap range must not consume explicit stack top or file data. */
    if(im->init_heap) {
        uint32_t end=p->maps[im->auto_data-1].length,start=(end-im->init_heap+1u)&~1u;
        uint32_t stack_top=p->loaded.stack.offset;
        if(!stack_top) stack_top=65536u;
        if(start>=end || !start || (im->ss==im->auto_data && stack_top>start))
            return reject(p,APP_E_LAYOUT);
        p->diag.abi=w16_local_attach(&p->vm,p->loaded.ds,start,end);
        if(p->diag.abi!=W16_OK) return reject(p,APP_E_ABI);
    }
    p->diag.phase=APP_PHASE_TASK;
    if(!(p->module=w16_module_add(&p->vm,mod)) ||
       !(p->instance=w16_instance_add(&p->vm,p->module,p->loaded.ds)) ||
       !(p->guest_task=w16_task_add(&p->vm,p->instance))) {
        p->diag.abi=w16_last_error(&p->vm);return reject(p,APP_E_ABI);
    }
    p->diag.abi=w16_task_switch(&p->vm,p->guest_task);
    if(p->diag.abi!=W16_OK) return reject(p,APP_E_ABI);
    p->diag.scheduler_error=task_init(&p->scheduler,&p->slot,1,0);
    if(p->diag.scheduler_error==TASK_OK)
        p->diag.scheduler_error=task_create(&p->scheduler,0,guest_slice,p,&p->task);
    if(p->diag.scheduler_error!=TASK_OK) return reject(p,APP_E_SCHED);
    x86_reset(&p->cpu);
    p->cpu.s[X86_CS]=p->loaded.entry.selector;p->cpu.ip=p->loaded.entry.offset;
    p->cpu.s[X86_SS]=p->loaded.stack.selector;p->cpu.r[X86_SP]=p->loaded.stack.offset;
    p->cpu.s[X86_DS]=p->cpu.s[X86_ES]=p->loaded.ds;
    p->bus=(x86_bus){p,guest_map,guest_int,&p->diag.fault};
    p->diag.phase=APP_PHASE_NONE;p->diag.status=APP_OK;p->state=APP_RUNNABLE;
    return APP_OK;
}
app_status app_run(app_process *p,uint32_t budget,uint32_t *used) {
    if(used)*used=0;
    if(!p)return APP_E_ARGUMENT;
    if(p->state!=APP_RUNNABLE)return APP_E_STATE;
    p->diag.phase=APP_PHASE_RUN;p->diag.abi=W16_OK;p->diag.cpu=X86_OK;
    p->budget=budget;p->last_used=0;p->state=APP_RUNNING;
    task_handle ran;
    p->diag.scheduler_error=task_run_one(&p->scheduler,&ran);
    if(used)*used=p->last_used;
    if(p->diag.scheduler_error!=TASK_OK || ran!=p->task) {
        p->state=APP_FAILED;return p->diag.status=APP_E_SCHED;
    }
    if(p->diag.cpu==X86_BUDGET) {
        p->state=APP_RUNNABLE;return p->diag.status=APP_BUDGET;
    }
    int32_t code=0;
    p->diag.scheduler_error=task_reap(&p->scheduler,p->task,&code);p->task=0;
    if(p->diag.scheduler_error!=TASK_OK) {
        p->state=APP_FAILED;return p->diag.status=APP_E_SCHED;
    }
    if(p->diag.cpu==X86_STOP && p->exit_requested && code==p->exit_code) {
        p->state=APP_EXITED;return p->diag.status=APP_STOP;
    }
    p->state=APP_FAILED;return p->diag.status=APP_FAULT;
}
app_status app_unload(app_process *p) {
    if(!p)return APP_E_ARGUMENT;
    if(p->state==APP_LOADING || p->state==APP_RUNNING)return APP_E_STATE;
    /* Ensure trusted teardown cannot recursively enter the runtime. */
    p->state=APP_LOADING;
    zero(&p->diag,sizeof p->diag);return reset_vm(p);
}
const char *app_status_name(app_status s) {
    switch(s) {
    case APP_OK:return "ok";case APP_BUDGET:return "budget";case APP_STOP:return "exited";
    case APP_FAULT:return "guest fault";case APP_E_ARGUMENT:return "argument";
    case APP_E_STATE:return "state";case APP_E_NE:return "NE error";case APP_E_ABI:return "Win16 ABI error";
    case APP_E_LAYOUT:return "unsupported app layout";case APP_E_IMPORTS:return "unresolved import";
    case APP_E_SCHED:return "scheduler error";default:return "unknown";
    }
}
