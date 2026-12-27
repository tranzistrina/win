#ifndef DESK_AHCI_H
#define DESK_AHCI_H
/* Freestanding, little-endian AHCI reads. No exposed command passthrough. */
#include <stddef.h>
#include <stdint.h>

enum ah_result { AH_OK, AH_BAD_ARG, AH_BAD_HW, AH_UNSUPPORTED, AH_NO_DEVICE,
    AH_BUSY, AH_TIMEOUT, AH_DEVICE_ERROR, AH_RANGE, AH_DMA_ERROR, AH_POISONED };
enum ah_kind { AH_NONE, AH_DISK, AH_CD };
enum ah_dir { AH_TO_DEVICE, AH_FROM_DEVICE, AH_BIDIRECTIONAL };
struct ah_ops {
    void *ctx;
    uint32_t (*read32)(void *,uint32_t off);
    void (*write32)(void *,uint32_t off,uint32_t value);
    /* Synchronize this exact ownership range of a DMA allocation. May be no-ops
       ONLY on coherent systems. 'dir' is always relative to the device.
       barrier() is a full system DMA/MMIO barrier; relax() must return. */
    void (*for_device)(void *,void *,size_t,enum ah_dir);
    void (*for_cpu)(void *,void *,size_t,enum ah_dir);
    void (*barrier)(void *);
    void (*relax)(void *);
    uint32_t mmio_extent, poll_budget;
};
struct ah_hba { struct ah_ops io; uint32_t cap, pi, version; };
struct ah_dma {
    _Alignas(1024) unsigned char cl[1024];
    _Alignas(256) unsigned char fis[256];
    _Alignas(128) unsigned char table[256];
    _Alignas(128) unsigned char data[4096];
};
struct ah_port {
    const struct ah_hba *h; struct ah_dma *dma; uint64_t bus_addr;
    uint64_t sectors; uint32_t p, sector_bytes; enum ah_kind kind;
    uint8_t owns,poison,ready;
};
enum ah_result ah_init(struct ah_hba *,const struct ah_ops *);
int ah_port_present(const struct ah_hba *,unsigned port);
enum ah_kind ah_port_kind(const struct ah_hba *,unsigned port);
/* Caller initializes port to all zero; objects remain stationary & private.
   Exclusive controller ownership (e.g. after ExitBootServices) is REQUIRED. */
enum ah_result ah_open(struct ah_port *,const struct ah_hba *,unsigned port,
                       struct ah_dma *,uint64_t dma_bus,size_t dma_extent);
enum ah_result ah_identify(struct ah_port *);
enum ah_result ah_read_disk(struct ah_port *,uint64_t lba,uint32_t count,
                            void *out,size_t out_bytes);
enum ah_result ah_read_cd(struct ah_port *,uint64_t lba,uint32_t count,
                          void *out,size_t out_bytes);
/* A clean close stops both engines. On any non-OK result, do NOT release DMA
   memory until the platform has safely disabled/recovered the hardware. */
enum ah_result ah_close(struct ah_port *);
const char *ah_str(enum ah_result);
#endif
