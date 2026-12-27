#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
H=modules/user_msg/tests/a64_harness
python3 tools/make_guest.py "$T"
python3 tools/make_fileprobe.py "$T/FILEPROB.EXE" "$T/fileprobe_data.h"
I="-I$T -I$H -Isrc -Imodules/input -Imodules/app -Imodules/user_msg -Imodules/launcher -Imodules/usergdi -Imodules/persist -Imodules/fat -Imodules/fileapi -Imodules/resapi -Imodules/ne -Imodules/x86 -Imodules/win16 -Imodules/window -Imodules/tasking"
CC=${CC:-clang-19}; LD=${LD:-ld.lld-19}
FLAGS="${CPPFLAGS:-} --target=aarch64-none-elf -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -ffreestanding -fno-builtin -fno-stack-protector -mgeneral-regs-only -mstrict-align -DAARCH64_PROBE $I"
OBJS=
for f in tests/test_notes.c src/m4_scratch.c modules/persist/persist.c modules/input/hid.c modules/input/hid_win16.c modules/ne/ne.c modules/ne/ne_resources.c modules/x86/x86.c modules/win16/memory.c modules/win16/local.c modules/win16/objects.c modules/win16/dispatch.c modules/window/wm.c modules/window/raster.c modules/tasking/task.c modules/app/app.c modules/launcher/launcher.c modules/user_msg/ui16.c modules/user_msg/user_msg.c modules/usergdi/usergdi.c modules/fat/w31fat.c modules/fat/ram_device.c modules/fileapi/w16file.c modules/resapi/resapi.c $H/a64_runtime.c; do
 obj="$T/$(basename "$f" .c).o";"$CC" $FLAGS -c "$f" -o "$obj";OBJS="$OBJS $obj"
done
"$CC" --target=aarch64-none-elf -c "$H/a64_entry.S" -o "$T/entry.o"
"$LD" -T "$H/a64_probe.ld" "$T/entry.o" $OBJS -o "$T/notes.elf"
timeout 35 "${QEMU:-qemu-system-aarch64}" -L "$QEMU_DATA" -M virt -cpu cortex-a57 -m 128M -nodefaults -display none -serial none -monitor none -semihosting-config enable=on,target=native -kernel "$T/notes.elf"
