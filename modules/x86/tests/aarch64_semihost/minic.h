#ifndef X86_TEST_MINIC_H
#define X86_TEST_MINIC_H
/* Test-only output/libc subset for the freestanding AArch64 fixture runner. */
#include <stddef.h>
int printf(const char *fmt,...);
int fprintf(void *unused,const char *fmt,...);
#define stderr ((void *)0)
_Noreturn void exit(int code);
void *memset(void *dst,int ch,size_t n);
void *memcpy(void *dst,const void *src,size_t n);
int memcmp(const void *a,const void *b,size_t n);
#endif
