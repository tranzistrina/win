#ifndef INH_XHCI_BOOT_H
#define INH_XHCI_BOOT_H
#include "usb_boot.h"
/* Dedicated, DMA-coherent xHCI controller: one direct FS/LS/HS boot HID at once.
   This takes exclusive ownership and resets the controller. Never attach it to the
   controller of a boot/system disk. No UEFI protocol used by this driver.
   Memory must remain device-accessible until xh_stop reports success. */
#define XH_RING 32u
typedef struct { volatile uint32_t d[4]; } xh_trb;
typedef struct {
 _Alignas(4096) volatile uint64_t dcbaa[256];
 _Alignas(64) volatile uint64_t erst[2];
 _Alignas(512) xh_trb cmds[XH_RING],events[XH_RING],ep0[XH_RING],intr[XH_RING];
 _Alignas(64) volatile uint32_t out_ctx[32*16],in_ctx[33*16];
 _Alignas(1024) volatile uint8_t ctrl[1024];
 _Alignas(64) volatile uint8_t report[64];
} xh_dma;
typedef struct {
 void *ctx;size_t span;
 uint32_t (*read32)(void *,size_t offset);
 void (*write32)(void *,size_t offset,uint32_t);
 uint64_t (*ms)(void *);
 void (*barrier)(void *); /* full device/store/load + compiler barrier */
 void (*trace)(void *,const char *,uint32_t); /* optional */
} xh_bus;
typedef enum { XH_OK=0, XH_IDLE, XH_BACKPRESSURE, XH_BAD_PACKET, XH_DISCONNECTED,
               XH_BAD_ARG, XH_UNSUPPORTED, XH_TIMEOUT, XH_HARDWARE, XH_PROTOCOL } xh_result;
typedef struct { unsigned pos,cycle; } xh_ring_state;
typedef struct {
 xh_bus bus;xh_dma* dma;uint64_t pa,wait_ptr;
 uint32_t op,db,ir;unsigned er,ec,port,slot,ep_id,ctxwords,speed;
 xh_ring_state c,zero,epi;
 hid_pipe pipe;
 uint8_t last_cc,stage;
 bool started,ready,pending,held,detached;
 size_t actual;
 uint8_t saved[64];
} xh_host;
/* dma_pa is the contiguous device address (not necessarily CPU VA). port is
   one-based; 0 selects first connected root port. Speed must be USB2. */
xh_result xh_start(xh_host*,const xh_bus*,xh_dma*,uint64_t dma_pa,unsigned port,unsigned want);
/* Nonblocking, one report at a time; retries HID_FULL without replay or overwrite. */
xh_result xh_poll(xh_host*,hid_state*);
xh_result xh_stop(xh_host*);
#endif
