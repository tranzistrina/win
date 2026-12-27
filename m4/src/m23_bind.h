#ifndef M23_BIND_H
#define M23_BIND_H
#include "efi.h"
#include <stdint.h>
/* Pre-EBS: identifies only a dedicated QEMU xHCI. No MMIO writes or USB reset. */
int m23_prepare(system_table*);
unsigned m23_prepare_stage(void);
void m23_dump_status(void);
uint64_t m23_bar(void),m23_bar_span(void),m23_cfg(void);
#endif
