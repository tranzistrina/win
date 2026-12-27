#!/bin/sh
set -eu
cd "$(dirname "$0")/..";d="${OUT:-build}/cross"
test -s "$d/probe.elf" || { echo "run tests/cross.sh first" >&2;exit 1; }
q=${QEMU:-qemu-system-aarch64}
set -- -machine virt,accel=tcg -cpu cortex-a72 -m 128 -nodefaults -display none -monitor none -serial none -net none -semihosting-config enable=on,target=native -kernel "$d/probe.elf"
if [ -n "${QEMU_DATA_DIR:-}" ];then set -- -L "$QEMU_DATA_DIR" "$@";fi
if ! timeout 12 "$q" "$@" >"$d/qemu-output.txt" 2>&1;then cat "$d/qemu-output.txt";exit 1;fi
cat "$d/qemu-output.txt"
grep -q 'W16 ARM64: PASS' "$d/qemu-output.txt"
