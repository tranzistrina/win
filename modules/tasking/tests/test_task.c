#include "task.h"
#include <assert.h>
#include <stdio.h>
typedef struct { int stage,steps; uint32_t bits; task_wake why; } context;
static task_action ticker(task_scheduler*s,task_handle h,void*v,task_wake w,uint32_t b){(void)s;(void)h;(void)w;(void)b;context*c=v;c->steps++;return c->steps==3?task_exit(17):task_yield();}
static task_action waiter(task_scheduler*s,task_handle h,void*v,task_wake w,uint32_t b){(void)s;(void)h;context*c=v;c->why=w;c->bits=b;return c->stage++?task_exit(20):task_wait(3,10);}
static task_action sleeper(task_scheduler*s,task_handle h,void*v,task_wake w,uint32_t b){(void)s;(void)h;(void)b;context*c=v;c->why=w;return c->stage++?task_exit(21):task_sleep(5);}
static task_action invalid(task_scheduler*s,task_handle h,void*v,task_wake w,uint32_t b){(void)s;(void)h;(void)v;(void)w;(void)b;return task_wait(0,0);}
static task_action nested(task_scheduler*s,task_handle h,void*v,task_wake w,uint32_t b){(void)h;(void)v;(void)w;(void)b;task_handle n;assert(task_run_one(s,&n)==TASK_EBUSY);assert(task_advance(s,1)==TASK_EBUSY);return task_exit(0);}
static void step(task_scheduler*s,task_handle expected){task_handle h;assert(task_run_one(s,&h)==TASK_OK&&h==expected);}
static task_state state(task_scheduler*s,task_handle h){task_info t;assert(task_info_get(s,h,&t)==TASK_OK);return t.state;}
int main(void){
 task_scheduler s;task_slot slots[4];task_handle a,b,c,d,ran,again;context x={0},y={0};int32_t ec;
 assert(task_init(&s,slots,4,0)==TASK_OK);
 assert(task_create(&s,0,ticker,&x,&a)==TASK_OK);assert(task_create(&s,a,ticker,&y,&b)==TASK_OK);
 for(int i=0;i<3;i++){step(&s,a);step(&s,b);assert(x.steps==i+1&&y.steps==i+1);}assert(state(&s,a)==TASK_EXITED&&state(&s,b)==TASK_EXITED);
 assert(task_run_one(&s,&ran)==TASK_EIDLE&&ran==TASK_INVALID);assert(task_reap(&s,a,&ec)==TASK_OK&&ec==17);assert(task_signal(&s,a,1)==TASK_ESTALE);assert(task_reap(&s,b,0)==TASK_OK);
 assert(task_create(&s,0,ticker,&x,&again)==TASK_OK&&again!=a);assert(task_info_get(&s,a,0)==TASK_EINVAL);
 puts("PASS fairness, lifecycle, stale handle");
 assert(task_init(&s,slots,4,0)==TASK_OK);x=(context){0};y=(context){0};
 assert(task_create(&s,0,waiter,&x,&a)==TASK_OK);assert(task_create(&s,0,waiter,&y,&b)==TASK_OK);
 assert(task_signal(&s,a,5)==TASK_OK);step(&s,a);assert(state(&s,a)==TASK_READY);step(&s,b);assert(state(&s,b)==TASK_WAITING);
 step(&s,a);assert(x.why==TASK_WAKE_EVENT&&x.bits==1);assert(task_advance(&s,9)==TASK_OK);assert(state(&s,b)==TASK_WAITING);
 assert(task_signal(&s,b,2)==TASK_OK);step(&s,b);assert(y.why==TASK_WAKE_EVENT&&y.bits==2);
 puts("PASS event before wait, event wake, masked bits");
 assert(task_init(&s,slots,4,UINT64_MAX-2)==TASK_OK);x=(context){0};y=(context){0};
 assert(task_create(&s,0,sleeper,&x,&a)==TASK_OK);assert(task_create(&s,0,waiter,&y,&b)==TASK_OK);step(&s,a);step(&s,b);
 assert(task_advance(&s,4)==TASK_OK);assert(state(&s,a)==TASK_SLEEPING&&state(&s,b)==TASK_WAITING);
 assert(task_advance(&s,1)==TASK_OK);step(&s,a);assert(x.why==TASK_WAKE_SLEEP);
 assert(task_advance(&s,5)==TASK_OK);step(&s,b);assert(y.why==TASK_WAKE_TIMEOUT);assert(s.now==7);
 puts("PASS sleeping/timeout across UINT64 wrap");
 assert(task_init(&s,slots,4,0)==TASK_OK);x=(context){0};
 assert(task_create(&s,0,invalid,0,&a)==TASK_OK);assert(task_create(&s,0,nested,0,&b)==TASK_OK);assert(task_create(&s,0,ticker,&x,&c)==TASK_OK);assert(task_create(&s,c,ticker,&x,&d)==TASK_OK);
 assert(task_create(&s,0,ticker,&x,&again)==TASK_EFULL);assert(task_run_one(&s,&ran)==TASK_EACTION&&ran==a);assert(state(&s,a)==TASK_EXITED);assert(task_reap(&s,a,&ec)==TASK_OK&&ec==TASK_EACTION);step(&s,b);
 assert(task_reap(&s,c,0)==TASK_ESTATE);assert(task_signal(&s,b,0)==TASK_EINVAL);assert(task_advance(&s,UINT64_MAX)==TASK_EINVAL);
 puts("PASS capacity, invalid action quarantine, reentrancy, validation");
 assert(task_init(&s,slots,1,0)==TASK_OK);slots[0].generation=0xFFFFFFu;assert(task_create(&s,0,nested,0,&a)==TASK_OK);step(&s,a);assert(task_reap(&s,a,0)==TASK_OK);assert(task_create(&s,0,nested,0,&b)==TASK_EFULL);assert(task_signal(&s,a,1)==TASK_ESTALE);
 puts("PASS generation retirement");
 return 0;
}
