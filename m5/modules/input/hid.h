#ifndef INH_HID_H
#define INH_HID_H
/* Freestanding USB HID boot protocol. Caller serializes all access. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define HID_QUEUE 64u
#define HID_KBD_BOOT 1u
#define HID_MOUSE_BOOT 2u
enum hid_status { HID_OK=0, HID_BAD, HID_ROLLOVER, HID_FULL, HID_EMPTY };
enum hid_kind { HID_KEY_UP=1, HID_KEY_DOWN, HID_CHAR, HID_MOVE, HID_BUTTON_UP, HID_BUTTON_DOWN };
typedef struct {
    enum hid_kind kind;
    uint8_t usage, mods, button, ch;  /* button: 1=left, 2=right, 3=middle */
    uint16_t scan;                    /* Set 1 make; 0xE0xx = extended, 0 = not mapped */
    int32_t x,y;                      /* pointer: absolute px */
} hid_event;
typedef struct {
    hid_event q[HID_QUEUE];
    unsigned first, count;
    int32_t xmax, ymax, x, y;
    uint8_t keys[6], mods, buttons;
    bool caps;
} hid_state;
/* One logical keyboard and one logical mouse. Start the cursor at (0,0). */
bool hid_init(hid_state *, int32_t width, int32_t height);
uint16_t hid_scan1(uint8_t usage);
uint8_t hid_ascii_us(uint8_t usage, uint8_t mods, bool caps);
/* Call ONLY for an interrupt IN endpoint already in BOOT protocol; no report-ID byte.
   Extra suffix bytes ignored. A non-OK return does not change state or queue. */
enum hid_status hid_interrupt_in(hid_state *, unsigned protocol, const uint8_t *, size_t actual);
/* Release only the indicated device; never uses other device's stale motion. */
enum hid_status hid_disconnect(hid_state *, unsigned protocol);
/* Atomically post clamped absolute pointer + three-button state. */
enum hid_status hid_pointer(hid_state*,int32_t x,int32_t y,uint8_t buttons);
const hid_event *hid_peek(const hid_state *);
void hid_pop(hid_state *);
#endif
