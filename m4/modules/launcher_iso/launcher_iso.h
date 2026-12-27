#ifndef INH_LAUNCHER_ISO_H
#define INH_LAUNCHER_ISO_H
#include "launcher.h"
#include "iso9660.h"
/* Defensive fixed-size directory snapshot to collapse ISO version aliases. */
#define LAUNCH_ISO_LIST_MAX 128u
typedef struct {
    iso_fs *volume;
    struct {launch_entry entry;uint16_t version;} items[LAUNCH_ISO_LIST_MAX];
    size_t n;
    uint8_t stopped,ambiguous;
} launch_iso;
launch_fs launch_iso_source(launch_iso *,iso_fs *);
#endif
