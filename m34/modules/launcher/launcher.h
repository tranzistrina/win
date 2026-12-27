#ifndef INH_LAUNCHER_H
#define INH_LAUNCHER_H
#include "app.h"
#include "w31fat.h"

#define LAUNCH_PATH_MAX 127u
#define LAUNCH_DIRECTORY 1u
typedef enum {
    LAUNCH_OK=0, LAUNCH_E_ARGUMENT, LAUNCH_E_STATE, LAUNCH_E_PATH,
    LAUNCH_E_IO, LAUNCH_E_NOTFOUND, LAUNCH_E_SIZE, LAUNCH_E_FORMAT
} launch_status;
typedef struct { char name[13]; uint32_t size; uint8_t flags; } launch_entry;
typedef void (*launch_visit)(void *,const launch_entry *);
typedef struct {
    void *ctx;
    launch_status (*stat)(void *,const char *,launch_entry *);
    launch_status (*read)(void *,const char *,uint32_t,void *,size_t,size_t *);
    launch_status (*list)(void *,const char *,launch_visit,void *);
} launch_fs;
typedef struct {
    app_process *process;
    launch_fs fs;
    uint8_t *image;
    size_t capacity,loaded;
    uint8_t busy,active;
    app_status app_error;
    char path[LAUNCH_PATH_MAX+1u];
} launch_context;

/* Caller-owned disjoint process, executable buffer, context and filesystem.
   Serialize access and keep the mounted filesystem alive during use.
   Names are conservative DOS 8.3 ASCII. '/' is the only canonical separator. */
launch_status launch_init(launch_context *,app_process *,const launch_fs *,void *,size_t);
/* Lists direct child directories and .EXE files; tells how many fit, and total.
   Listing a directory is not executable authorization; no mutation/callback. */
launch_status launch_list(launch_context *,const char *,launch_entry *,size_t,size_t *,size_t *);
launch_status launch_open(launch_context *,const char *,const app_services *);
app_status launch_step(launch_context *,uint32_t,uint32_t *);
launch_status launch_close(launch_context *);
launch_fs launch_fat_source(w31f_volume *);
const char *launch_status_name(launch_status);
#endif
