#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
B=${1:-build}/optical; M=..
: "${DESK_ROOT:?set DESK_ROOT to the original inh Desk checkout containing src/efi.h and tools/make_fat.py}"
D=$(cd "$DESK_ROOT" && pwd)
C=${CLANG:-clang}; L=${LLD_LINK:-lld-link}; X=${XORRISO:-xorriso}
mkdir -p "$B/obj" "$B/tree/EFI/BOOT" "$B/tree/APPS"
F="${ARM_CPPFLAGS:-} --target=aarch64-pc-windows-msvc -std=c11 -O2 -Wall -Wextra -Werror -pedantic -ffreestanding -fno-builtin -mno-stack-arg-probe -fno-stack-protector -mgeneral-regs-only -mstrict-align -I. -Itests -I$D/src -I$M/app -I$M/ne -I$M/x86 -I$M/win16 -I$M/tasking/src"
objects=""
for file in iso9660.c iso_blockio.c tests/probe.c tests/efi_probe.c "$D"/src/mini_runtime.c "$M"/app/app.c "$M"/ne/ne.c "$M"/x86/x86.c "$M"/win16/memory.c "$M"/win16/local.c "$M"/win16/objects.c "$M"/win16/dispatch.c "$M"/tasking/src/task.c; do
   obj="$B/obj/$(basename "$file" .c).obj"; "$C" $F -c "$file" -o "$obj"; objects="$objects $obj"
done
"$L" /machine:arm64 /subsystem:efi_application /entry:efi_main /nodefaultlib /dynamicbase /nxcompat /timestamp:0 /filealign:512 /opt:ref /opt:icf "/out:$B/tree/EFI/BOOT/BOOTAA64.EFI" $objects
python3 "$D/tools/make_fat.py" "$B/tree/EFI/BOOT/BOOTAA64.EFI" "$B/tree/EFI/EFIBOOT.IMG"
python3 "$M/ne/examples/make_probe.py" "$B/tree/APPS/PROBE.EXE"
"$X" -as mkisofs -quiet -iso-level 3 -r -V INH_ISO_PROBE --modification-date=2024010100000000 --set_all_file_dates 2024010100000000 -c EFI/BOOT.CAT -e EFI/EFIBOOT.IMG -no-emul-boot -boot-load-size 16384 -o "$B/iso-probe-arm64.iso" "$B/tree"
python3 tests/optical_run.py "$B/iso-probe-arm64.iso" "$B"
