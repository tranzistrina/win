#ifndef M3_SATA_H
#define M3_SATA_H
#include "efi.h"
#include "launcher.h"
int m3_sata_prepare(system_table *);
unsigned m3_sata_prepare_stage(void);
void m3_sata_dump_status(void);
uint64_t m3_sata_bar(void),m3_sata_bar_span(void),m3_sata_cfg(void),m3_sata_dma(void),m3_sata_dma_span(void);
int m3_sata_mount(void),m3_sata_source(launch_fs *),m3_sata_close(void);
#ifdef M4_SATA_IDENTIFY_PORT
int m4_sata_read_only_probe(void);
#endif
#endif
