# Local Windows resource importer (inh-Desk ARM64)

Original Python 3.9+ source-only tool. No Windows executable is loaded,
emulated, installed, fetched, or executed. It only parses bytes in explicitly
named regular local files. The generated C arrays may become part of a **local**
ARM64 build. Supply only files you have rights to use for that purpose. Microsoft
Windows 3.1/NT 3.1 proprietary resource files and installation media are **not**
included. This tool neither accepts ISO archives nor extracts installation
media/CABs; give it extracted individual files from your own licensed copy.
The separately supplied `official-winfile/` directory is the only third-party
asset exception: three exact MIT-licensed NT4-era WinFile source artwork files.

## Local workflow

    python3 asset_import.py inventory /path/to/PROGMAN.EXE /path/to/SYSTEM.FON
    python3 asset_import.py preview /path/to/PROGMAN.EXE --type GROUP_ICON --id 10 --member 101 --out preview.ppm

The IDs above are examples, not a claim about actual Windows files. Choose
numeric or named IDs from inventory (use `name:42` to distinguish a literal
string from numeric 42). For PE with duplicate language variants, use explicit
`--language 1033`. For NE/PE grouped assets with multiple variants, specify
`--member`; missing/ambiguous matches error. Standalone ICO/CUR entry IDs are
one-based, standalone BMP/FNT ID is 1. PPM previews render against #c0c0c0
(or pass --background RRGGBB), with a JSON sidecar documenting exact original
resource SHA and output hash. Font previews are ordered by codepoint.

Create a mapping JSON by selecting only intended resources:

    {
      "slots": {
        "IC_FOLDER": {"file":"my-folder.ico","type":"ICON","id":2},
        "CURSOR_ARROW": {"file":"arrow.cur","type":"CURSOR","id":1},
        "SHELL_FONT": {"file":"my-font.fnt","type":"FONT","id":1},
        "TOOLBAR_DRIVE": {"file":"strip.bmp","type":"BITMAP","id":1,
                          "crop":[0,0,16,9],"color_key":["00ff00"]}
      }
    }

    python3 asset_import.py pack mapping.json --out my-private-assets --ack-local-only --previews

A new private directory is created, never overwritten; `.gitignore` excludes
all its contents. `private_assets.h` provides image and glyph lookup by exact
slot string; `manifest.json` includes source basename and full SHA-256, resource
type/ID/language/file offset/length and resource/member SHA, source and converted
dimensions, crop/color-key transform and converted data hash, header and optional
preview hashes. Paths relative to mapping are resolved from its directory.
Crop coordinates are top-left x,y,w,h, and color key is an explicit 6-digit RGB
list; transformations are only permitted on BITMAP resources. The tool does not
search the internet, discover installation directories, scan disks, or load
third-party native libraries.

Image format: top-down arrays of exact 24-bit RGB XOR and boolean AND mask,
count=w*h. At draw time: `dst=(dst & (and_mask?0xffffff:0)) ^ xor_rgb`.
Preserves legacy transparency and invert semantics; cursor hotspots in pixels.
Glyph row uint32 bit 0 is leftmost; width,height,advance<=32. Fonts are indexed
by original single-byte codes (not Unicode-translated). API is bounded static
const data; there is no executable or resource parser in the guest/kernel.

## Boundaries

* Windows NE (target Windows/386) RT_ICON/RT_GROUP_ICON, RT_CURSOR/
  RT_GROUP_CURSOR, RT_BITMAP, RT_FONT (FNT). NE offsets checked including
  alignment, resource table bounds and partial overlaps.
* PE32/PE32+ three-level resource trees and same numeric resource types;
  named IDs/languages supported; section-file-backed RVA bounds, depth/cycle,
  duplicate labels, language ambiguity, and aggregate limits checked.
* Standalone legacy ICO/CUR/BMP/FNT; CORE 12/info 40 BI_RGB 1/4/8/16/24/32bpp,
  bottom-up and unmasked top-down, 16-bit RGB555, indexed palette validation;
  32bpp reserved alpha must be zero. Legacy icon/cursor AND mask required.
* Bitmap FNT v2/v3 with column-major glyph bytes, no vector/device,
  ABC spacing or color fonts. Unknown/unsupported formats fail clearly.
* Not supported: PNG-compressed ICO, DDB images, RLE/bitfield compression,
  modern alpha icons, bitmap headers other than 12/40, fonts wider/higher
  than 32, Unicode font conversion, ANI, resource editing, ISO archives.
  Unusual valid file structures may be rejected rather than approximated.
* Input 64 MiB per file, resource 16 MiB, 4096 entries, dimensions 1024px,
  icons 256px/desktop cursors 64px, 32 slots/2M decoded pixels per pack.
  Corrupt/truncated/ambiguous input rejected; never run it. Use a disposable
  private directory for output if experimenting.

## Independently authored regression

    python3 -m unittest discover -s tests -v
    python3 tests/check_official.py       # optional Pillow independent oracle

Synthetic tests generate all fixtures programmatically (no Windows assets).
They check NE/PE32/PE32+ group/individual resources, complete truncation sweeps,
1,500 mutations, legacy bitmap/icon/cursor orientation and mask/inversion,
FNT v2/v3 rows, invalid crop/type/hotspot/offset, exact SHA, CLI write refusal
and C11 header compiled/executed with strict warnings. See evidence/tests.log.
Official oracle independently checks all 3,360 pixels and masks with Pillow;
see evidence/official-oracle.log. UI integration and ARM64 tests belong to
the separate GUI integration module. No test on actual licensed Windows 3.1
or NT3.1 proprietary resource files has been performed.

Format references: Microsoft [Resource File Formats](https://learn.microsoft.com/en-us/windows/win32/menurc/resource-file-formats),
[PE Format](https://learn.microsoft.com/en-us/windows/win32/debug/pe-format);
Windows 3.1 SDK Programmer's Reference vol. 4 (formats only).

For the official open-source asset pack, see `official-winfile/NOTICE.md`.
