#ifndef M23_INPUT_H
#define M23_INPUT_H
#include "hid.h"
#include <stdbool.h>
/* Hardware in EFI images; tests/host_provider.c is only linked by host tests. */
bool m23_open_input(void);
bool m23_next_input(hid_event*);
bool m23_close_input(void);
void m23_show_wait(const uint32_t *pixels);
uint8_t m23_guest_char(void);
#endif
