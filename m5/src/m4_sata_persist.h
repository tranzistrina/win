#ifndef M4_SATA_PERSIST_H
#define M4_SATA_PERSIST_H
#include "efi.h"
#include "persist.h"
/* Explicit test configuration only; default returns 0 (unavailable, no write). */
int m4_sata_persist_prepare(system_table *);
unsigned m4_sata_persist_stage(void);
uint64_t m4_sata_persist_bar(void),m4_sata_persist_bar_span(void),m4_sata_persist_cfg(void),m4_sata_persist_dma(void),m4_sata_persist_dma_span(void);
int m4_sata_persist_device(persist_device *out),m4_sata_persist_close(void);
#endif
