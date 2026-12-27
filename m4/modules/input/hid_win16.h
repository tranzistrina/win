#ifndef INH_HID_WIN16_H
#define INH_HID_WIN16_H
#include "hid.h"
/* US physical keyboard layout only. Unknown usages map to 0; generic VK_SHIFT,
   VK_CONTROL and VK_MENU are distinguished by scan/E0 in lParam. No auto-repeat. */
uint16_t hid_vk_us(uint8_t usage);
uint32_t hid_keydata(const hid_event *);
#endif
