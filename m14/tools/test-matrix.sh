#!/bin/sh
# Serial, optical guest suite. No network, virtual HDD or privileged operations.
# Supply QEMU, AAVMF, QEMU_DATA_DIR, CC/LINK/XORRISO as needed.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"
D=${1:-"$ROOT/.work/matrix"}
mkdir -p "$D"
D=$(cd "$D" && pwd)
P=${PYTHON:-python3}
Q=tests/qemu_kernel.py
B=tools/build.sh
build(){
 mkdir -p "$D/$1"; DESKFLAGS="$2" "$B" "$D/$1/out" >"$D/$1/build.txt" 2>&1 || { cat "$D/$1/build.txt"; exit 1; }
}
boot(){
 n=$1;v=$2;im=$3;shift 3
 mkdir -p "$D/$n"
 "$P" "$Q" --gic-version "$v" --iso "$D/$im/out/inh-desk-arm64.iso" --out "$D/$n" "$@" >"$D/$n/test.txt" 2>&1 || { cat "$D/$n/test.txt"; exit 1; }
 cat "$D/$n/test.txt"
}
build release ''; build rebuild ''
cmp "$D/release/out/BOOTAA64.EFI" "$D/rebuild/out/BOOTAA64.EFI"
cmp "$D/release/out/inh-desk-arm64.iso" "$D/rebuild/out/inh-desk-arm64.iso"
"$P" tests/verify.py "$D/release/out/inh-desk-arm64.iso"
${HOST_CC:-cc} -std=c17 -O2 -Wall -Wextra -Werror -pedantic -fsanitize=undefined -fno-sanitize-recover=all tests/acpi_layout.c -o "$D/acpi_layout"
"$D/acpi_layout"
boot gicv3 3 release;boot gicv2 2 release
boot two-cpus 3 release --cpus 2 --expect-skip 4
build badppi '-DM13_NEGATIVE_TEST'; boot v3-badppi 3 badppi --expect-skip 5; boot v2-badppi 2 badppi --expect-skip 5
build timeout '-DM13_NEGATIVE_TIMEOUT'; boot v3-timeout 3 timeout --expect-timeout; boot v2-timeout 2 timeout --expect-timeout
build mismatch '-DM14_BAD_AFFINITY'; boot bad-affinity 3 mismatch --expect-skip 10
build direct '-DM14_TEST_GICC_DIRECT'; boot direct-gicc 3 direct --expect-source GICC
build ram '-DM14_TEST_RAM'; boot reject-ram 3 ram --expect-skip 6
build split '-DM14_TEST_SPLIT_EOI'; boot split-eoi 3 split --expect-eoi 1
build priority '-DM14_TEST_PRIORITY_PATH'; boot priority-path 3 priority --expect-priority-proof
build no-eoi '-DM14_TEST_WITHHOLD_EOI -DM14_TEST_PRIORITY_PATH'; boot no-eoi-control 3 no-eoi --expect-withheld-eoi
