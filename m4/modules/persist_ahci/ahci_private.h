#ifndef PERSIST_AHCI_PRIVATE_H
#define PERSIST_AHCI_PRIVATE_H
/* Freestanding, little-endian AHCI reads. No exposed command passthrough. */
#include <stddef.h>
#include <stdint.h>

enum pah_hba_result { PAH_HBA_OK, PAH_HBA_BAD_ARG, PAH_HBA_BAD_HW, PAH_HBA_UNSUPPORTED, PAH_HBA_NO_DEVICE,
    PAH_HBA_BUSY, PAH_HBA_TIMEOUT, PAH_HBA_DEVICE_ERROR, PAH_HBA_RANGE, PAH_HBA_DMA_ERROR, PAH_HBA_POISONED };
enum pah_kind { PAH_HBA_NONE, PAH_HBA_DISK, PAH_HBA_CD };
enum pah_dir { PAH_HBA_TO_DEVICE, PAH_HBA_FROM_DEVICE, PAH_HBA_BIDIRECTIONAL };
struct pah_ops {
    void *ctx;
    uint32_t (*read32)(void *,uint32_t off);
    void (*write32)(void *,uint32_t off,uint32_t value);
    /* Synchronize this exact ownership range of a DMA allocation. May be no-ops
       ONLY on coherent systems. 'dir' is always relative to the device.
       barrier() is a full system DMA/MMIO barrier; relax() must return. */
    void (*for_device)(void *,void *,size_t,enum pah_dir);
    void (*for_cpu)(void *,void *,size_t,enum pah_dir);
    void (*barrier)(void *);
    void (*relax)(void *);
    uint32_t mmio_extent, poll_budget;
};
struct pah_hba { struct pah_ops io; uint32_t cap, pi, version; };
struct pah_dma {
    _Alignas(1024) unsigned char cl[1024];
    _Alignas(256) unsigned char fis[256];
    _Alignas(128) unsigned char table[256];
    _Alignas(128) unsigned char data[4096];
};
struct pah_port {
    const struct pah_hba *h; struct pah_dma *dma; uint64_t bus_addr;
    uint64_t sectors; uint32_t p, sector_bytes; enum pah_kind kind;
    uint8_t owns,poison,ready;
};
#endif
