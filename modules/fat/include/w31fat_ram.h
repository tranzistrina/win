#ifndef W31_FAT_RAM_H
#define W31_FAT_RAM_H
#include "w31fat.h"
/* The image and context must outlive the mounted volume. Pass writable=0 for
 * immutable input; setting it nonzero allows edits to the RAM copy only. */
struct w31f_ram { uint8_t *image; uint64_t sectors; };
int w31f_ram_mount(w31f_volume *volume,struct w31f_ram *ram,
                   uint8_t *image,size_t bytes,int partition,int writable);
#endif
