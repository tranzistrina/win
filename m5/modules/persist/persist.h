#ifndef INHDESK_PERSIST_H
#define INHDESK_PERSIST_H
/* Original crash-consistent, two-bank snapshot store for a dedicated image.
   No format, partition, discovery, discard or raw guest write operation. */
#include <stddef.h>
#include <stdint.h>
#define PERSIST_SECTOR 512u
#define PERSIST_ID_BYTES 16u
#define PERSIST_MAX_PAYLOAD_SECTORS 4096u
#define PERSIST_M3_DISK_SECTORS 2048u
#define PERSIST_M3_FAT_SECTORS 256u
typedef enum {
    PERSIST_OK=0, PERSIST_ARGUMENT, PERSIST_READ_ONLY, PERSIST_IDENTITY,
    PERSIST_GEOMETRY, PERSIST_CORRUPT, PERSIST_IO, PERSIST_STATE, PERSIST_LIMIT,
    PERSIST_AMBIGUOUS
} persist_status;
typedef struct {
    void *ctx;
    uint64_t sectors; /* trusted physical or virtual namespace, NOT media header */
    int (*read)(void *ctx,uint64_t lba,uint8_t out[PERSIST_SECTOR]);
    int (*write)(void *ctx,uint64_t lba,const uint8_t in[PERSIST_SECTOR]);
    int (*flush)(void *ctx);  /* zero only when all earlier writes are durable */
} persist_device;
typedef struct {
    persist_device dev;
    uint8_t id[PERSIST_ID_BYTES];
    uint32_t payload_sectors, total_sectors, active_crc;
    uint64_t generation;
    unsigned active_bank, live, blocked;
    uint8_t block[PERSIST_SECTOR];
} persist_store;
/* Require explicit nonzero 128-bit ID from the trusted disk provisioning record,
   exact physical disk size, exact payload geometry and durable write callbacks.
   Never formats nor writes while opening. The caller selected the disk, must
   hold exclusive access, guarantee stable media and accurately implement flush. */
persist_status persist_open(persist_store *,const persist_device *,
                            const uint8_t expected_id[PERSIST_ID_BYTES],
                            uint32_t disk_sectors,uint32_t payload_sectors);
/* Read-only recovery path: same explicit identity and complete-bank checks.
   This handle can load but never commit, even if callbacks are supplied. */
persist_status persist_open_readonly(persist_store *,const persist_device *,
                            const uint8_t expected_id[PERSIST_ID_BYTES],
                            uint32_t disk_sectors,uint32_t payload_sectors);
/* Read exact whole snapshot. Discard output entirely on any nonzero result. */
persist_status persist_load(persist_store *,void *dst,size_t bytes);
/* Commit complete snapshot after validating it at the filesystem layer.
   On an I/O/identity failure, assume uncertain completion and do not retry on
   this store instance: reopen it on stable media. No writes on argument error.
   Uses copy-on-write inactive bank, three ordered flush barriers. */
persist_status persist_commit(persist_store *,const void *src,size_t bytes);
const char *persist_status_name(persist_status);
#endif
