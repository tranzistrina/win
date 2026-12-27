#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
M=..
H="$M/integration/tests"
[ -f "$H/a64_runtime.c" ] || H=tests/a64_harness
TASK="$M/tasking/src"
[ -f "$TASK/task.c" ] || TASK="$M/tasking"
BUILD=${BUILD:-.build}
CC=${CC:-clang}; LD=${LD:-ld.lld}; QEMU=${QEMU:-qemu-system-aarch64}
mkdir -p "$BUILD/arm64"
python3 fixtures/make_ne.py "$BUILD"
I="-I. -I$M/app -I$M/ne -I$M/x86 -I$M/win16 -I$TASK -I$BUILD -I$H"
FLAGS="${CPPFLAGS:-} --target=aarch64-none-elf -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -ffreestanding -fno-builtin -fno-stack-protector -mgeneral-regs-only -mstrict-align -DAARCH64_PROBE $I"
OBJS=
for f in "$M/app/app.c" "$M/ne/ne.c" "$M/x86/x86.c" "$M/win16/memory.c" "$M/win16/local.c" "$M/win16/objects.c" "$M/win16/dispatch.c" "$TASK/task.c" "$M/window/wm.c" "$M/window/raster.c" "$M/usergdi/usergdi.c" ui16.c user_msg.c tests/test_msg.c "$H/a64_runtime.c"; do
  obj="$BUILD/arm64/$(basename "$f" .c).o";"$CC" $FLAGS -c "$f" -o "$obj";OBJS="$OBJS $obj"
done
"$CC" --target=aarch64-none-elf -c "$H/a64_entry.S" -o "$BUILD/arm64/entry.o"
"$LD" -T "$H/a64_probe.ld" "$BUILD/arm64/entry.o" $OBJS -o "$BUILD/arm64/usermsg.elf"
file "$BUILD/arm64/usermsg.elf"
test -z "$(nm -u "$BUILD/arm64/usermsg.elf")"
timeout 25 "$QEMU" -M virt -cpu cortex-a57 -m 128M -nodefaults -display none -serial none -monitor none -semihosting-config enable=on,target=native -kernel "$BUILD/arm64/usermsg.elf"
