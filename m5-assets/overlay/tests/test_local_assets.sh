#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
cp tests/synthetic_asset_consumer.h "$T/local_asset_user.h"
${CC:-cc} -std=c11 -O2 -Wall -Wextra -Werror -DINH_LOCAL_ASSETS ${CFLAGS:-} -I"$T" -Isrc -Imodules/window tests/test_local_assets.c modules/window/wm.c modules/window/raster.c -o "$T/consumer"
"$T/consumer"
