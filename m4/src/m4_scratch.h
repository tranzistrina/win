#ifndef M4_SCRATCH_H
#define M4_SCRATCH_H
/* Desktop's private working FAT, not a mount of a host OS volume. */
#include "persist.h"
#include "w31fat_ram.h"
#include <stdbool.h>
#define M4_SCRATCH_BYTES (PERSIST_M3_FAT_SECTORS*PERSIST_SECTOR)
extern const uint8_t m4_designated_disk_id[PERSIST_ID_BYTES];
typedef enum {
    M4_RAM_ONLY=0, M4_READ_ONLY, M4_PERSISTENT, M4_SAVE_FAILED
} m4_storage_mode;
typedef enum {
    M4_FINISH_ROLLBACK=0, M4_FINISH_UNCHANGED, M4_FINISH_RAM,
    M4_FINISH_SAVED, M4_FINISH_UNSAVED, M4_FINISH_BROKEN
} m4_finish;
typedef struct {
    persist_store store;
    m4_storage_mode mode;
    persist_status reason;
    uint8_t snapshot[M4_SCRATCH_BYTES];
    uint8_t *image;
    w31f_volume *volume;
    struct w31f_ram *ram;
    bool running;
} m4_scratch;
/* Optional provider must be the explicitly selected disposable storage device.
   Wrong/unmarked/invalid media falls back to fresh nonpersistent RAM. A valid
   readonly snapshot is loaded but guest changes never touch that device. */
bool m4_scratch_open(m4_scratch *,const persist_device *,uint8_t image[M4_SCRATCH_BYTES],w31f_volume *,struct w31f_ram *);
/* Exactly one application transaction at a time; save complete prelaunch FAT. */
bool m4_scratch_begin(m4_scratch *);
/* Call only after app unload + all file services detached. Abnormal stop restores
   prelaunch RAM (no physical writes). Normal completion checks FAT and commits
   only if changed; commit failure leaves RAM accessible, disables further writes. */
m4_finish m4_scratch_finish(m4_scratch *,bool normal);
bool m4_scratch_fixture_log(const m4_scratch *);
bool m4_scratch_fixture_notes(const m4_scratch *);
const char *m4_scratch_label(const m4_scratch *);
#endif
