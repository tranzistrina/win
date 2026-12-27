#!/bin/sh
# Build the unsigned AArch64 application, removable-media filesystem, and optical ISO.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
OUT=${1:-"$ROOT/out"}
[ ! -L "$OUT" ] || { echo "Refusing output-directory symlink" >&2; exit 1; }
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
TMP=$(mktemp -d "$OUT/.build.XXXXXX")
trap 'rm -rf "$TMP"' 0
umask 022
export TZ=UTC LC_ALL=C SOURCE_DATE_EPOCH=1704067200
DESKFLAGS="${DESKFLAGS:-}"
# Explicit operator-supplied generated header, never auto-discovered. Keep it
# outside this checkout and write private images only to explicit fresh output.
if [ -n "${LOCAL_ASSET_HEADER:-}" ]; then
 case "$LOCAL_ASSET_HEADER" in /*) ;; *) echo 'LOCAL_ASSET_HEADER must be an absolute generated header path' >&2; exit 1;; esac
 [ "$OUT" != "$ROOT/out" ] || { echo 'Choose a separate private output directory' >&2; exit 1; }
 [ -f "$LOCAL_ASSET_HEADER" ] && [ ! -L "$LOCAL_ASSET_HEADER" ] || { echo 'Missing or symlinked LOCAL_ASSET_HEADER' >&2; exit 1; }
 "${PYTHON:-python3}" - "$LOCAL_ASSET_HEADER" "$ROOT" <<'PYASSET'
from pathlib import Path
import sys
p,r=map(Path,sys.argv[1:]);p=p.resolve(strict=True);r=r.resolve(strict=True)
if r==p or r in p.parents: raise SystemExit('Keep local asset header outside source checkout')
if p.stat().st_size>67108864: raise SystemExit('LOCAL_ASSET_HEADER exceeds 64 MiB')
with p.open('rb') as f:
    if b'#define INH_PRIVATE_ASSETS_ENABLED 1' not in f.read(2048):raise SystemExit('Extractor-generated asset header required')
PYASSET
 cp "$LOCAL_ASSET_HEADER" "$TMP/local_asset_user.h"
 # Optional explicit redistribution notice (e.g. original Microsoft MIT
 # license and source provenance). Include it in the emitted optical image.
 if [ -n "${LOCAL_ASSET_NOTICE:-}" ]; then
  case "$LOCAL_ASSET_NOTICE" in /*) ;; *) echo 'LOCAL_ASSET_NOTICE must be absolute' >&2; exit 1;; esac
  [ -f "$LOCAL_ASSET_NOTICE" ] && [ ! -L "$LOCAL_ASSET_NOTICE" ] && [ "$(wc -c < "$LOCAL_ASSET_NOTICE")" -le 131072 ] || { echo 'Invalid asset notice' >&2; exit 1; }
  cp "$LOCAL_ASSET_NOTICE" "$TMP/ASSETS-NOTICE.TXT"
 else
  printf '%s\n' 'Operator-supplied local artwork table; no permission to redistribute is implied.' > "$TMP/ASSETS-NOTICE.TXT"
 fi
 DESKFLAGS="$DESKFLAGS -DINH_LOCAL_ASSETS"
 echo 'PRIVATE ASSET BUILD: contains operator-supplied artwork; do not redistribute without permission.' >&2
fi
BUILD_DISK="${BUILD_DISK:-0}"
if [ -n "${LOCAL_ASSET_HEADER:-}" ] && [ "$BUILD_DISK" = 1 ]; then echo 'Local asset integration currently emits optical ISO only (notice required on media)' >&2;exit 1;fi
DISK_SOURCE=
if [ "$BUILD_DISK" = 1 ]; then DESKFLAGS="$DESKFLAGS -DM4_DISK_BOOT"; DISK_SOURCE=src/m4_bootdisk.c; fi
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
 INC="-I$TMP -Imodules/persist -Imodules/persist_ahci -Imodules/persist/tests -Isrc -Imodules/ahci -Imodules/iso9660 -Imodules/launcher_iso -Imodules/input -Imodules/app -Imodules/user_msg -Imodules/launcher -Imodules/usergdi -Imodules/fat -Imodules/fileapi -Imodules/resapi -Imodules/ne -Imodules/x86 -Imodules/win16 -Imodules/window -Imodules/tasking"
 FLAGS="${CPPFLAGS:-} --target=aarch64-pc-windows-msvc -std=c17 -O2 -Wall -Wextra -Werror -ffreestanding -fno-stack-protector -fno-builtin -mno-stack-arg-probe -mgeneral-regs-only -mstrict-align $DESKFLAGS $INC"
 EXTRA=""
 case " $DESKFLAGS " in *" -DM4_QEMU_PERSIST_TEST "*) EXTRA="modules/persist_ahci/persist_ahci.c";; esac
 for f in $DISK_SOURCE src/kernel.c src/m4_sata_persist.c $EXTRA src/m3_sata.c modules/ahci/ahci.c modules/ahci/pci_ahci.c modules/iso9660/iso9660.c modules/launcher_iso/launcher_iso.c src/m23_bind.c modules/input/hid.c modules/input/hid_report.c modules/input/hid_win16.c modules/input/usb_boot.c modules/input/xh_multi.c src/shell.c src/m4_scratch.c modules/persist/persist.c src/mini_runtime.c modules/ne/ne.c modules/ne/ne_resources.c modules/x86/x86.c modules/win16/memory.c modules/win16/local.c modules/win16/objects.c modules/win16/dispatch.c modules/window/wm.c modules/window/raster.c modules/tasking/task.c modules/app/app.c modules/launcher/launcher.c modules/user_msg/ui16.c modules/user_msg/user_msg.c modules/usergdi/usergdi.c modules/fat/w31fat.c modules/fat/ram_device.c modules/fileapi/w16file.c modules/resapi/resapi.c; do
    "$CC" $FLAGS -c "$f" -o "$TMP/$(basename "$f" .c).obj"
 done
 "$CC" --target=aarch64-pc-windows-msvc -c src/enter.S -o "$TMP/enter.obj"
 "$CC" --target=aarch64-pc-windows-msvc -c src/gic_probe.S -o "$TMP/gic_probe.obj"
 "$CC" --target=aarch64-pc-windows-msvc -c src/vectors.S -o "$TMP/vectors.obj"
)
"$LINK_TOOL" /machine:arm64 /subsystem:efi_application /entry:efi_main /nodefaultlib /dynamicbase /nxcompat /timestamp:0 /filealign:512 /opt:ref /opt:icf "/out:$TMP/BOOTAA64.EFI" "$TMP"/*.obj
EXTERNAL="${EXTERNAL_WIN16_EXE:-}"
if [ -n "$EXTERNAL" ]; then
 "${HOST_CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror -I"$ROOT/modules/ne" "$ROOT/tools/validate_external_ne.c" "$ROOT/modules/ne/ne.c" -o "$TMP/validate-external"
 "$TMP/validate-external" "$EXTERNAL" "$TMP/WIN16APP.EXE"
 echo 'Local compatibility media only: a supplied external executable may have separate runtime license terms.'
fi
if [ "$BUILD_DISK" = 1 ]; then
 set -- --efi "$TMP/BOOTAA64.EFI" --out "$TMP/inh-desk-arm64.raw" \
  --app "$TMP/GDITEST.EXE" --app "$TMP/FILEPROB.EXE" --app "$ROOT/modules/user_msg/fixtures/MSGDEMO.EXE" \
  --app "$ROOT/modules/x86/fixtures/BITS.EXE" --app "$ROOT/modules/x86/fixtures/DECI.EXE" \
  --app "$ROOT/modules/user_msg/fixtures/NOTES.EXE" --app "$ROOT/modules/accessories/fixtures/CALC.EXE" --app "$ROOT/modules/accessories/fixtures/CLOCK.EXE"
 if [ -n "$EXTERNAL" ]; then set -- "$@" --external-app "$TMP/WIN16APP.EXE"; fi
 "$PYTHON" "$ROOT/tools/make_bootdisk.py" "$@"
 "$PYTHON" - "$TMP" "$OUT" <<'PYHASH'
from pathlib import Path
from hashlib import sha256
import shutil,sys
source,target=map(Path,sys.argv[1:])
names=('inh-desk-arm64.raw','BOOTAA64.EFI')
# Explicit new output files only; never overwrite, follow a destination
# symlink, or open a preexisting block device. Users should pick a new OUT.
if any((target/f).exists() or (target/f).is_symlink() for f in names+('SHA256SUMS',)):
 raise SystemExit('Refusing to overwrite: choose a fresh disk output directory')
for name in names:
 with (source/name).open('rb') as src,(target/name).open('xb') as dst:shutil.copyfileobj(src,dst)
s=''.join(sha256((target/f).read_bytes()).hexdigest()+'  '+f+'\n' for f in names)
with (target/'SHA256SUMS').open('x',encoding='ascii') as f:f.write(s)
print(s,end='')
PYHASH
 exit 0
fi
mkdir -p "$TMP/cd/EFI/BOOT" "$TMP/cd/APPS"
cp "$TMP/GDITEST.EXE" "$TMP/FILEPROB.EXE" "$ROOT/modules/user_msg/fixtures/MSGDEMO.EXE" "$TMP/cd/APPS/"
cp "$ROOT/modules/x86/fixtures/BITS.EXE" "$ROOT/modules/x86/fixtures/DECI.EXE" "$TMP/cd/APPS/"
cp "$ROOT/modules/user_msg/fixtures/NOTES.EXE" "$ROOT/modules/accessories/fixtures/CALC.EXE" "$ROOT/modules/accessories/fixtures/CLOCK.EXE" "$TMP/cd/APPS/"
if [ -n "$EXTERNAL" ]; then cp "$TMP/WIN16APP.EXE" "$TMP/cd/APPS/"; cp "$ROOT/third-party/win16-example/third-party/NOTICE.md" "$TMP/cd/EXTNOTICE.TXT"; fi
cp "$TMP/BOOTAA64.EFI" "$TMP/cd/EFI/BOOT/BOOTAA64.EFI"
"$PYTHON" "$ROOT/tools/make_fat.py" "$TMP/BOOTAA64.EFI" "$TMP/cd/EFI/EFIBOOT.IMG"
printf '%s\n' 'inh Desk M3 Core: dedicated QEMU xHCI keyboard drives an original Win16 NE application after native TTBR0 handoff with architectural GIC timer IRQs.' 'Boot from this medium in an ARM64 UEFI virtual machine with Secure Boot off.' 'Original NE applications are read from the optical disc via native AHCI. A volatile FAT12 volume is used solely for scratch file I/O.' 'This unsigned optical image contains no historical Windows or IBM software.' > "$TMP/cd/README.TXT"
if [ -n "${LOCAL_ASSET_HEADER:-}" ]; then
 cp "$TMP/ASSETS-NOTICE.TXT" "$TMP/cd/ASSETS-NOTICE.TXT"
 printf '%s\n' 'Optional operator-supplied artwork is embedded in this build. See ASSETS-NOTICE.TXT.' >> "$TMP/cd/README.TXT"
fi
"$XORRISO" -as mkisofs -quiet -iso-level 3 -r -V INH_DESK_01 -A 'inh Desk' -publisher 'inh Desk contributors' -p 'inh Desk build' --modification-date=2024010100000000 --set_all_file_dates 2024010100000000 -c EFI/BOOT.CAT -e EFI/EFIBOOT.IMG -no-emul-boot -boot-load-size 16384 -o "$TMP/inh-desk-arm64.iso" "$TMP/cd"
 "$PYTHON" - "$TMP" "$OUT" <<'PYHASH'
from pathlib import Path
from hashlib import sha256
import shutil,sys
source,target=map(Path,sys.argv[1:])
names=('inh-desk-arm64.iso','BOOTAA64.EFI')
if any((target/f).exists() or (target/f).is_symlink() for f in names+('SHA256SUMS',)):
 raise SystemExit('Refusing to overwrite: choose a fresh optical output directory')
for name in names:
 with (source/name).open('rb') as src,(target/name).open('xb') as dst:shutil.copyfileobj(src,dst)
s=''.join(sha256((target/f).read_bytes()).hexdigest()+'  '+f+'\n' for f in names)
with (target/'SHA256SUMS').open('x',encoding='ascii') as f:f.write(s)
print(s,end='')
PYHASH
