#ifndef PERSIST_TEST_COMMON
#define PERSIST_TEST_COMMON
#include "persist.h"
/* Explicit test UUID; do not make a public firmware build write to every
   actual disk provisioned with the sample ID. */
static const uint8_t test_id[16]={0x39,0x33,0x24,0x38,0x2d,0xc0,0x4e,0x49,0x87,0x27,0xdf,0x53,0x12,0x3e,0xab,0xc1};
#define FAT_BYTES (PERSIST_M3_FAT_SECTORS*PERSIST_SECTOR)
#define TEST_UUID "39332438-2dc0-4e49-8727-df53123eabc1"
int fat_transaction(persist_device *dev, int mode, uint64_t *newgen);
#endif
