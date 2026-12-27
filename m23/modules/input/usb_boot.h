#ifndef INH_USB_BOOT_H
#define INH_USB_BOOT_H
#include "hid.h"
typedef struct { uint8_t config,iface,proto,address,interval; uint16_t max_packet; } hid_pipe;
/* Parse a complete USB configuration descriptor from endpoint zero. Only direct,
   alt-zero Boot HID interfaces with a single-transaction interrupt IN are selected.
   want = 0 (either), 1 (keyboard), 2 (mouse). Does not configure hardware. */
bool hid_find_pipe(const uint8_t *,size_t actual,unsigned want,hid_pipe *);
#endif
