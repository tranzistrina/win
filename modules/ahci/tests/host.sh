#!/bin/sh
set -eu
D=$(cd "$(dirname "$0")/.." && pwd);T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
cd "$D"
"${HOSTCC:-cc}" -std=c17 -O1 -g -Wall -Wextra -Wpedantic -Werror -fno-omit-frame-pointer -fsanitize=address,undefined -no-pie -I. ahci.c pci_ahci.c tests/host.c -o "$T/host"
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 "$T/host"
