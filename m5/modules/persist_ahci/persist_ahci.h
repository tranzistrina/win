#ifndef INHDESK_PAH_H
#define INHDESK_PAH_H
#include "persist.h"
/* Private types match the original driver layout but exports only checked
   persistent-device API. Distinct type/symbol names permit linking alongside the immutable CD driver. */
#include "ahci_private.h"
typedef struct {
    void *cfgctx;
    uint32_t (*cfg32)(void *,uint32_t);
    /* Caller supplies trusted platform proof, dedicated HBA ownership and
       explicit RW policy for this one BDF + port. Caller maps PCI BAR and
       enables MEM/BME only on that verified virtual controller. */
    unsigned qemu_virtual,dedicated,allow_write,expected_port;
} pah_policy;
typedef struct {
    struct pah_hba h;struct pah_port port;pah_policy policy;
    unsigned actual_port,live,blocked,writes,flushes;
    uint8_t id[16];
} pah_session;
enum pah_result { PAH_OK,PAH_ARGUMENT,PAH_READ_ONLY,PAH_POLICY,PAH_HW,PAH_IDENTITY,PAH_MARKER };
enum pah_result pah_open(pah_session*,const pah_policy*,const struct pah_ops*,unsigned actual_port,
    struct pah_dma*,uint64_t bus,size_t extent,const uint8_t id[16],persist_device*);
enum pah_result pah_close(pah_session*);
#endif
