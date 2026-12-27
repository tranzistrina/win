#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
mode=${1:-host}; m=${MODULES:-../m4-baseline/modules}
mini=${MINI_RUNTIME:-"$m/../src/mini_runtime.c"}
if [ -n "${UPSTREAM_EXE:-}" ] || [ ! -f probe/upstream_exe.h ]; then
 python3 probe/gen_headers.py "${UPSTREAM_EXE:-build-local/Win16App.exe}" "$m/x86/fixtures" probe
fi
b=probe/.build-$mode-${TEST_LABEL:-base};mkdir -p "$b"
ne=${NE_DIR:-"$m/ne"}; app=${APP_DIR:-"$m/app"}; wx=${WIN16_DIR:-"$m/win16"}; user=${USER_MSG_DIR:-"$m/user_msg"}
# When overriding modules, source headers in the runtime must still resolve
# compatible copies in adjacent dirs; this script assumes an entire module tree.
sources="$m/app/app.c $m/ne/ne.c $m/ne/ne_resources.c $m/x86/x86.c $m/win16/memory.c $m/win16/local.c $m/win16/objects.c $m/win16/dispatch.c $m/window/wm.c $m/window/raster.c $m/tasking/task.c $m/usergdi/usergdi.c $m/user_msg/user_msg.c $m/fat/w31fat.c $m/fat/ram_device.c $m/fileapi/w16file.c $m/resapi/resapi.c probe/probe.c"
if [ -f "$m/user_msg/ui16.c" ]; then sources="$sources $m/user_msg/ui16.c"; fi
I="-Iprobe -I$m/app -I$m/ne -I$m/x86 -I$m/win16 -I$m/tasking -I$m/window -I$m/usergdi -I$m/user_msg -I$m/resapi -I$m/fileapi -I$m/fat"
case "$mode" in
 host)
   "${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror ${PROBE_DEFS:-} $I $sources -o "$b/test"
   exec "$b/test";;
 arm)
   cc=${ARM_CC:-clang-19}; ld=${ARM_LD:-ld.lld-19};
   opts="--target=aarch64-none-elf -mcpu=cortex-a57 -mgeneral-regs-only -mstrict-align -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -DARM_PROBE ${PROBE_DEFS:-} ${CPPFLAGS:-}"
   for f in $sources "$mini"; do
      "$cc" $opts $I -c "$f" -o "$b/$(basename "$f" .c).o"
   done
   "$cc" --target=aarch64-none-elf -c probe/start.S -o "$b/start.o"
   "$ld" -m aarch64elf -T probe/link.ld "$b"/*.o -o "$b/test.elf"
   exec timeout 45 "${QEMU:-qemu-system-aarch64}" -L "$QEMU_DATA" -M virt -cpu cortex-a57 -m 64M -nodefaults -display none -serial none -monitor none -nic none -semihosting-config enable=on,target=native -kernel "$b/test.elf";;
 *) exit 2;;
esac
