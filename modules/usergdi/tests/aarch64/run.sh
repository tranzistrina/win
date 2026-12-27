#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
BUILD=${BUILD:-.build/a64probe}
CC=${CC:-clang}; LD=${LD:-ld.lld}; QEMU=${QEMU:-qemu-system-aarch64}
mkdir -p "$BUILD"
for f in usergdi ../window/wm ../window/raster ../win16/memory ../win16/local ../win16/objects ../win16/dispatch tests/test_usergdi; do
    "$CC" ${CPPFLAGS:-} --target=aarch64-none-elf -DUG_BARE -std=c11 -O2 -Wall -Wextra -Werror \
      -ffreestanding -fno-builtin -fno-stack-protector -mgeneral-regs-only -mstrict-align -c "$f.c" -o "$BUILD/$(basename "$f").o"
done
"$CC" --target=aarch64-none-elf -c tests/aarch64/entry.S -o "$BUILD/entry.o"
"$LD" -T tests/aarch64/probe.ld "$BUILD"/*.o -o "$BUILD/probe.elf"
timeout 20 "$QEMU" -M virt -cpu cortex-a57 -m 128M -nodefaults -display none -serial none -monitor none \
   -semihosting-config enable=on,target=native -kernel "$BUILD/probe.elf"
