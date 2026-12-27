#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
M=$(dirname "$ROOT")
cd "$ROOT"; mkdir -p evidence
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
CC=${CC:-clang}; LD=${LD:-ld.lld}; QEMU=${QEMU:-qemu-system-aarch64}
I="-I$ROOT/src -I$ROOT/tests -I$M/ne -I$M/x86 -I$M/win16 -I$M/tasking/src -I$M/window"
CFLAGS="${CPPFLAGS:-} --target=aarch64-none-elf -std=c11 -O2 -Wall -Wextra -Werror -pedantic -ffreestanding -fno-builtin -fno-stack-protector -mgeneral-regs-only -mstrict-align -DAARCH64_PROBE $I"
for f in tests/test_integration.c tests/a64_runtime.c "$M/ne/ne.c" "$M/x86/x86.c" "$M/win16/memory.c" "$M/win16/local.c" "$M/win16/objects.c" "$M/win16/dispatch.c" "$M/window/wm.c" "$M/window/raster.c" "$M/tasking/src/task.c"; do
 "$CC" $CFLAGS -c "$f" -o "$T/$(basename "$f" .c).o"
done
"$CC" --target=aarch64-none-elf -c tests/a64_entry.S -o "$T/entry.o"
"$LD" -T tests/a64_probe.ld "$T"/*.o -o "$T/probe.elf"
file "$T/probe.elf"
if command -v nm >/dev/null; then [ -z "$(nm -u "$T/probe.elf")" ]; fi
timeout 25 "$QEMU" -M virt -cpu cortex-a57 -m 128M -nodefaults -display none -serial none -monitor none -semihosting-config enable=on,target=native -kernel "$T/probe.elf"
