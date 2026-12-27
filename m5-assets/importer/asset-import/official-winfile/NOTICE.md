# Official Microsoft WinFile artwork (MIT)

These three unmodified input files are from Microsoft's open-source
[Windows File Manager](https://github.com/microsoft/winfile) tag
[original_plus](https://github.com/microsoft/winfile/tree/original_plus), exact
commit [b25c3426d88858b7612cc25fedfbe63d4649e305](https://github.com/microsoft/winfile/tree/b25c3426d88858b7612cc25fedfbe63d4649e305).
Original-plus is based on the historical NT4-era File Manager, **not** a
complete or exact Windows 3.1/NT3.1 asset collection. No assets from a closed
Windows distribution or third-party archive were obtained.

Source path copies:
- `src/winfile.ico` -> `assets/winfile.ico`
- `src/wfdir.ico` -> `assets/wfdir.ico`
- `src/wbbitmap.bmp` -> `assets/wbbitmap.bmp`

Copyright (c) Microsoft Corporation. All rights reserved. MIT. The exact
upstream LICENSE is included in this directory; retain that copyright notice
and permission text in every distributed copy of these resources or derivative
arrays/combined images. Project code has its own MIT LICENSE. Generic private
pack warnings apply to user-supplied assets; **only this verified MIT pack**
may be publicly distributed under its separate license. Reproducing this pack
does not authorize publishing any other files supplied to the importer.

Exact mapping from upstream definitions:
- `IC_FILES`: winfile.ico 32x32 4bpp entry 2.
- `IC_FOLDER`: wfdir.ico 32x32 4bpp entry 2.
- `TOOLBAR_DIR_OPEN`: wbbitmap.bmp (112,0,16,16), BM_IND_OPEN=7.
- `TOOLBAR_DIR_CLOSED`: (80,0,16,16), BM_IND_CLOSE=5.
- `TOOLBAR_FILE_APP`: (0,0,16,16), BM_IND_APP=0.
- `TOOLBAR_FILE_DOC`: (16,0,16,16), BM_IND_DOC=1.
- `TOOLBAR_DRIVE_APPS`: (0,46,16,9), CD icon, used for application media.
- `TOOLBAR_DRIVE_DATA`: (69,46,16,9), RAM-drive icon, used for in-memory data.

File glyph size and offsets: `src/winfile.h` defines FILES_WIDTH/HEIGHT,
MINIDRIVE_WIDTH/HEIGHT, DRIVES_WIDTH/HEIGHT and BM_IND constants.
`src/wfinit.c` GetDriveOffset gives CD col0, RAM col3 (23px columns).
`src/tbar.c` draws mini drives at y=2*dyFolder+dyDriveBitmap=46.
Explicit crop transform and green/magenta source color-key removal only,
with exact remaining pixels and legacy icon masks. No other Microsoft icons,
fonts, cursors, wallpaper or application images are implied.

From the importer root:

    (cd official-winfile && sha256sum -c SHA256SUMS)
    python3 asset_import.py pack official-winfile/mapping.json --out official-local --ack-local-only --previews

Expected generated-header SHA-256:
`8884f238d7a9b2da190a56629b78bc5ccde582e1f8f98a3d5cc0382df47732d5`.
See `generated-manifest.json` for the conversion provenance, crop and per-resource
hashes. When embedding in a publicly distributed binary, include this asset
notice and exact upstream LICENSE in accompanying third-party notices.
