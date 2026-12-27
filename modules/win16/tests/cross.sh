#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
build="${OUT:-build}/cross"; mkdir -p "$build"
cc=${CLANG:-clang}; elf_link=${LLD:-ld.lld}; pe_link=${LLDLINK:-lld-link}
flags="-std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -ffreestanding -fno-builtin -fno-stack-protector -mgeneral-regs-only -mstrict-align -I. -Ifreestanding"
files="memory local objects dispatch tests/arm_probe"
for f in $files;do
 b=$(basename "$f")
 "$cc" --target=aarch64-none-elf $flags -c "$f.c" -o "$build/$b.o"
 "$cc" --target=aarch64-pc-windows-msvc $flags -mno-stack-arg-probe -c "$f.c" -o "$build/$b.obj"
done
"$cc" --target=aarch64-none-elf -c tests/arm_probe.S -o "$build/entry.o"
"$elf_link" --no-undefined -T tests/arm_probe.ld "$build/entry.o" "$build/arm_probe.o" "$build/memory.o" "$build/local.o" "$build/objects.o" "$build/dispatch.o" -o "$build/probe.elf"
"$pe_link" /machine:arm64 /subsystem:efi_application /entry:w16_arm_probe /nodefaultlib /timestamp:0 "/out:$build/link-probe.efi" "$build/arm_probe.obj" "$build/memory.obj" "$build/local.obj" "$build/objects.obj" "$build/dispatch.obj"
test -z "$(nm -u "$build/probe.elf")"
readelf -h "$build/probe.elf" | grep -E 'Class:|Machine:'
file "$build/link-probe.efi"
printf '%s\n' 'PASS: standalone AArch64 ELF and AArch64 PE/COFF linked without libc or default libraries (PE is link-only).'
