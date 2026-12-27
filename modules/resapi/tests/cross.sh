#!/bin/sh
set -eu
cd "$(dirname "$0")/..";d="${OUT:-build}/cross";mkdir -p "$d"
c=${CLANG:-clang}; l=${LLD:-ld.lld}; pe=${LLDLINK:-lld-link}
flags="-std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -ffreestanding -fno-builtin -fno-stack-protector -mgeneral-regs-only -mstrict-align -I../win16/freestanding"
files="resapi ../ne/ne ../win16/memory ../win16/local ../win16/objects ../win16/dispatch tests/fixture tests/arm"
elfobjs="" peobjs=""
for f in $files;do
 b=$(basename "$f")
 "$c" --target=aarch64-none-elf $flags -c "$f.c" -o "$d/$b.o"
 "$c" --target=aarch64-pc-windows-msvc $flags -mno-stack-arg-probe -c "$f.c" -o "$d/$b.obj"
 elfobjs="$elfobjs $d/$b.o";peobjs="$peobjs $d/$b.obj"
done
"$c" --target=aarch64-none-elf -c tests/entry.S -o "$d/entry.o"
"$l" --no-undefined -T tests/probe.ld "$d/entry.o" $elfobjs -o "$d/probe.elf"
"$pe" /machine:arm64 /subsystem:efi_application /entry:res_arm_probe /nodefaultlib /timestamp:0 "/out:$d/link-probe.efi" $peobjs
test -z "$(nm -u "$d/probe.elf")"
readelf -h "$d/probe.elf" | grep -E 'Class:|Machine:'
file "$d/link-probe.efi"
printf '%s\n' 'RESAPI ARM64 ELF/PE LINK PASS (PE link-only; no runtime libraries)'
