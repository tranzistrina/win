#!/bin/sh
# Example using a previously provisioned Clang/QEMU environment; edit paths for your own host.
# Normal builds simply call tools/build.sh with installed tools.
set -eu
T=${TOOL_ROOT:-/workspace/shared/win-arm64-tools/sys}
export LD_LIBRARY_PATH="$T/usr/lib/x86_64-linux-gnu"
export PATH="$T/usr/bin:$PATH"
export CC=clang-19 LINK=lld-link-19 XORRISO=xorriso
export CPPFLAGS="-resource-dir=${CLANG_RESOURCE_DIR:?set CLANG_RESOURCE_DIR to Clang's builtin freestanding headers}"
exec "$(dirname "$0")/build.sh" "$@"
