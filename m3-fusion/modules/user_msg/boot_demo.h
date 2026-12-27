#ifndef UM_BOOT_DEMO_H
#define UM_BOOT_DEMO_H
#include "launcher.h"
#define UM_DEMO_W 18u
#define UM_DEMO_H 12u
/* Called after boot and mounting a read-only launcher volume containing APPS/MSGDEMO.EXE.
   Snapshot must hold exactly 18x12 native RGB pixels; not a guest DC. */
int um_boot_demo(const launch_fs *,uint32_t snapshot[UM_DEMO_W*UM_DEMO_H],void (*log)(const char *));
#endif
