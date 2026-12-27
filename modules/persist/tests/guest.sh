#!/bin/sh
set -eu
DESK=$1
C=${CLANG:-clang-19}; L=${LD_ARM:-ld.lld-19}
M=$DESK/modules
mkdir -p build/guest
F="${ARM_CPPFLAGS:-} --target=aarch64-none-elf -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -ffreestanding -fno-builtin -fno-stack-protector -mgeneral-regs-only -mstrict-align -I. -Itests -Ibuild -I$M/fat -I$M/app -I$M/ne -I$M/x86 -I$M/win16 -I$M/tasking -I$M/fileapi"
objects=""
for file in persist.c tests/fat_transaction.c "$M"/fat/w31fat.c "$M"/fat/ram_device.c "$DESK"/src/mini_runtime.c "$M"/app/app.c "$M"/ne/ne.c "$M"/x86/x86.c "$M"/win16/memory.c "$M"/win16/local.c "$M"/win16/objects.c "$M"/win16/dispatch.c "$M"/tasking/task.c "$M"/fileapi/w16file.c; do
    obj="build/guest/$(basename "$file" .c).o"; "$C" $F -c "$file" -o "$obj"; objects="$objects $obj"
done
"$C" --target=aarch64-none-elf -c tests/entry.S -o build/guest/entry.o
for mode in 0 1; do
    "$C" $F -DMODE=$mode -c tests/guest.c -o build/guest/mode$mode.o
    "$L" --no-undefined --build-id=none -T tests/guest.ld build/guest/entry.o $objects build/guest/mode$mode.o -o build/guest/boot$mode.elf
    test -z "$(nm -u build/guest/boot$mode.elf)"
done
python3 tests/guest_run.py
