#ifndef M2_MINI_RUNTIME_H
#define M2_MINI_RUNTIME_H
#include <stddef.h>
#include <stdint.h>
size_t strlen(const char *s);
int strcmp(const char*a,const char*b);
int memcmp(const void*a,const void*b,size_t n);
void *memcpy(void*d,const void*s,size_t n);
void *memset(void*d,int v,size_t n);
void *memmove(void*d,const void*s,size_t n);
#endif
