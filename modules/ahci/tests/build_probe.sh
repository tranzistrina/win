#!/bin/sh
set -eu
here=$(CDPATH= cd -- "$(dirname "$0")" && pwd); root=$(dirname "$here")
out=${1:?Usage: build_probe.sh OUTPUT_DIRECTORY}
mkdir -p "$out"; out=$(cd "$out" && pwd)
tmp=$(mktemp -d "$out/build.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
CC=${CC:-clang}; LINKER=${LINK:-lld-link}; unset LINK; XORRISO=${XORRISO:-xorriso}
MAIN="$here/probe.c"
if [ "${OPTICAL_ONLY:-0}" = 1 ]; then
 : "${LAUNCHER_MODULES:?optical-only probe needs the launcher module bundle}"; MAIN="$here/fusion.c"
fi
set -- "$root/ahci.c" "$root/pci_ahci.c" "$MAIN"
I=""; M=${LAUNCHER_MODULES:-}
if [ -n "$M" ]; then
 I="-DAH_LAUNCHER_TEST -I$M/iso9660 -I$M/launcher_iso -I$M/launcher/src -I$M/app -I$M/ne -I$M/x86 -I$M/win16 -I$M/tasking/src -I$M/fat/include"
 set -- "$@" "$M/launcher_iso/launcher_iso.c" "$M/launcher_iso/tests/probe.c" "$M/iso9660/iso9660.c" "$M/launcher/src/launcher.c" "$M/app/app.c" "$M/ne/ne.c" "$M/x86/x86.c" "$M/win16/memory.c" "$M/win16/local.c" "$M/win16/objects.c" "$M/win16/dispatch.c" "$M/tasking/src/task.c" "$M/fat/src/w31fat.c"
fi
j=0; for file do
 j=$((j+1))
 "$CC" ${CPPFLAGS:-} $I --target=aarch64-pc-windows-msvc -std=c17 -O2 -Wall -Wextra -Werror -ffreestanding -fno-stack-protector -fno-builtin -mno-stack-arg-probe -mgeneral-regs-only -mstrict-align -I"$root" -c "$file" -o "$tmp/src-$j.obj"
done
"$LINKER" /machine:arm64 /subsystem:efi_application /entry:efi_main /nodefaultlib /dynamicbase /nxcompat /timestamp:0 /filealign:512 /opt:ref /opt:icf "/out:$tmp/BOOTAA64.EFI" "$tmp"/*.obj
mkdir -p "$tmp/cd/EFI/BOOT"; cp "$tmp/BOOTAA64.EFI" "$tmp/cd/EFI/BOOT/BOOTAA64.EFI"
if [ -n "$M" ]; then
 mkdir -p "$tmp/cd/APPS"; python3 "$M/ne/examples/make_probe.py" "$tmp/cd/APPS/PROBE.EXE"
 printf '%s\n' 'Original fixture' > "$tmp/cd/APPS/README.TXT"
fi
python3 "$here/make_fat.py" "$tmp/BOOTAA64.EFI" "$tmp/cd/EFI/EFIBOOT.IMG"
python3 - "$tmp/cd/PROBE.BIN" <<'PY'
from pathlib import Path
import sys
Path(sys.argv[1]).write_bytes(bytes((n*19+(n>>8)*7+0x73)&255 for n in range(4096)))
PY
export TZ=UTC LC_ALL=C SOURCE_DATE_EPOCH=1704067200
"$XORRISO" -as mkisofs -quiet -iso-level 3 -r -V INH_AHCI_PROBE --modification-date=2024010100000000 --set_all_file_dates 2024010100000000 -c EFI/BOOT.CAT -e EFI/EFIBOOT.IMG -no-emul-boot -boot-load-size 16384 -o "$out/ahci-probe.iso" "$tmp/cd"
cp "$tmp/BOOTAA64.EFI" "$out/"
