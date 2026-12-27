#ifndef RESAPI_FIXTURE_H
#define RESAPI_FIXTURE_H
#include <stdint.h>
/* Minimal hand-authored NE resource-only module, 4 resources. */
#define RF_SIZE 0x200u
void rf_make(uint8_t *file,uint8_t marker);
#endif
