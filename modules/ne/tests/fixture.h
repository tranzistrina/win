#ifndef NE_FIXTURE_H
#define NE_FIXTURE_H
#include <stddef.h>
#include <stdint.h>
enum { NF_SIZE=0x311, NF_H=0x80, NF_ST=0xc0, NF_RT=0xd8, NF_RN=0x11a,
       NF_MT=0x130, NF_IT=0x138, NF_ET=0x150, NF_NR=0x180,
       NF_CODE=0x200, NF_FIX=0x242, NF_DATA=0x280 };
void nf_make(uint8_t image[NF_SIZE]);
void nf_word(uint8_t *p, unsigned value);
#endif
