#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
PYTHON=${PYTHON:-python3}
CC=${CC:-cc}
"$PYTHON" tools/make_guest.py "$T"
"$PYTHON" tools/make_fileprobe.py "$T/FILEPROB.EXE" "$T/fileprobe_data.h"
INC="-I$T -Isrc -Imodules/iso9660 -Imodules/launcher_iso -Imodules/input -Imodules/app -Imodules/user_msg -Imodules/launcher -Imodules/usergdi -Imodules/fat -Imodules/fileapi -Imodules/resapi -Imodules/ne -Imodules/x86 -Imodules/win16 -Imodules/window -Imodules/tasking"
"$CC" -std=c11 -O2 -Wall -Wextra -Werror ${CFLAGS:-} $INC src/guest.c modules/iso9660/iso9660.c modules/launcher_iso/launcher_iso.c tests/host_render.c tests/host_provider.c modules/input/hid.c modules/input/hid_win16.c modules/ne/ne.c modules/ne/ne_resources.c modules/x86/x86.c modules/win16/memory.c modules/win16/local.c modules/win16/objects.c modules/win16/dispatch.c modules/window/wm.c modules/window/raster.c modules/tasking/task.c modules/app/app.c modules/launcher/launcher.c modules/user_msg/user_msg.c modules/user_msg/boot_demo.c modules/usergdi/usergdi.c modules/fat/w31fat.c modules/fat/ram_device.c modules/fileapi/w16file.c modules/resapi/resapi.c -o "$T/render"
"$T/render" "${1:-tests/guest-reference.ppm}" "${2:?ISO path required}"
