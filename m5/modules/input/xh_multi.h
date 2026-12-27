#ifndef INH_XH_MULTI_H
#define INH_XH_MULTI_H
#include "usb_boot.h"
#include "hid_report.h"
/* Dedicated, DMA-coherent virtual xHCI. Caller verifies exact controller ID,
   isolated device set and port mask before ownership. No USB disks or hub.
   Up to 2 direct boot HID devices on distinct root ports. */
#define XM_RING 32u
#define XM_DEVICES 4u
typedef struct {volatile uint32_t d[4];} xm_trb;
typedef struct{
 _Alignas(512) xm_trb ep0[XM_RING],intr[XM_RING],intr_alt[XM_RING];
 _Alignas(4096) volatile uint32_t out_ctx[32*16];
 _Alignas(1024) volatile uint8_t ctrl[1024];
 _Alignas(64) volatile uint8_t report[64],report_alt[64];
} xm_slot_dma;
typedef struct{
 _Alignas(4096) volatile uint64_t dcbaa[256];
 _Alignas(64) volatile uint64_t erst[2];
 _Alignas(512) xm_trb cmds[XM_RING],events[XM_RING];
 _Alignas(4096) volatile uint32_t in_ctx[33*16];
 xm_slot_dma slots[XM_DEVICES];
} xm_dma;
typedef struct{
 void*ctx;size_t span;
 uint32_t(*read32)(void*,size_t);
 void(*write32)(void*,size_t,uint32_t);
 uint64_t(*ms)(void*);
 void(*barrier)(void*);
 void(*trace)(void*,const char*,uint32_t);
} xm_bus;
typedef enum { XM_OK=0, XM_IDLE, XM_BACKPRESSURE, XM_BAD_PACKET, XM_DISCONNECTED,
               XM_BAD_ARG, XM_UNSUPPORTED, XM_TIMEOUT, XM_HARDWARE, XM_PROTOCOL } xm_result;
typedef struct {unsigned pos,cycle;} xm_ring;
typedef struct {uint8_t port,proto;uint16_t vid,pid;} xm_target;
typedef struct {
 hr_pipe pipe;hr_mouse layout;uint32_t parse;uint8_t raw[128];
 xm_ring ring;uint64_t wait_ptr;bool pending;
 uint32_t reports,result,down,up;uint8_t buttons,length,packet[64];
} xm_mouse_candidate;
typedef struct {
 xm_slot_dma *mem;unsigned slot,ep_id,speed,port;
 xm_ring zero,epi;hid_pipe pipe;uint64_t wait_ptr;
 bool pending,active,report_mouse;
 hr_mouse layout;unsigned candidate_count,selected_candidate;xm_mouse_candidate candidates[HR_PIPES];uint32_t desc_length,desc_parse,mouse_reports,mouse_result;
 uint8_t desc_sample[128],mouse_raw[64],mouse_length;
 uint16_t config_length;uint8_t config_flags,mouse_stage,config_sample[256];unsigned wanted;uint16_t vid,pid;
} xm_device;
typedef struct{
 xm_bus bus;xm_dma*dma;uint64_t pa;uint32_t op,db,ir;
 unsigned er,ec,ctxwords,ndev,held,held_path;
 unsigned full_w,full_h,left,top,zoom;
 uint64_t connected;
 xm_ring c;xm_device dev[XM_DEVICES];
 uint8_t last_cc,stage,saved[64];size_t actual;
 bool started,ready,fusion;unsigned fusion_seen;
} xm_host;
/* connected is the complete verified root-port bitmap, bit0 denotes port1.
   For an isolated controller with other verified builtin devices, their bits may
   be set even though not configured. Unknown/changed mask => no reset/start.
   Each selected direct USB device is verified by VID/PID before SET_CONFIGURATION. */
xm_result xm_start(xm_host*,const xm_bus*,xm_dma*,uint64_t pa,uint64_t connected,const xm_target*,unsigned count);
/* Exact Fusion built-ins 0e0f:0002 FS+HS hubs, 0003 FS mouse, 0006 FS keyboard; port mask 0xf0. Caller separately verifies isolated VM and controller identity. */
xm_result xm_start_fusion(xm_host*,const xm_bus*,xm_dma*,uint64_t pa);
/* Set absolute HID scaling to the actual GOP presentation rectangle. */
bool xm_viewport(xm_host*,unsigned full_w,unsigned full_h,unsigned left,unsigned top,unsigned zoom,unsigned logical_w,unsigned logical_h);
xm_result xm_poll(xm_host*,hid_state*);
xm_result xm_stop(xm_host*);
#endif
