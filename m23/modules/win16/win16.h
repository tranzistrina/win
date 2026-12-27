#ifndef INHDESK_WIN16_H
#define INHDESK_WIN16_H
/* Original freestanding single-threaded guest KERNEL services; not a host syscall API. */
#include <stdint.h>
#include <stddef.h>

#define W16_MAX_REGIONS 64u
#define W16_MAX_LOCALS 96u
#define W16_MAX_MODULES 24u
#define W16_MAX_INSTANCES 32u
#define W16_MAX_TASKS 16u
#define W16_MAX_HOOKS 64u
#define W16_MAX_ARGS 12u
#define W16_NAME_MAX 31u
#define W16_SEG_BYTES 65536u
#define W16_GMEM_MOVEABLE 0x0002u
#define W16_GMEM_ZEROINIT 0x0040u
#define W16_GMEM_MODIFY 0x0080u
#define W16_GMEM_DISCARDABLE 0x0100u
#define W16_GMEM_DISCARDED 0x4000u
#define W16_SEG_READ 1u
#define W16_SEG_WRITE 2u
#define W16_SEG_EXEC 4u

typedef uint16_t w16_handle;
typedef uint32_t w16_far;
static inline w16_far w16_ptr(uint16_t s, uint16_t o) {return ((uint32_t)s << 16) | o;}
static inline uint16_t w16_sel(w16_far p) {return (uint16_t)(p >> 16);}
static inline uint16_t w16_off(w16_far p) {return (uint16_t)p;}

typedef enum {
    W16_OK=0, W16_E_ARGUMENT, W16_E_HANDLE, W16_E_SELECTOR, W16_E_BOUNDS,
    W16_E_ACCESS, W16_E_NOMEM, W16_E_TABLE, W16_E_IDS, W16_E_LOCKED,
    W16_E_NOT_LOCKED, W16_E_LOCK_LIMIT, W16_E_DISCARDED, W16_E_FLAGS,
    W16_E_STRING, W16_E_DUPLICATE, W16_E_NOT_FOUND, W16_E_UNSUPPORTED,
    W16_E_FRAME, W16_E_RETURN, W16_E_BUSY
} w16_err;
typedef enum { W16_RET_VOID=0, W16_RET_WORD, W16_RET_DWORD, W16_RET_FAR } w16_ret;
typedef enum { W16_ARG_WORD=1, W16_ARG_DWORD, W16_ARG_FAR } w16_arg;
typedef struct { uint16_t ax,dx,ss,sp,cs,ip,ds; } w16_regs;
/* Definitions needed to statically allocate the VM. Treat fields as opaque outside tests. */
typedef struct {
    uint8_t *base; uint32_t size,start,local_bump,local_end;
    uint16_t sel,handle,flags; uint8_t perm,kind,locks,heap;
} w16_region;
typedef struct { uint16_t sel,handle,off,size,flags; uint8_t locks; } w16_local;
typedef struct { uint16_t id; char name[W16_NAME_MAX+1]; } w16_module;
typedef struct { uint16_t id,module,ds; } w16_instance;
typedef struct { uint16_t id,instance,mode; w16_err err; } w16_task;
struct w16_vm;
typedef struct {
    uint16_t module,ordinal; const char *name; uint8_t argc;
    w16_arg type[W16_MAX_ARGS]; uint32_t value[W16_MAX_ARGS]; uint16_t ds;
} w16_call;
/* Only trusted native adapters can be installed. A non-OK return traps without
 * committing registers. Validate all spans before performing irreversible work. */
typedef w16_err (*w16_proc)(void *,struct w16_vm *,const w16_call *,uint32_t *);
typedef struct {
    uint16_t module,ordinal; char name[W16_NAME_MAX+1]; w16_ret ret;
    uint8_t argc; w16_arg type[W16_MAX_ARGS]; w16_proc proc; void *cookie;
} w16_hook;
typedef struct w16_vm {
    uint8_t *arena; uint32_t arena_size,version,next_sel,next_obj;
    uint16_t current,kernel,busy_ss,busy_cs,busy_ds; uint8_t busy;
    w16_err boot_err; uint8_t used_selector_index[1024];
    w16_region seg[W16_MAX_REGIONS]; w16_local local[W16_MAX_LOCALS];
    w16_module modules[W16_MAX_MODULES]; w16_instance instances[W16_MAX_INSTANCES];
    w16_task tasks[W16_MAX_TASKS]; w16_hook hooks[W16_MAX_HOOKS];
} w16_vm;

