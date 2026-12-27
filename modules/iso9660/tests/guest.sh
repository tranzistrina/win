#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
B=${1:-build}; M=..; H=$M/integration/tests
C=${CLANG:-clang}; L=${LD_ARM:-ld.lld}; Q=${QEMU_ARM:-qemu-system-aarch64}
mkdir -p "$B/arm"
F="${ARM_CPPFLAGS:-} --target=aarch64-none-elf -std=c11 -O2 -Wall -Wextra -Werror -pedantic -ffreestanding -fno-builtin -fno-stack-protector -mgeneral-regs-only -mstrict-align -I. -Itests -I$H -I$M/app -I$M/ne -I$M/x86 -I$M/win16 -I$M/tasking/src"
objects=""
for file in iso9660.c tests/probe.c tests/virtio_probe.c "$M"/app/app.c "$M"/ne/ne.c "$M"/x86/x86.c "$M"/win16/memory.c "$M"/win16/local.c "$M"/win16/objects.c "$M"/win16/dispatch.c "$M"/tasking/src/task.c "$H"/a64_runtime.c; do
    obj="$B/arm/$(basename "$file" .c).o"; "$C" $F -c "$file" -o "$obj"; objects="$objects $obj"
done
"$C" --target=aarch64-none-elf -c "$H/a64_entry.S" -o "$B/arm/entry.o"
"$L" --no-undefined --build-id=none -T "$H/a64_probe.ld" "$B/arm/entry.o" $objects -o "$B/iso-ne-arm64.elf"
test -z "$(nm -u "$B/iso-ne-arm64.elf")"
file "$B/iso-ne-arm64.elf"
timeout 20 "$Q" -M virt -cpu cortex-a57 -m 128M -nodefaults -display none -serial none -monitor none -semihosting-config enable=on,target=native -global virtio-mmio.force-legacy=false -drive "if=none,file=$B/fixture.iso,format=raw,readonly=on,id=iso" -device virtio-blk-device,drive=iso -kernel "$B/iso-ne-arm64.elf"
