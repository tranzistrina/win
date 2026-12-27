#!/bin/sh
# Usage: sh tests/run_bits_app.sh host|old|sanitize|arm
# MODULES=... must contain this project's M2.1 app, ne, win16, tasking.
set -eu
cd "$(dirname "$0")/.."
mode=${1:-host}; m=${MODULES:-..}; t=$m/tasking
[ ! -d "$t/src" ] || t=$t/src
b=.build-app-$mode; mkdir -p "$b"
python3 - "$b/bits_image.h" <<'PY'
from pathlib import Path
import sys
exe=Path('tests/fixtures/BITS.EXE').read_bytes()
Path(sys.argv[1]).write_text('static const unsigned char fixture[] = {\n'+
    ''.join(','.join('0x%02x'%i for i in exe[j:j+16])+',\n' for j in range(0,len(exe),16))+'};\n')
PY
opts="-std=c11 -O2 -Wall -Wextra -Wpedantic -Werror"
core=x86.c; cc=${CC:-cc}
case "$mode" in
  old) core=${BASELINE_X86:?set BASELINE_X86 to unmodified M2.1 x86.c}; opts="$opts -DEXPECT_OLD_REJECT";;
  host) ;;
  sanitize) opts="$opts -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all";;
  arm) cc=${AARCH64_CLANG:-clang}
       opts="$opts --target=aarch64-none-elf -mcpu=cortex-a57 -mgeneral-regs-only -mstrict-align -ffreestanding -fno-builtin -fno-stack-protector -fno-pic -DX86_TEST_FREESTANDING"
       if [ -n "${CLANG_RESOURCE_DIR:-}" ]; then opts="$opts -resource-dir=$CLANG_RESOURCE_DIR"; fi;;
  *) echo "Invalid test mode: $mode" >&2; exit 2;;
esac
for f in "$core" "$m/app/app.c" "$m/ne/ne.c" "$m/win16/memory.c" "$m/win16/local.c" \
      "$m/win16/objects.c" "$m/win16/dispatch.c" "$t/task.c" tests/test_bits_app.c; do
  "$cc" $opts -I. -I"$b" -I"$m/app" -I"$m/ne" -I"$m/win16" -I"$t" -c "$f" -o "$b/$(basename "$f" .c).o"
done
if [ "$mode" = arm ]; then
  d=tests/aarch64_semihost
  "$cc" $opts -c "$d/minic.c" -o "$b/minic.o"
  "$cc" --target=aarch64-none-elf -c "$d/start.S" -o "$b/start.o"
  "${AARCH64_LD:-ld.lld}" -m aarch64elf -T "$d/link.ld" "$b"/*.o -o "$b/bits.elf"
  set -- "${AARCH64_QEMU:-qemu-system-aarch64}" -M virt -cpu cortex-a57 -m 64M -nodefaults -display none -serial none -monitor none -nic none \
     -semihosting-config enable=on,target=native -kernel "$b/bits.elf"
  if [ -n "${QEMU_DATA_DIR:-}" ]; then set -- "$@" -L "$QEMU_DATA_DIR"; fi
  if command -v timeout >/dev/null 2>&1; then exec timeout "${TEST_TIMEOUT:-45}" "$@"; else exec "$@"; fi
else
  "$cc" $opts "$b"/*.o -o "$b/bits-app"
  ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 exec "$b/bits-app"
fi
