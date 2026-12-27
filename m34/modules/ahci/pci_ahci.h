#ifndef DESK_PCI_AHCI_H
#define DESK_PCI_AHCI_H
#include "ahci.h"
/* The base in ACPI MCFG always corresponds to bus 0, even for first_bus != 0. */
struct ah_ecam { uint64_t base; uint16_t segment; uint8_t first_bus,last_bus; };
struct ah_pci { uint64_t bar5; uint16_t segment,vendor,device;
    uint8_t bus,slot,function,enabled; };
enum ah_result ah_mcfg(const void *table,size_t bytes,struct ah_ecam *out,
                       size_t cap,size_t *num);
/* cfg32 returns 0 if a read completed; return UINT32_MAX as value for an
   absent function. Callback must safely handle absent BDFs and mapping limits.
   'visit' nonzero stops normally. Read-only config scan; does not assign BARs
   or enable bus mastering. 'enabled' means both mem/io decode and master
   bits relevant here (PCI COMMAND.MEM and COMMAND.BME) are set. */
typedef int (*ah_cfg32)(void *,uint64_t address,uint32_t *);
typedef int (*ah_pci_visit)(void *,const struct ah_pci *);
enum ah_result ah_pci_scan(const struct ah_ecam *,ah_cfg32,ah_pci_visit,void *ctx);
#endif
