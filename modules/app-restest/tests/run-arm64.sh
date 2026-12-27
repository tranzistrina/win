#!/bin/sh
set -eu
cd "$(dirname "$0")/..";d="${OUT:-build}";mkdir -p "$d/cross"
python3 tests/gen.py "$d"
cc=${CLANG:-clang};ld=${LLD:-ld.lld};q=${QEMU:-qemu-system-aarch64}
H=../integration/tests
flags="-std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -ffreestanding -fno-builtin -fno-stack-protector -mgeneral-regs-only -mstrict-align -I./freestanding -I$d -I$H -I../app -I../resapi -I../ne -I../x86 -I../win16 -I../tasking/src -DAARCH64_PROBE"
files="tests/test_app_res ../app/app ../resapi/resapi ../ne/ne ../x86/x86 ../win16/memory ../win16/local ../win16/objects ../win16/dispatch ../tasking/src/task $H/a64_runtime"
objs=""
for f in $files;do
 b=$(basename "$f");"$cc" --target=aarch64-none-elf $flags -c "$f.c" -o "$d/cross/$b.o"
 objs="$objs $d/cross/$b.o"
done
"$cc" --target=aarch64-none-elf -c "$H/a64_entry.S" -o "$d/cross/entry.o"
"$ld" --no-undefined -T "$H/a64_probe.ld" "$d/cross/entry.o" $objs -o "$d/cross/probe.elf"
test -z "$(nm -u "$d/cross/probe.elf")"
file "$d/cross/probe.elf"
set -- -machine virt,accel=tcg -cpu cortex-a72 -m 128 -nodefaults -display none -monitor none -serial none -net none -semihosting-config enable=on,target=native -kernel "$d/cross/probe.elf"
if [ -n "${QEMU_DATA_DIR:-}" ];then set -- -L "$QEMU_DATA_DIR" "$@";fi
if ! timeout 25 "$q" "$@" >"$d/cross/qemu-output.txt" 2>&1;then cat "$d/cross/qemu-output.txt";exit 1;fi
cat "$d/cross/qemu-output.txt"
grep -q 'ARM64 NE RESOURCE APP PASS' "$d/cross/qemu-output.txt"
