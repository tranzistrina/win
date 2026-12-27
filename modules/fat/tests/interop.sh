#!/bin/sh
# No raw disks. mtools/dosfstools act exclusively on freshly created test files.
set -eu
bin=$(realpath "$1")
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
"$bin" --fixtures "$tmp"
for bits in 12 16; do
    img="$tmp/fat$bits.img"
    fsck.fat -n "$img"
    mcopy -i "$img" ::/WORK/SUB/CHECK.DAT "$tmp/read$bits.bin"
    cmp "$tmp/payload.bin" "$tmp/read$bits.bin"
    mmd -i "$img" ::/EXTERNAL
    mcopy -i "$img" "$tmp/payload.bin" ::/EXTERNAL/REPLY.BIN
    "$bin" --import "$img" /EXTERNAL/REPLY.BIN
    # Fresh independent format and nested files; the core does not consume any
    # geometry/sector offsets supplied by the test fixture generator.
    q="$tmp/independent$bits.img"
    if [ "$bits" = 12 ]; then size=1440; else size=32768; fi
    mkfs.fat -F "$bits" -C "$q" "$size" >/dev/null
    mmd -i "$q" ::/EXTERNAL
    mcopy -i "$q" "$tmp/payload.bin" ::/EXTERNAL/REPLY.BIN
    "$bin" --import "$q" /EXTERNAL/REPLY.BIN
done
printf 'PASS both FAT types: fsck.fat read-only, mcopy export/import, mkfs.fat independent formats\n'
