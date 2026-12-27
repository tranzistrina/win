#!/bin/sh
set -eu
cd "$(dirname "$0")/..";d="${OUT:-build}/cross"
set -- -machine virt,accel=tcg -cpu cortex-a72 -m 128 -nodefaults -display none -monitor none -serial none -net none -semihosting-config enable=on,target=native -kernel "$d/probe.elf"
if [ -n "${QEMU_DATA_DIR:-}" ];then set -- -L "$QEMU_DATA_DIR" "$@";fi
if ! timeout 12 "${QEMU:-qemu-system-aarch64}" "$@" >"$d/qemu-output.txt" 2>&1;then cat "$d/qemu-output.txt";exit 1;fi
cat "$d/qemu-output.txt";grep -q 'RESAPI ARM64 PASS' "$d/qemu-output.txt"
