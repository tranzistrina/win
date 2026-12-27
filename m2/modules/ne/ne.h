#ifndef INHDESK_NE_H
#define INHDESK_NE_H
/*
 * Disk NE -> guest segment descriptors; no host code is ever executed.
 * Standalone C11; see README.md for ownership, limits and failure semantics.
 */
#include <stddef.h>
#include <stdint.h>

#define NE_MAX_SEGMENTS 254u
#define NE_MAX_MODULES 512u
#define NE_MAX_ENTRIES 4096u
#define NE_MAX_RELOCS 4096u
#define NE_MAX_RESOURCES 4096u
#define NE_MAX_FILE (64u * 1024u * 1024u)
#define NE_SEG_DATA 0x0001u
#define NE_SEG_RELOC 0x0100u

typedef enum {
    NE_OK, NE_E_ARGUMENT, NE_E_MAGIC, NE_E_RANGE, NE_E_LAYOUT, NE_E_LIMIT,
    NE_E_UNSUPPORTED, NE_E_IMPORT, NE_E_NOMEM, NE_E_CHAIN, NE_E_NOT_FOUND
} ne_status;
typedef struct { ne_status code; size_t file_off; uint16_t segment; } ne_error;
typedef struct { const uint8_t *p; size_t n; } ne_view;
typedef struct { uint16_t selector, offset; } ne_far;
typedef struct { size_t begin, end; } ne_span;
typedef struct {
    size_t file_off, reloc_off;
    uint32_t file_len, min_len, mem_len;
    uint16_t flags, reloc_count;
} ne_segment;
typedef struct {
    ne_view file;
    size_t header_off, bytes_needed;
    ne_span entries, resources, residents, nonresidents, modules, imports;
    uint16_t flags, auto_data, init_heap, init_stack, cs, ip, ss, sp;
    uint16_t segment_count, module_count, ordinal_count, resource_count;
    uint8_t valid;
    ne_segment segments[NE_MAX_SEGMENTS]; /* indexed by guest segment number - 1 */
} ne_image;
typedef struct {
    uint16_t ordinal, segment, offset;
    uint8_t flags, movable, constant;
} ne_entry;
typedef struct {
    uint16_t number; /* numeric ID without bit 15; zero for named IDs */
    ne_view name;    /* name.p != NULL distinguishes named IDs */
} ne_id;
typedef struct { ne_id type, id; uint16_t flags; ne_view bytes; } ne_resource;
typedef struct {
    uint16_t selector, flags; uint8_t *bytes; uint32_t length;
} ne_mapping;
typedef struct {
    ne_mapping *maps; uint16_t count, ds;
    ne_far entry, stack; size_t bytes_used;
} ne_loaded;
typedef struct { uint8_t touched[65536u/8u]; } ne_workspace;
/* Views are length-prefixed on disk, NOT NUL terminated in memory.
 * Exactly one import discriminator: ordinal > 0, or name.p != NULL.
 * Return nonzero with a nonzero synthetic guest selector on success.
 */
typedef int (*ne_resolver)(void *user, ne_view module, uint16_t ordinal,
                           ne_view name, ne_far *target);

ne_status ne_parse(ne_image *out, const void *file, size_t size, ne_error *error);
ne_status ne_entry_at(const ne_image *im, uint16_t ordinal, ne_entry *out);
ne_status ne_find_export(const ne_image *im, ne_view name, ne_entry *out);
ne_status ne_module_name(const ne_image *im, uint16_t module, ne_view *name);
ne_status ne_resource_at(const ne_image *im, uint16_t index, ne_resource *out);
ne_status ne_find_resource(const ne_image *im, ne_id type, ne_id id, ne_resource *out);
ne_status ne_load(const ne_image *im, uint16_t first_selector, ne_mapping *maps,
                  size_t map_count, void *arena, size_t capacity,
                  ne_workspace *scratch, ne_resolver resolve, void *user,
                  ne_loaded *out, ne_error *error);
const char *ne_status_name(ne_status code);
#endif
