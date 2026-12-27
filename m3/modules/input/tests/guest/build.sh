#!/bin/sh
set -eu
INPUT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
ROOT=${PROJECT_ROOT:-"$INPUT/../.."}
WIN=${WIN:-"$INPUT/../window"}
OUT=${BUILD:-"$INPUT/.build/lab"}
CC=${CC:-clang}; LINK=${LINK:-lld-link}; XORRISO=${XORRISO:-xorriso}
mkdir -p "$OUT/cd/EFI/BOOT";OUT=$(cd "$OUT" && pwd)
[ -f "$ROOT/src/efi.h" ] || { echo 'Set PROJECT_ROOT to an inh Desk M2.1+ source tree.' >&2; exit 2; }
for f in "$INPUT"/hid.c "$INPUT"/hid_wm.c "$INPUT"/usb_boot.c "$INPUT"/xhci_boot.c "$WIN"/wm.c "$WIN"/raster.c "$ROOT"/src/mini_runtime.c "$INPUT"/tests/guest/lab.c; do
 "$CC" ${CPPFLAGS:-} --target=aarch64-pc-windows-msvc -std=c17 -O2 -Wall -Wextra -Werror -ffreestanding -fno-stack-protector -fno-builtin -mno-stack-arg-probe -mgeneral-regs-only -mstrict-align -I"$ROOT/src" -I"$INPUT" -I"$WIN" -c "$f" -o "$OUT/$(basename "$f" .c).obj"
done
"$CC" --target=aarch64-pc-windows-msvc -c "$INPUT/tests/guest/entry.S" -o "$OUT/entry.obj"
env -u LINK "$LINK" /machine:arm64 /subsystem:efi_application /entry:efi_main /nodefaultlib /dynamicbase /nxcompat /timestamp:0 "/out:$OUT/BOOTAA64.EFI" "$OUT"/*.obj
python3 "$ROOT/tools/make_fat.py" "$OUT/BOOTAA64.EFI" "$OUT/cd/EFI/BOOT/EFIBOOT.IMG"
export TZ=UTC LC_ALL=C SOURCE_DATE_EPOCH=1704067200
"$XORRISO" -as mkisofs -quiet -iso-level 3 -r -V INH_USB_LAB --modification-date=2024010100000000 --set_all_file_dates 2024010100000000 -c EFI/BOOT.CAT -e EFI/BOOT/EFIBOOT.IMG -no-emul-boot -boot-load-size 16384 -o "$OUT/input-lab.iso" "$OUT/cd"
(cd "$OUT" && sha256sum BOOTAA64.EFI input-lab.iso)
