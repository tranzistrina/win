#ifndef INHDESK_NE_RESOURCES_H
#define INHDESK_NE_RESOURCES_H
#include "ne.h"
/* Decoders borrow byte strings from their input (Win16 codepage, not UTF-16).
 * *_decode may write scratch rows on failure: use them ONLY on NE_OK.
 * Count-only mode: rows=NULL, capacity=0. No heap/recursion/callbacks. */
typedef struct {
    uint16_t flags, command, parent;
    uint8_t depth; ne_view text;
} ne_menu_item;
#define NE_MENU_ROOT 0xffffu
#define NE_MENU_MAX_DEPTH 32u
#define NE_MENU_MAX_ITEMS 2048u
typedef struct { uint8_t flags; uint16_t key, command; } ne_accel;

ne_status ne_load_string(const ne_image *,uint16_t id,ne_view *out);
ne_status ne_string_slot(ne_view block,unsigned slot,ne_view *out);
ne_status ne_menu_decode(ne_view data,ne_menu_item *rows,size_t capacity,size_t *count);
ne_status ne_accel_decode(ne_view data,ne_accel *rows,size_t capacity,size_t *count);
#endif
