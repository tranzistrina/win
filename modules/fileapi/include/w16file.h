#ifndef W16_FILE_H
#define W16_FILE_H
/* Original Win16 compatibility layer for the synthetic guest FAT volume.
 * Native storage belongs to the caller. No host paths/syscalls. */
#include "win16.h"
#include "w31fat.h"

#define W16F_HANDLES 32u
#define W16F_PATH_MAX (W31F_DEPTH*13u+4u)
#define W16F_HFILE_ERROR 0xffffu
#define W16F_SEEK_ERROR 0xffffffffu
#define W16F_MAX_TRANSFER 65534u

enum {
    W16F_ORD_CLOSE=81, W16F_ORD_READ=82, W16F_ORD_CREATE=83,
    W16F_ORD_SEEK=84, W16F_ORD_OPEN=85, W16F_ORD_WRITE=86
};
enum {
    W16F_OF_READ=0, W16F_OF_WRITE=1, W16F_OF_READWRITE=2,
    W16F_OF_SHARE_COMPAT=0, W16F_OF_SHARE_EXCLUSIVE=0x10,
    W16F_OF_SHARE_DENY_WRITE=0x20, W16F_OF_SHARE_DENY_READ=0x30,
    W16F_OF_SHARE_DENY_NONE=0x40
};

typedef struct {
    uint16_t id, owner;
    uint8_t access, deny;
    uint32_t pos;
    char path[W16F_PATH_MAX];
} w16f_handle;
typedef struct {
    w16_vm *vm;
    w31f_volume *volume;
    uint8_t *staging;
    uint32_t capacity,next;
    uint16_t kernel;
    uint8_t installed;
    w16f_handle handles[W16F_HANDLES];
} w16_file_state;

/* State must be initially zero, and this/state/volume/staging must be stable
 * for its lifetime, all disjoint from guest-mapped storage and each other.
 * One serialized state and sole mutable path namespace for the FAT volume.
 * Capacity bounds read staging and every new writable whole-file image. */
w16_err w16_file_attach(w16_file_state *,w16_vm *,w31f_volume *,
                        uint8_t *staging,uint32_t capacity);
/* Call on task teardown. Task 0 is the bootstrap context. No delayed writes. */
void w16_file_close_task(w16_file_state *,uint16_t owner);
/* Removes installed hooks and invalidates every handle. No delayed writes. */
w16_err w16_file_detach(w16_file_state *);
#endif
