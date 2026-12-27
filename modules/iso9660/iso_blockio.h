#ifndef INHDESK_ISO_BLOCKIO_H
#define INHDESK_ISO_BLOCKIO_H
/* Optional UEFI Block I/O adapter, 64-bit AArch64 ABI, before ExitBootServices.
   Do not use handle enumeration here to guess the user's chosen disk. */
#include "iso9660.h"
typedef struct {
    uint32_t media_id;
    uint8_t removable, present, logical_partition, read_only, write_caching;
    uint32_t block_size, io_align;
    uint64_t last_block;
} iso_efi_media;
typedef struct iso_efi_blockio iso_efi_blockio;
struct iso_efi_blockio {
    uint64_t revision;
    iso_efi_media *media;
    void (*reset_slot)(void);
    uint64_t (*read_blocks)(iso_efi_blockio *, uint32_t, uint64_t, size_t, void *);
    /* Only the ABI prefix is used. WriteBlocks and FlushBlocks are not accessible. */
};
typedef struct {
    iso_efi_blockio *protocol;
    uint32_t media_id, block_size, io_align, sectors;
    uint64_t last_block;
    uint8_t *aligned;
    uint8_t scratch[4096+4095];
} iso_efi_reader;
/* Only present, physically-read-only, whole-media handles are admitted. */
iso_status iso_efi_bind(iso_efi_reader *, iso_efi_blockio *);
int iso_efi_sector(void *, uint32_t iso_lba, uint8_t out[ISO_BLOCK]);
#endif
