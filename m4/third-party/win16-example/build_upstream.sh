#!/bin/sh
# Local reproducibility recipe. No source modification, no publishing.
set -eu
cd "$(dirname "$0")"
repo=https://github.com/TransmissionZero/Win16-Example-Application.git
tag=rel/v1.4
commit=38921f05e442af20e52b253c714500ada0eccd68
release=https://github.com/open-watcom/open-watcom-v2/releases/download/2026-12-05-Build/open-watcom-2_0-c-linux-x64
installer_sha=edfa16747c02fa962dca1489dde2233257c93182b46dc1dbf42a6ea1492f74ad
ROOT=$(pwd)
SOURCE=${SOURCE:-"$ROOT/upstream"}
WATCOM=${WATCOM:-"$ROOT/watcom"}
BUILD=${BUILD:-"$ROOT/build-local"}
if [ ! -d "$SOURCE/.git" ]; then git clone --depth 1 --branch "$tag" "$repo" "$SOURCE"; fi
test "$(git -C "$SOURCE" rev-parse HEAD)" = "$commit"
git -C "$SOURCE" diff --exit-code
git -C "$SOURCE" diff --cached --exit-code
if [ ! -x "$WATCOM/binl64/wcc" ]; then
  installer="$ROOT/watcom-linux-x64"
  curl -fL "$release" -o "$installer"
  printf '%s  %s\n' "$installer_sha" "$installer"|sha256sum -c
  mkdir -p "$WATCOM"
  unzip -q "$installer" -d "$WATCOM"
  find "$WATCOM/binl64" -maxdepth 1 -type f -exec chmod a+x {} +
fi
test -x "$WATCOM/binl64/wcc"
# Even a caller-supplied preinstalled compiler must match the pinned asset.
(cd "$WATCOM" && sha256sum -c <<'HASHES'
63c33bc9f01cffb262c038b20817d0aabc163db2c3f3c2c3da6be33b6ed62b06  binl64/wcc
c322d34b7d3ff97957a804a29b4d13a88bb90500699b64c566300d88db429e11  binl64/wlink
ff0c5580720e3deb033d10dc4d5faebf0ca8663a18f88457ab38bdc6eb1f063e  binl64/wrc
4cd37339481939b4b621f84cb7179d35b79935421d9223082ec2ade8ec05d02d  lib286/win/clibs.lib
fa31b73f142358967a8cb0f650c5a168a6fdf4ffaf376ab1120143d1477201c0  lib286/win/windows.lib
HASHES
)
export WATCOM
export PATH="$WATCOM/binl64:$PATH" INCLUDE="$WATCOM/h:$WATCOM/h/win"
mkdir -p "$BUILD"; cd "$BUILD"
# Preserve exact upstream contents while allowing the DOS project to compile on
# a case-sensitive filesystem. Dir entries, never source contents, are adapted.
for f in "$SOURCE"/*.[ch] "$SOURCE"/*.rc "$SOURCE"/*.ico; do
  b=$(basename "$f")
  ln -sf "$f" "$b"
  lower=$(printf '%s' "$b"|tr '[:upper:]' '[:lower:]')
  if [ "$lower" != "$b" ]; then ln -sf "$f" "$lower"; fi
done
for s in WinMain.c MainWnd.c AboutDlg.c; do
  wcc -bt=windows -ms -od -zw -fpi -i="$WATCOM/h" -i="$WATCOM/h/win" -i=. -fo="$(basename "$s" .c).obj" "$s"
done
wlink system windows option quiet option map=Win16App.map option stack=4096 option heapsize=1024 name Win16App.exe file WinMain.obj,MainWnd.obj,AboutDlg.obj export MAINWNDPROC,ABOUTDIALOGPROC
wrc -q -bt=windows -i="$WATCOM/h" -i="$WATCOM/h/win" -i=. Resource.rc Win16App.exe
git -C "$SOURCE" diff --exit-code
git -C "$SOURCE" diff --cached --exit-code
sha256sum Win16App.exe "$WATCOM/binl64/wcc" "$WATCOM/binl64/wlink" "$WATCOM/binl64/wrc" "$WATCOM/lib286/win/clibs.lib" "$WATCOM/lib286/win/windows.lib"
file Win16App.exe
