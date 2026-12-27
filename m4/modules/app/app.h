#ifndef INHDESK_APP_H
#define INHDESK_APP_H
/* Isolated, bounded Win16 NE application runner. No native binary execution. */
#include "ne.h"
#include "x86.h"
#include "win16.h"
#include "task.h"

#define APP_FIRST_SEL 0x1007u
#define APP_THUNK_SEL 0x5007u
#define APP_THUNK_INT 0x80u
#define APP_MAX_SEGMENTS (W16_MAX_REGIONS-1u)
#define APP_MAX_IMPORTS 128u

typedef enum {
    APP_OK=0,APP_BUDGET,APP_STOP,APP_FAULT,APP_E_ARGUMENT,APP_E_STATE,
    APP_E_NE,APP_E_ABI,APP_E_LAYOUT,APP_E_IMPORTS,APP_E_SCHED
} app_status;
typedef enum { APP_EMPTY,APP_LOADING,APP_RUNNABLE,APP_RUNNING,APP_EXITED,APP_FAILED } app_state;
typedef enum { APP_PHASE_NONE,APP_PHASE_PARSE,APP_PHASE_SETUP,APP_PHASE_LINK,
               APP_PHASE_MAP,APP_PHASE_TASK,APP_PHASE_RUN } app_phase;
typedef struct {
    app_status status; app_phase phase; ne_error ne; w16_err abi;
    x86_result cpu; x86_fault fault; int scheduler_error;
    char import_module[W16_NAME_MAX+1],import_name[W16_NAME_MAX+1];
    uint16_t import_ordinal;
} app_diag;
typedef struct { uint16_t module,ordinal; } app_import;
typedef struct {
    /* Optional trusted registration and teardown. No callback is required
       for built-in KERNEL services. See lifetime and isolation in README. */
    w16_err (*configure)(void *ctx,w16_vm *vm);
    void (*cleanup)(void *ctx,w16_vm *vm);
    void *ctx;
} app_services;
typedef struct app_process {
    app_state state; app_diag diag;
    uint8_t *arena,*heap; size_t arena_size; uint32_t heap_size;
    ne_image image; ne_workspace scratch; ne_mapping maps[APP_MAX_SEGMENTS]; ne_loaded loaded;
    w16_vm vm; x86_cpu cpu; x86_bus bus;
    task_scheduler scheduler; task_slot slot;
    task_handle task; w16_handle module,instance,guest_task;
    app_services services; uint8_t service_live;
    app_import imports[APP_MAX_IMPORTS];
    uint8_t thunk[2u*APP_MAX_IMPORTS]; uint16_t import_count;
    uint32_t budget,last_used; uint64_t instructions,slices,api_calls;
    uint8_t exit_code,exit_requested;
    /* Register-aware Win16 startup. Only used by tasks importing InitTask. */
    uint16_t startup_sel;
    uint8_t startup_stage;
    uint8_t startup_psp[256];
} app_process;

/* All objects and buffers must be disjoint; no library allocation.
   app_init is called before first use, app_unload between applications. */
app_status app_init(app_process *,void *segment_arena,size_t segment_capacity,
                    void *guest_heap,uint32_t heap_capacity);
app_status app_load(app_process *,const void *bytes,size_t size,const char *module_name,
                    const app_services *);
app_status app_run(app_process *,uint32_t budget,uint32_t *used);
app_status app_unload(app_process *);
const char *app_status_name(app_status);
#endif
