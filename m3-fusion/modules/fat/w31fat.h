#ifndef W31_FAT_H
#define W31_FAT_H
/* Original freestanding FAT12/16 block-volume library. No OS/allocator required. */
#include <stdint.h>
#include <stddef.h>

#define W31F_SECTOR 512u
#define W31F_SUPERFLOPPY (-1)
#define W31F_DEPTH 24
#define W31F_ATTR_RDONLY 0x01u
#define W31F_ATTR_DIR    0x10u
#define W31F_ATTR_ARCHIVE 0x20u

enum w31f_err {
    W31F_OK=0, W31F_EINVAL, W31F_EIO, W31F_EFORMAT, W31F_EUNSUPPORTED,
    W31F_ECORRUPT, W31F_ENOENT, W31F_EEXIST, W31F_EROFS, W31F_ENOSPC,
    W31F_ENOTDIR, W31F_EISDIR, W31F_ENOTEMPTY, W31F_EDEPTH, W31F_ELFN
};
/* Exactly one 512-byte logical sector per call. Zero = success. Ordered writes.
 * Optional sync must durably complete earlier writes before later publication.
 * If sync is NULL, write itself must provide the required durability. */
typedef struct {
    void *ctx;
    uint64_t sectors;
    int (*read)(void *ctx,uint64_t lba,uint8_t out[W31F_SECTOR]);
    int (*write)(void *ctx,uint64_t lba,const uint8_t in[W31F_SECTOR]);
    int (*sync)(void *ctx);
    /* Packed local DOS date << 16 | time. Absent = 1980-01-01. */
    uint32_t (*timestamp)(void *ctx);
} w31f_dev;

typedef struct {
    char name[13]; /* rendered short (alias) name only */
    uint8_t attr;
    uint16_t cluster;
    uint32_t size;
    uint32_t modified; /* DOS date << 16 | time */
} w31f_entry;
typedef void (*w31f_visit)(void *ctx,const w31f_entry *entry);

/* Caller-owned storage; do not copy it, allocate one instance per serialized
 * volume (static storage recommended). Callbacks must not re-enter it. */
typedef struct {
    w31f_dev dev;
    uint64_t base;
    uint32_t total, fat_start, fat_secs, root_start, data_start, root_entries;
    uint32_t clusters, last, cache_sector;
    uint8_t spc, nfats, bits, mounted, blocked, cache_ok, media;
    uint8_t cache[512], io[512], io2[512], used[8192];
} w31f_volume;

/* Explicit primary MBR partition index 0..3, or W31F_SUPERFLOPPY. */
int w31f_mount(w31f_volume *v,const w31f_dev *dev,int partition);
/* Read-only consistency audit incl. FAT mirrors, exact chain lengths, ownership
 * and orphan allocation. Corrupt or dirty filesystems are never mutated. */
int w31f_check(w31f_volume *v);
int w31f_stat(w31f_volume *v,const char *path,w31f_entry *out);
int w31f_list(w31f_volume *v,const char *path,w31f_visit visit,void *ctx);
/* EOF is success, *read_count = 0. No partial data on metadata error; on a
 * device read failure, *read_count says exactly how many bytes were copied. */
int w31f_read(w31f_volume *v,const char *path,uint32_t offset,
              void *dst,size_t capacity,size_t *read_count);
enum w31f_put_mode { W31F_CREATE=0, W31F_REPLACE, W31F_UPSERT };
/* Whole-file copy-on-write; even replacement needs free clusters for all new
 * data. A second consistency check is not needed by the caller. */
int w31f_put(w31f_volume *v,const char *path,const void *data,uint32_t length,
             enum w31f_put_mode mode);
int w31f_mkdir(w31f_volume *v,const char *path);
int w31f_unlink(w31f_volume *v,const char *path);
int w31f_rmdir(w31f_volume *v,const char *path);
/* newname is a single 8.3 component in the same directory; no overwrite. */
int w31f_rename(w31f_volume *v,const char *path,const char *newname);
const char *w31f_strerror(int code);
#endif
