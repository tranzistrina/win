#ifndef INH_TASK_H
#define INH_TASK_H
#if defined(TASK_FREESTANDING_TYPES)
/* Compiler-provided integer types for bare-metal toolchains without libc headers. */
typedef __UINT8_TYPE__ uint8_t;
typedef __UINT16_TYPE__ uint16_t;
typedef __UINT32_TYPE__ uint32_t;
typedef __UINT64_TYPE__ uint64_t;
typedef __INT32_TYPE__ int32_t;
#ifndef UINT64_MAX
#define UINT64_MAX __UINT64_MAX__
#endif
#else
#include <stdint.h>
#endif

#define TASK_MAX_SLOTS 64u
#define TASK_WAIT_FOREVER UINT64_MAX
#define TASK_MAX_DELTA (UINT64_MAX/2u)
typedef uint32_t task_handle;
#define TASK_INVALID ((task_handle)0)

typedef enum { TASK_FREE, TASK_READY, TASK_RUNNING, TASK_SLEEPING, TASK_WAITING, TASK_EXITED, TASK_RETIRED } task_state;
typedef enum { TASK_ACT_YIELD, TASK_ACT_SLEEP, TASK_ACT_WAIT, TASK_ACT_EXIT } task_action_kind;
typedef enum { TASK_WAKE_NONE, TASK_WAKE_EVENT, TASK_WAKE_TIMEOUT, TASK_WAKE_SLEEP } task_wake;
typedef enum { TASK_OK=0, TASK_EINVAL=-1, TASK_ESTALE=-2, TASK_EFULL=-3, TASK_EBUSY=-4, TASK_ESTATE=-5, TASK_EIDLE=-6, TASK_EACTION=-7 } task_result;
typedef struct task_scheduler task_scheduler;
typedef struct { task_action_kind kind; uint32_t events; uint64_t ticks; int32_t code; } task_action;
typedef task_action (*task_step_fn)(task_scheduler *scheduler, task_handle self, void *ctx, task_wake reason, uint32_t wake_events);
/* Slots supplied by caller; no dynamic allocation or hidden global state. */
typedef struct {
    uint32_t generation;
    task_state state;
    task_handle parent;
    task_step_fn step;
    void *ctx;
    uint64_t deadline;
    uint32_t pending, wait_mask, wake_events;
    task_wake wake_reason;
    uint8_t has_deadline;
    int32_t exit_code;
} task_slot;
struct task_scheduler {
    task_slot *slots;
    uint16_t capacity, cursor;
    uint64_t now;
    task_handle running;
};
typedef struct { task_state state; task_handle parent; uint32_t pending; uint64_t now; int32_t exit_code; } task_info;

int task_init(task_scheduler *s, task_slot *slots, uint16_t capacity, uint64_t initial_ticks);
int task_create(task_scheduler *s, task_handle parent, task_step_fn fn, void *ctx, task_handle *out);
int task_info_get(const task_scheduler *s, task_handle h, task_info *out);
int task_signal(task_scheduler *s, task_handle h, uint32_t events);
int task_advance(task_scheduler *s, uint64_t elapsed);
int task_run_one(task_scheduler *s, task_handle *ran);
int task_reap(task_scheduler *s, task_handle h, int32_t *exit_code);
static inline task_action task_yield(void){ return (task_action){TASK_ACT_YIELD,0,0,0}; }
static inline task_action task_sleep(uint64_t ticks){ return (task_action){TASK_ACT_SLEEP,0,ticks,0}; }
static inline task_action task_wait(uint32_t mask,uint64_t timeout){ return (task_action){TASK_ACT_WAIT,mask,timeout,0}; }
static inline task_action task_exit(int32_t code){ return (task_action){TASK_ACT_EXIT,0,0,code}; }
#endif
