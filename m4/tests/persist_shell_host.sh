#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
PYTHON=${PYTHON:-python3}
CC=${CC:-cc}
"$PYTHON" tools/make_guest.py "$T"
"$PYTHON" tools/make_fileprobe.py "$T/FILEPROB.EXE" "$T/fileprobe_data.h"
INC="-I$T -Isrc -Imodules/input -Imodules/app -Imodules/user_msg -Imodules/launcher -Imodules/usergdi -Imodules/persist -Imodules/fat -Imodules/fileapi -Imodules/resapi -Imodules/ne -Imodules/x86 -Imodules/win16 -Imodules/window -Imodules/tasking"
"$CC" -std=c11 -O2 -Wall -Wextra -Werror ${CFLAGS:-} $INC src/shell.c src/m4_scratch.c modules/persist/persist.c tests/persist_shell_host.c modules/input/hid.c modules/input/hid_win16.c modules/ne/ne.c modules/ne/ne_resources.c modules/x86/x86.c modules/win16/memory.c modules/win16/local.c modules/win16/objects.c modules/win16/dispatch.c modules/window/wm.c modules/window/raster.c modules/tasking/task.c modules/app/app.c modules/launcher/launcher.c modules/user_msg/ui16.c modules/user_msg/user_msg.c modules/usergdi/usergdi.c modules/fat/w31fat.c modules/fat/ram_device.c modules/fileapi/w16file.c modules/resapi/resapi.c -o "$T/render"
"$CC" -std=c11 -O2 -Wall -Wextra -Werror ${CFLAGS:-} $INC src/m4_scratch.c modules/persist/persist.c modules/fat/w31fat.c modules/fat/ram_device.c tests/persist_storage.c -o "$T/storage"
"$PYTHON" modules/persist/make_disk.py "$T/original.img" --uuid 39332438-2dc0-4e49-8727-df53123eabc1
"$T/storage" "$T/original.img"
"$T/render" save "$T/original.img" "$T/committed.img"
"$T/render" restore "$T/committed.img" "$T/restored.img"
"$T/render" readonly "$T/committed.img" "$T/readonly.img"
"$T/render" fail "$T/original.img" "$T/failed.img"
"$PYTHON" - "$T" <<'PY'
from pathlib import Path
import sys
t=Path(sys.argv[1])
b=(t/'original.img').read_bytes()
(t/'wrong.img').write_bytes(b'X'+b[1:])
assert (t/'committed.img').read_bytes()==(t/'readonly.img').read_bytes()==(t/'restored.img').read_bytes()
PY
"$T/render" wrong "$T/wrong.img" "$T/refused.img"
cmp "$T/wrong.img" "$T/refused.img"
