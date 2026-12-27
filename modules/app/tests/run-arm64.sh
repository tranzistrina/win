#!/bin/sh
set -eu
R=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
M=$(dirname "$R")
cd "$R"
mkdir -p build
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
CC=${CC:-clang}
LD=${LD:-ld.lld}
QEMU=${QEMU:-qemu-system-aarch64}
H="$M/integration/tests"
python3 tests/gen_probe.py "$T/probe_data.h"
I="-I$R -I$T -I$H -I$M/ne -I$M/x86 -I$M/win16 -I$M/tasking/src"
FLAGS="${CPPFLAGS:-} --target=aarch64-none-elf -std=c11 -O2 -Wall -Wextra -Werror -pedantic -ffreestanding -fno-builtin -fno-stack-protector -mgeneral-regs-only -mstrict-align -DAARCH64_PROBE $I"
for f in app.c tests/test_app.c "$H/a64_runtime.c" "$M/ne/ne.c" "$M/x86/x86.c" "$M/win16/memory.c" "$M/win16/local.c" "$M/win16/objects.c" "$M/win16/dispatch.c" "$M/tasking/src/task.c"; do
  "$CC" $FLAGS -c "$f" -o "$T/$(basename "$f" .c).o"
done
"$CC" --target=aarch64-none-elf -c "$H/a64_entry.S" -o "$T/entry.o"
"$LD" -T "$H/a64_probe.ld" "$T"/*.o -o build/app-probe.elf
file build/app-probe.elf
test -z "$(nm -u build/app-probe.elf)"
timeout 25 "$QEMU" -M virt -cpu cortex-a57 -m 128M -nodefaults -display none -serial none -monitor none -semihosting-config enable=on,target=native -kernel build/app-probe.elf
