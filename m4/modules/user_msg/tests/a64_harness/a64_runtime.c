#include "a64_runtime.h"
static void sh(uint64_t op,const void *arg){register uint64_t x0 __asm__("x0")=op;register const void *x1 __asm__("x1")=arg;__asm__ volatile("hlt #0xf000":"+r"(x0),"+r"(x1)::"memory");}
void probe_log(const char*s){sh(4,s);}
_Noreturn void probe_done(unsigned code){uint64_t args[2]={0x20026u,code};sh(0x20,args);for(;;)__asm__ volatile("wfe");}
_Noreturn void probe_fail(const char*s){probe_log("INH_ARM64 FAIL: ");probe_log(s);probe_log("\n");probe_done(1);}
void*memcpy(void*d,const void*s,size_t n){uint8_t *a=d;const uint8_t*b=s;for(size_t i=0;i<n;i++)a[i]=b[i];return d;}
void*memset(void*d,int v,size_t n){uint8_t*a=d;for(size_t i=0;i<n;i++)a[i]=(uint8_t)v;return d;}
void*memmove(void*d,const void*s,size_t n){uint8_t*a=d;const uint8_t*b=s;if((uintptr_t)a>(uintptr_t)b&&(uintptr_t)a-(uintptr_t)b<n){while(n){--n;a[n]=b[n];}}else for(size_t i=0;i<n;i++)a[i]=b[i];return d;}
size_t strlen(const char*s){size_t n=0;while(s[n])n++;return n;}
int strcmp(const char*a,const char*b){while(*a&&*a==*b){a++;b++;}return (unsigned char)*a-(unsigned char)*b;}
int memcmp(const void*a,const void*b,size_t n){const uint8_t*x=a,*y=b;for(size_t i=0;i<n;i++)if(x[i]!=y[i])return (int)x[i]-(int)y[i];return 0;}
