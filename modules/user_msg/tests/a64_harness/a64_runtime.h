#ifndef INH_A64_RUNTIME_H
#define INH_A64_RUNTIME_H
#include <stddef.h>
#include <stdint.h>
void probe_log(const char *s);
_Noreturn void probe_fail(const char *s);
_Noreturn void probe_done(unsigned code);
size_t strlen(const char *s);
int strcmp(const char*a,const char*b);
int memcmp(const void*a,const void*b,size_t n);
void*memcpy(void*d,const void*s,size_t n);
void*memset(void*d,int v,size_t n);
void*memmove(void*d,const void*s,size_t n);
#endif
