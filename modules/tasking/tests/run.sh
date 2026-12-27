#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
TMP=$(mktemp -d); trap 'rm -rf "$TMP"' EXIT
CC=${CC:-cc}
"$CC" -std=c11 -O2 -Wall -Wextra -Werror -pedantic -I"$ROOT/src" "$ROOT/src/task.c" "$ROOT/tests/test_task.c" -o "$TMP/test"
"$TMP/test"
"$CC" -std=c11 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Werror -pedantic -I"$ROOT/src" "$ROOT/src/task.c" "$ROOT/tests/test_task.c" -o "$TMP/test-san"
ASAN_OPTIONS=detect_leaks=0 "$TMP/test-san"
