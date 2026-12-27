#ifndef INHDESK_ISO9660_H
#define INHDESK_ISO9660_H
/* Clean-room read-only ISO 9660 / ECMA-119 primary-tree reader. */
#include <stddef.h>
#include <stdint.h>

#define ISO_BLOCK 2048u
#define ISO_PATH_MAX 255u
#define ISO_NAME_MAX 31u
#define ISO_DEPTH_MAX 16u
#define ISO_DIR_BLOCK_MAX 256u
#define ISO_DESCRIPTOR_MAX 64u

typedef enum {
    ISO_OK = 0, ISO_ARGUMENT, ISO_IO, ISO_FORMAT, ISO_UNSUPPORTED,
    ISO_RANGE, ISO_NOT_FOUND, ISO_NOT_DIRECTORY, ISO_IS_DIRECTORY,
    ISO_AMBIGUOUS, ISO_LIMIT, ISO_STOP
} iso_status;

/* Copy exactly one logical block to out; return zero on success. */
typedef int (*iso_sector_reader)(void *ctx, uint32_t lba, uint8_t out[ISO_BLOCK]);
typedef struct {
    uint32_t lba, size;
    uint8_t directory, hidden;
} iso_node;
typedef struct {
    iso_sector_reader reader;
    void *ctx;
    uint32_t blocks, first_data_lba;
    iso_node root;
    uint8_t live;
    uint8_t block[ISO_BLOCK], continuation[ISO_BLOCK];
} iso_fs;
typedef struct {
    iso_node node;
    char name[ISO_NAME_MAX + 1];  /* uppercase primary name; no ;N */
    uint16_t version;             /* zero for a directory; else 1..32767 */
} iso_entry;
/* Nonzero visitor return stops listing (ISO_STOP). Borrowed entry. */
typedef int (*iso_visitor)(void *ctx, const iso_entry *entry);

/* Caller owns fs. No malloc, recursion, writable media or hidden block I/O.
   One active operation per fs; callback/media must remain stable and cannot
   re-enter the same fs. Do not copy/mutate handles or use across remounts. */
iso_status iso_mount(iso_fs *fs, iso_sector_reader reader, void *ctx, uint32_t blocks);
iso_status iso_lookup(iso_fs *fs, const char *path, iso_node *out);
iso_status iso_list(iso_fs *fs, const char *path, iso_visitor visit, void *ctx);
/* Short successful read at EOF; offset > EOF is ISO_RANGE. Prefix and *actual
   remain available after ISO_IO. Disjoint fs/node/buffer/actual required. */
iso_status iso_read(iso_fs *fs, const iso_node *file, uint32_t offset,
                    void *dst, size_t capacity, size_t *actual);
const char *iso_status_name(iso_status status);
#endif
