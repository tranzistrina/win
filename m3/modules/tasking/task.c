#include "task.h"
#define GEN_MAX 0xFFFFFFu
static int valid(const task_scheduler *s){return s&&s->slots&&s->capacity&&s->capacity<=TASK_MAX_SLOTS;}
static task_handle make_handle(uint16_t i,uint32_t gen){return (gen<<8)|(uint32_t)(i+1u);}
static int slot_index(const task_scheduler *s,task_handle h,uint16_t *idx){
    if(!valid(s))return TASK_EINVAL;
    unsigned low=h&255u; if(!low||low>s->capacity||!(h>>8))return TASK_ESTALE;
    const task_slot *t=&s->slots[low-1u];
    if(t->generation!=(h>>8)||t->state==TASK_FREE||t->state==TASK_RETIRED)return TASK_ESTALE;
    *idx=(uint16_t)(low-1u);return TASK_OK;
}
static int due(uint64_t now,uint64_t deadline){ return now-deadline<=TASK_MAX_DELTA; }
static void ready(task_slot *t,task_wake why,uint32_t bits){t->state=TASK_READY;t->wait_mask=0;t->has_deadline=0;t->wake_reason=why;t->wake_events=bits;}
static void collect(task_scheduler *s){
    for(uint16_t i=0;i<s->capacity;i++){
        task_slot *t=&s->slots[i];
        if(t->state==TASK_WAITING){uint32_t hit=t->pending&t->wait_mask;if(hit){t->pending&=~hit;ready(t,TASK_WAKE_EVENT,hit);continue;}}
        if(t->has_deadline&&due(s->now,t->deadline)){
            if(t->state==TASK_WAITING)ready(t,TASK_WAKE_TIMEOUT,0);
            else if(t->state==TASK_SLEEPING)ready(t,TASK_WAKE_SLEEP,0);
        }
    }
}
int task_init(task_scheduler *s,task_slot *slots,uint16_t n,uint64_t initial_ticks){
    if(!s||!slots||!n||n>TASK_MAX_SLOTS)return TASK_EINVAL;
    s->slots=slots;s->capacity=n;s->cursor=0;s->now=initial_ticks;s->running=TASK_INVALID;
    for(uint16_t i=0;i<n;i++){task_slot *t=&slots[i];*t=(task_slot){0};t->generation=1;t->state=TASK_FREE;}
    return TASK_OK;
}
int task_create(task_scheduler *s,task_handle parent,task_step_fn fn,void *ctx,task_handle *out){
    if(!valid(s)||!fn||!out)return TASK_EINVAL;
    if(parent){uint16_t i;int rc=slot_index(s,parent,&i);if(rc!=TASK_OK)return rc;if(s->slots[i].state==TASK_EXITED)return TASK_ESTATE;}
    for(uint16_t i=0;i<s->capacity;i++){
        task_slot *t=&s->slots[i];if(t->state!=TASK_FREE)continue;
        uint32_t gen=t->generation;*t=(task_slot){0};t->generation=gen;t->state=TASK_READY;t->parent=parent;t->step=fn;t->ctx=ctx;
        *out=make_handle(i,gen);return TASK_OK;
    }
    return TASK_EFULL;
}
int task_info_get(const task_scheduler *s,task_handle h,task_info *out){
    if(!out)return TASK_EINVAL;
    uint16_t i;int rc=slot_index(s,h,&i);if(rc!=TASK_OK)return rc;
    const task_slot *t=&s->slots[i];*out=(task_info){t->state,t->parent,t->pending,s->now,t->exit_code};return TASK_OK;
}
int task_signal(task_scheduler *s,task_handle h,uint32_t events){
    if(!events)return TASK_EINVAL;
    uint16_t i;int rc=slot_index(s,h,&i);if(rc!=TASK_OK)return rc;
    task_slot *t=&s->slots[i];if(t->state==TASK_EXITED)return TASK_ESTATE;
    t->pending|=events;collect(s);return TASK_OK;
}
int task_advance(task_scheduler *s,uint64_t elapsed){
    if(!valid(s)||elapsed>TASK_MAX_DELTA)return TASK_EINVAL;
    /* Prevent a running callback from changing the scheduler's time base mid-step. */
    if(s->running)return TASK_EBUSY;
    s->now+=elapsed;collect(s);return TASK_OK;
}
static int apply(task_scheduler *s,task_slot *t,task_action a){
    switch(a.kind){
    case TASK_ACT_YIELD:ready(t,TASK_WAKE_NONE,0);return TASK_OK;
    case TASK_ACT_SLEEP:
        if(a.ticks>TASK_MAX_DELTA)break;
        if(!a.ticks){ready(t,TASK_WAKE_SLEEP,0);return TASK_OK;}
        t->state=TASK_SLEEPING;t->has_deadline=1;t->deadline=s->now+a.ticks;return TASK_OK;
    case TASK_ACT_WAIT:
        if(!a.events||(a.ticks!=TASK_WAIT_FOREVER&&a.ticks>TASK_MAX_DELTA))break;
        t->state=TASK_WAITING;t->wait_mask=a.events;t->has_deadline=(a.ticks!=TASK_WAIT_FOREVER);
        if(t->has_deadline)t->deadline=s->now+a.ticks;
        collect(s);return TASK_OK;
    case TASK_ACT_EXIT:
        t->state=TASK_EXITED;t->exit_code=a.code;t->step=0;t->ctx=0;t->pending=0;t->wait_mask=0;t->has_deadline=0;return TASK_OK;
    default:break;
    }
    /* A buggy callback is quarantined: never retry an invalid action indefinitely. */
    t->state=TASK_EXITED;t->exit_code=TASK_EACTION;t->step=0;t->ctx=0;t->pending=0;t->wait_mask=0;t->has_deadline=0;
    return TASK_EACTION;
}
int task_run_one(task_scheduler *s,task_handle *ran){
    if(!valid(s)||!ran)return TASK_EINVAL;
    if(s->running)return TASK_EBUSY;
    *ran=TASK_INVALID;collect(s);
    for(uint16_t k=0;k<s->capacity;k++){
        uint16_t i=(uint16_t)((s->cursor+k)%s->capacity);task_slot *t=&s->slots[i];if(t->state!=TASK_READY)continue;
        task_handle h=make_handle(i,t->generation);s->cursor=(uint16_t)((i+1u)%s->capacity);s->running=h;t->state=TASK_RUNNING;
        task_wake why=t->wake_reason;uint32_t bits=t->wake_events;t->wake_reason=TASK_WAKE_NONE;t->wake_events=0;
        task_action a=t->step(s,h,t->ctx,why,bits);s->running=TASK_INVALID;*ran=h;
        return apply(s,t,a);
    }
    return TASK_EIDLE;
}
int task_reap(task_scheduler *s,task_handle h,int32_t *exit_code){
    uint16_t i;int rc=slot_index(s,h,&i);if(rc!=TASK_OK)return rc;task_slot *t=&s->slots[i];
    if(t->state!=TASK_EXITED)return TASK_ESTATE;
    if(exit_code)*exit_code=t->exit_code;
    uint32_t g=t->generation;*t=(task_slot){0};
    if(g==GEN_MAX){t->generation=g;t->state=TASK_RETIRED;}else{t->generation=g+1u;t->state=TASK_FREE;}return TASK_OK;
}
