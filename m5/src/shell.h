#ifndef INH_M3_SHELL_H
#define INH_M3_SHELL_H
#include "launcher.h"
#include "hid.h"
#include "persist.h"
#define M3_W 640u
#define M3_H 480u
/* Presentation + input implemented by platform, never USB-specific in shell. */
void m3_present(const uint32_t *rgb,unsigned width,unsigned height);
int m3_poll_input(hid_event *); /* +1 event, 0 idle, -1 disconnected/error */
void m3_idle(void);
void m3_wait_begin(bool guest);
uint32_t m5_ticks_ms(void);
void m2_log(const char *);
/* One application lifetime at a time; selector is actual launch_list result.
   NULL source selects private volatile FAT. External source is read-only
   from shell; guest file I/O always uses the private scratch FAT. */
/* Optional separately selected persistent storage; executable source remains
   read-only. NULL device and legacy internal examples remain volatile. */
int m4_desktop_run_with_storage(const launch_fs *,const char *root,const persist_device *);
int m3_desktop_run_with_source(const launch_fs *,const char *root);
int m3_desktop_run(void);
unsigned m3_shell_stage(void);
#endif