w16_err w16_init(w16_vm *,uint8_t *arena,uint32_t bytes);
w16_err w16_last_error(const w16_vm *);
const char *w16_error_name(w16_err);
uint16_t w16_seg_bind(w16_vm *,uint8_t *storage,uint32_t bytes,uint8_t perm);
w16_err w16_seg_bind_at(w16_vm *,uint16_t selector,uint8_t *storage,uint32_t bytes,uint8_t perm);
uint8_t *w16_mem_map(w16_vm *,w16_far,uint32_t bytes,uint8_t perm); /* native CPU/NE adapter only */
w16_err w16_seg_unbind(w16_vm *,uint16_t);
w16_err w16_mem_check(w16_vm *,w16_far,uint32_t bytes,uint8_t perm);
w16_err w16_mem_read(w16_vm *,w16_far,void *out,uint32_t bytes);
w16_err w16_mem_write(w16_vm *,w16_far,const void *in,uint32_t bytes);
w16_err w16_mem_fetch(w16_vm *,w16_far,void *out,uint32_t bytes);

w16_handle w16_global_alloc(w16_vm *,uint16_t flags,uint32_t bytes);
w16_handle w16_global_realloc(w16_vm *,w16_handle,uint32_t bytes,uint16_t flags);
w16_far w16_global_lock(w16_vm *,w16_handle);
uint16_t w16_global_unlock(w16_vm *,w16_handle);
w16_handle w16_global_free(w16_vm *,w16_handle);
uint32_t w16_global_size(w16_vm *,w16_handle);
uint16_t w16_global_flags(w16_vm *,w16_handle);
uint32_t w16_global_handle(w16_vm *,uint16_t selector);

w16_err w16_local_attach(w16_vm *,uint16_t ds,uint32_t first,uint32_t end_exclusive);
w16_handle w16_local_alloc(w16_vm *,uint16_t ds,uint16_t flags,uint16_t bytes);
uint16_t w16_local_lock(w16_vm *,uint16_t ds,w16_handle);
uint16_t w16_local_unlock(w16_vm *,uint16_t ds,w16_handle);
w16_handle w16_local_free(w16_vm *,uint16_t ds,w16_handle);
uint16_t w16_local_size(w16_vm *,uint16_t ds,w16_handle);
w16_handle w16_local_handle(w16_vm *,uint16_t ds,uint16_t offset);

w16_handle w16_module_add(w16_vm *,const char *name);
w16_handle w16_module_find(w16_vm *,const char *name);
w16_err w16_module_drop(w16_vm *,w16_handle);
w16_handle w16_instance_add(w16_vm *,w16_handle module,uint16_t ds);
w16_err w16_instance_drop(w16_vm *,w16_handle);
w16_handle w16_task_add(w16_vm *,w16_handle instance);
w16_err w16_task_switch(w16_vm *,w16_handle);
w16_err w16_task_drop(w16_vm *,w16_handle);
w16_handle w16_current_task(w16_vm *);
w16_handle w16_current_module(w16_vm *);
uint16_t w16_set_error_mode(w16_vm *,uint16_t);
uint32_t w16_version(w16_vm *);
uint16_t w16_lstrlen(w16_vm *,w16_far);
w16_far w16_lstrcpy(w16_vm *,w16_far dst,w16_far src);
w16_err w16_hook_add(w16_vm *,w16_handle module,const char *name,uint16_t ordinal,
                      w16_ret,const w16_arg *args,uint8_t argc,w16_proc,void *cookie);
/* Install a known USER/GDI/KERNEL-file signature with a native implementation. */
w16_err w16_hook_known(w16_vm *,w16_handle module,uint16_t ordinal,w16_proc,void *cookie);
/* For NE imports: resolve by name (ordinal=0) or ordinal (name=NULL). Never synthesize a target. */
w16_err w16_export_resolve(w16_vm *,w16_handle module,const char *name,uint16_t ordinal,uint16_t *resolved);
w16_err w16_hook_remove(w16_vm *,w16_handle module,uint16_t ordinal);
w16_err w16_dispatch_name(w16_vm *,w16_regs *,w16_handle module,const char *name);
w16_err w16_dispatch_ord(w16_vm *,w16_regs *,w16_handle module,uint16_t ordinal);
#endif
