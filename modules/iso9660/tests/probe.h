#ifndef ISO_PROBE_H
#define ISO_PROBE_H
#include "iso9660.h"
/* Real application-runtime check shared verbatim by host and AArch64. */
int iso_ne_probe(iso_sector_reader reader, void *ctx, uint32_t blocks);
#endif
