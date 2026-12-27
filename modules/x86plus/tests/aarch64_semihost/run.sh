#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
d=tests/aarch64_semihost
case "${X86_SUITE:-baseline}" in
  baseline) test_src=tests/test_cpu.c; b=${BUILD_ARM:-.build-arm64};;
  bits) test_src=tests/test_bits.c; b=${BUILD_ARM:-.build-arm64-bits};;
  *) echo "X86_SUITE must be baseline or bits" >&2; exit 2;;
esac
cc=${AARCH64_CLANG:-clang}
ld=${AARCH64_LD:-ld.lld}
qemu=${AARCH64_QEMU:-qemu-system-aarch64}
mkdir -p "$b"
set -- --target=aarch64-none-elf -mcpu=cortex-a57 -mgeneral-regs-only -mstrict-align -ffreestanding -fno-builtin \
  -fno-stack-protector -fno-pic -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -DX86_TEST_FREESTANDING
if [ -n "${CLANG_RESOURCE_DIR:-}" ]; then set -- "$@" "-resource-dir=$CLANG_RESOURCE_DIR"; fi
"$cc" "$@" -c x86.c -o "$b/cpu.o"
"$cc" "$@" -c "$test_src" -o "$b/test.o"
"$cc" "$@" -c "$d/minic.c" -o "$b/minic.o"
"$cc" --target=aarch64-none-elf -c "$d/start.S" -o "$b/start.o"
"$ld" -m aarch64elf -T "$d/link.ld" "$b/start.o" "$b/cpu.o" "$b/minic.o" "$b/test.o" -o "$b/suite.elf"
set -- "$qemu" -M virt -cpu cortex-a57 -m 64M -nodefaults -display none -serial none -monitor none \
   -nic none -semihosting-config enable=on,target=native -kernel "$b/suite.elf"
if [ -n "${QEMU_DATA_DIR:-}" ]; then set -- "$@" -L "$QEMU_DATA_DIR"; fi
if command -v timeout >/dev/null 2>&1; then exec timeout "${TEST_TIMEOUT:-90}" "$@"; fi
exec "$@"
