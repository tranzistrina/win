#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
B=${1:-build}/optical; X=${XORRISO:-xorriso}
test -f "$B/tree/EFI/EFIBOOT.IMG" && test -f "$B/tree/APPS/PROBE.EXE"
before=$(sha256sum "$B/tree/EFI/BOOT/BOOTAA64.EFI")
"$X" -as mkisofs -quiet -iso-level 3 -r -m PROBE.EXE -V INH_ISO_PROBE --modification-date=2024010100000000 --set_all_file_dates 2024010100000000 -c EFI/BOOT.CAT -e EFI/EFIBOOT.IMG -no-emul-boot -boot-load-size 16384 -o "$B/iso-missing-ne.iso" "$B/tree"
test "$before" = "$(sha256sum "$B/tree/EFI/BOOT/BOOTAA64.EFI")"
python3 tests/optical_run.py "$B/iso-missing-ne.iso" "$B" --expect-missing
