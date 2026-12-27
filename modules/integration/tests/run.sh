#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
M=$(dirname "$ROOT")
cd "$ROOT"; mkdir -p evidence
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
CC=${CC:-cc}
# Test own modules, never execute a proprietary binary.
set -- -std=c11 -O2 -Wall -Wextra -Werror -pedantic -I src -I "$M/ne" -I "$M/x86" -I "$M/win16" -I "$M/tasking/src" -I "$M/window" tests/test_integration.c "$M/ne/ne.c" "$M/x86/x86.c" "$M/win16/memory.c" "$M/win16/local.c" "$M/win16/objects.c" "$M/win16/dispatch.c" "$M/window/wm.c" "$M/window/raster.c" "$M/tasking/src/task.c"
"$CC" "$@" -o "$T/interop"; "$T/interop"
"$CC" "$@" -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -o "$T/interop-san"; ASAN_OPTIONS=detect_leaks=0 "$T/interop-san"
