#ifndef INHDESK_W16_MIN_STDINT_H
#define INHDESK_W16_MIN_STDINT_H
/* Optional headers for GCC/Clang cross toolchains installed without a sysroot.
 * No host libc headers or target runtime required. */
typedef __UINT8_TYPE__ uint8_t;
typedef __UINT16_TYPE__ uint16_t;
typedef __UINT32_TYPE__ uint32_t;
typedef __UINTPTR_TYPE__ uintptr_t;
#define UINT32_MAX __UINT32_MAX__
#define UINT32_C(x) x##U
#endif
