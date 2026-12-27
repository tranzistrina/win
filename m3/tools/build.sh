#!/bin/sh
# Build the unsigned AArch64 application, removable-media filesystem, and optical ISO.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
OUT=${1:-"$ROOT/out"}
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
TMP=$(mktemp -d "$OUT/.build.XXXXXX")
trap 'rm -rf "$TMP"' 0
umask 022
export TZ=UTC LC_ALL=C SOURCE_DATE_EPOCH=1704067200
DESKFLAGS="${DESKFLAGS:-}"
CC=${CC:-clang-19}; LINK_TOOL=${LINK_TOOL:-${LINK:-lld-link-19}}; unset LINK; XORRISO=${XORRISO:-xorriso}; PYTHON=${PYTHON:-python3}
if [ "${ALLOW_OTHER_TOOLS:-0}" != 1 ]; then
 "$CC" --version | head -1 | grep -Eq 'clang version 19\.1\.7([[:space:]]|$)' || { echo 'Required: clang 19.1.7' >&2; exit 1; }
 "$LINK_TOOL" --version | grep -Eq 'LLD 19\.1\.7([[:space:]]|$)' || { echo 'Required: LLD 19.1.7' >&2; exit 1; }
 "$XORRISO" -version 2>/dev/null | grep -Eq '^xorriso (version[[:space:]]*:[[:space:]]*)?1\.5\.6$' || { echo 'Required: xorriso 1.5.6' >&2; exit 1; }
fi
(
 cd "$ROOT"
 "$PYTHON" tools/make_guest.py "$TMP"
 "$PYTHON" tools/make_fileprobe.py "$TMP/FILEPROB.EXE" "$TMP/fileprobe_data.h"
 INC="-I$TMP -Isrc -Imodules/ahci -Imodules/iso9660 -Imodules/launcher_iso -Imodules/input -Imodules/app -Imodules/user_msg -Imodules/launcher -Imodules/usergdi -Imodules/fat -Imodules/fileapi -Imodules/resapi -Imodules/ne -Imodules/x86 -Imodules/win16 -Imodules/window -Imodules/tasking"
 FLAGS="${CPPFLAGS:-} --target=aarch64-pc-windows-msvc -std=c17 -O2 -Wall -Wextra -Werror -ffreestanding -fno-stack-protector -fno-builtin -mno-stack-arg-probe -mgeneral-regs-only -mstrict-align $DESKFLAGS $INC"
 for f in src/kernel.c src/m3_sata.c modules/ahci/ahci.c modules/ahci/pci_ahci.c modules/iso9660/iso9660.c modules/launcher_iso/launcher_iso.c src/m23_bind.c modules/input/hid.c modules/input/hid_win16.c modules/input/usb_boot.c modules/input/xhci_boot.c src/shell.c src/mini_runtime.c modules/ne/ne.c modules/ne/ne_resources.c modules/x86/x86.c modules/win16/memory.c modules/win16/local.c modules/win16/objects.c modules/win16/dispatch.c modules/window/wm.c modules/window/raster.c modules/tasking/task.c modules/app/app.c modules/launcher/launcher.c modules/user_msg/user_msg.c modules/usergdi/usergdi.c modules/fat/w31fat.c modules/fat/ram_device.c modules/fileapi/w16file.c modules/resapi/resapi.c; do
    "$CC" $FLAGS -c "$f" -o "$TMP/$(basename "$f" .c).obj"
 done
 "$CC" --target=aarch64-pc-windows-msvc -c src/enter.S -o "$TMP/enter.obj"
 "$CC" --target=aarch64-pc-windows-msvc -c src/gic_probe.S -o "$TMP/gic_probe.obj"
 "$CC" --target=aarch64-pc-windows-msvc -c src/vectors.S -o "$TMP/vectors.obj"
)
"$LINK_TOOL" /machine:arm64 /subsystem:efi_application /entry:efi_main /nodefaultlib /dynamicbase /nxcompat /timestamp:0 /filealign:512 /opt:ref /opt:icf "/out:$TMP/BOOTAA64.EFI" "$TMP"/*.obj
mkdir -p "$TMP/cd/EFI/BOOT" "$TMP/cd/APPS"
cp "$TMP/GDITEST.EXE" "$TMP/FILEPROB.EXE" "$ROOT/modules/user_msg/fixtures/MSGDEMO.EXE" "$TMP/cd/APPS/"
cp "$ROOT/modules/x86/fixtures/BITS.EXE" "$ROOT/modules/x86/fixtures/DECI.EXE" "$TMP/cd/APPS/"
cp "$TMP/BOOTAA64.EFI" "$TMP/cd/EFI/BOOT/BOOTAA64.EFI"
"$PYTHON" "$ROOT/tools/make_fat.py" "$TMP/BOOTAA64.EFI" "$TMP/cd/EFI/EFIBOOT.IMG"
printf '%s\n' 'inh Desk M3 Core: dedicated QEMU xHCI keyboard drives an original Win16 NE application after native TTBR0 handoff with architectural GIC timer IRQs.' 'Boot from this medium in an ARM64 UEFI virtual machine with Secure Boot off.' 'Original NE applications are read from the optical disc via native AHCI. A volatile FAT12 volume is used solely for scratch file I/O.' 'This unsigned optical image contains no historical Windows or IBM software.' > "$TMP/cd/README.TXT"
"$XORRISO" -as mkisofs -quiet -iso-level 3 -r -V INH_DESK_01 -A 'inh Desk' -publisher 'inh Desk contributors' -p 'inh Desk build' --modification-date=2024010100000000 --set_all_file_dates 2024010100000000 -c EFI/BOOT.CAT -e EFI/EFIBOOT.IMG -no-emul-boot -boot-load-size 16384 -o "$TMP/inh-desk-arm64.iso" "$TMP/cd"
cp "$TMP/inh-desk-arm64.iso" "$OUT/inh-desk-arm64.iso"
cp "$TMP/BOOTAA64.EFI" "$OUT/BOOTAA64.EFI"
"$PYTHON" - "$OUT" <<'PY'
from pathlib import Path
from hashlib import sha256
import sys
d=Path(sys.argv[1])
s=''.join(sha256((d/f).read_bytes()).hexdigest()+'  '+f+'\n' for f in ('inh-desk-arm64.iso','BOOTAA64.EFI'))
(d/'SHA256SUMS').write_text(s,encoding='ascii');print(s,end='')
PY

