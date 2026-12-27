#ifndef M4_BOOTDISK_H
#define M4_BOOTDISK_H
#include "efi.h"
#include "launcher.h"
int m4_bootdisk_prepare(system_table *,handle device); /* read-only before EBS */
int m4_bootdisk_mount(void); /* bounded immutable FAT prefetch, no EFI calls */
int m4_bootdisk_source(launch_fs *);
int m4_bootdisk_close(void);
unsigned m4_bootdisk_stage(void);
#endif
