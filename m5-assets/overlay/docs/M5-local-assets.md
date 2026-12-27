# M5 optional local artwork renderer

The default M5 build remains the clean independent GUI. The explicitly selected
optional path accepts a C table from the local asset extractor. No Windows
program, resource archive, artwork or font ships in this source-only overlay.
Keep the generated header **outside the checkout**, and always choose a distinct
private output directory. The private firmware/ISO embeds the selected data:
only share it if the rights holder permits redistribution and all notices are
preserved. The header is C source, not a sandbox: build only with trusted,
extractor-generated input. Do not pass an arbitrary downloaded C header.

```
LOCAL_ASSET_HEADER=/absolute/path/private_assets.h sh tools/build.sh out-private
```

Supported image slots: IC_FOLDER, IC_FILES, IC_NOTES, IC_GRAPHICS, IC_MESSAGE,
IC_BITS, IC_DECIMAL, IC_INFO, IC_FILE, IC_CLOCK, IC_CALC, IC_PROGRAMS; 32×32
aspect-preserving nearest-neighbor cells. Missing/invalid slots keep original art.
CURSOR_ARROW preserves source dimensions, hotspot and AND/XOR/invert semantics.
TOOLBAR_DRIVE (15×9), TOOLBAR_OPEN/REFRESH (12×12) resize into existing controls.
DESKTOP_BITMAP is tiled at native size, or fitted to the logical canvas if large.
SHELL_FONT and GUEST_FONT use selected bitmap glyphs normalized to existing
layout (max 8×11/8 advance and 5×7/6 advance respectively); absent glyphs keep
original font. These are imports of asset pixels, not original window-manager
source or a pixel-perfect reconstruction of every original UI feature.

Bounds, declared pixel count, dimensions, hotspot, AND mask values, 24-bit
pixel range and font widths/rows are validated. The raster intersects actual
canvas clipping, orientation and stride; malformed/missing assets fail closed
and never replace the independent original art. The generated static table must
accurately declare the storage arrays; C cannot verify arbitrary pointer bounds.
A separate default build must match the frozen public M5 byte-for-byte.

Optical builds with authorized redistributable assets can include their exact
license and source provenance by additionally setting absolute `LOCAL_ASSET_NOTICE`.
The build copies it to `ASSETS-NOTICE.TXT` inside the ISO. Local asset raw-disk
builds are deliberately refused until notices are carried on the disk image too.
Optional File Manager-specific bitmap cells are `TOOLBAR_DRIVE_APPS`,
`TOOLBAR_DRIVE_DATA` (16×9), `TOOLBAR_DIR_OPEN`, `TOOLBAR_DIR_CLOSED`,
`TOOLBAR_FILE_APP`, and `TOOLBAR_FILE_DOC` (16×16). Missing cells fall back to
original code or generic toolbar slots. These names represent actual UI roles,
not invented mappings to unrelated source artwork.

## Verified official MIT WinFile variant

The optional licensed asset set uses official Microsoft repository
https://github.com/microsoft/winfile/tree/original_plus at immutable commit
`b25c3426d88858b7612cc25fedfbe63d4649e305` (MIT). It contains no Windows 3.1
operating system, proprietary source, font, or cursor. Its independent extractor
package includes source assets, exact crop and SHA-256 manifest, and Microsoft
MIT notice. Only File Manager assets are changed; default original art remains
for all other software. Do not describe this as an exact Windows 3.1 or NT3.1 GUI.

Tested image hashes:
```
22035a76d365baf92bd067aed5c0f074537060b3b5b6baf119c0626aa1db6145  inh-desk-arm64.iso
35cf72a1b0880f647c81b982818ec049f2bae6e72af38329b8916a6d3bdebcc0  BOOTAA64.EFI
```

Real ARM64 optical boot with QEMU and xHCI actual keyboard/mouse verifies 2,336
individual rendered pixels across seven official slot images (drive, directory,
file rows and complete File Manager icon), plus original Calculator fallback
identical to public M5. Full layered interaction and genuine original Win16 NE
Notes, Calculator and Clock behavior completed with safe IRQ/SATA teardown.
Exact Microsoft MIT notice/provenance extracted from ISO, byte-compared:
`494e21e4ce065ad8d02b2d499f152b0c6b0f5dfaa481ffe8a63abeb3a4dc4aca`.
The ordinary M5 output remains byte-identical to frozen public SHA fc642c78...
No claim is made of Mac/Fusion acceptance until the parent verifies that image.

```
LOCAL_ASSET_HEADER=/absolute/official/private_assets.h \
LOCAL_ASSET_NOTICE=/absolute/official/WINFILE-MIT-NOTICE.TXT \
sh tools/build.sh out-winfile-mit
python3 tests/qemu_winfile_mit.py --iso out-winfile-mit/inh-desk-arm64.iso \
  --asset-table /absolute/official/private_assets.h \
  --baseline-home evidence/classic-reference/01-home.png \
  --out evidence/winfile-mit
```

## Independent synthetic opt-in acceptance

A fully synthetic table from the extractor (not Microsoft artwork), SHA-256
`c71d69588bcf55f98930a7679edc1522524304196bbd6b71661c5a8d28ef2277`, exercised
additional paths: tiled wallpaper exact colors, imported Calculator icon and
transparent quadrant, drive toolbar bitmap, shell font title glyph changes,
real USB cursor exact hotspot and AND/XOR/invert pixels, unchanged unmapped Notes
icon. The full optical desktop test passed all application/clean-exit checks.
Synthetic image SHA `a661656712244aeee57f69fb71bfd8c2d367274fb61385926dcae50920447ab5`;
this is a testing artifact, not the public official asset variant. See
`evidence/local-assets-synthetic-retry` and `synthetic-final-qemu-retry.log`.
The first visual run used an earlier expected cursor fixture palette and failed
that assertion; the exact unchanged generated fixture/ISO was retested against
its actual palette and passed. Host test `sh tests/test_local_assets.sh` also
passed with ASan/UBSan (LeakSanitizer disabled for sandbox restrictions).
