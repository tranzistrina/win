# inh Desk M5 Classic

An experimental independent native AArch64 desktop and Win16 NE interpreter for
UEFI virtual machines. The classic interface is an original implementation;
there is no Windows/IBM source, executable, proprietary icon or font in this
release. It is not Microsoft Windows, does not claim complete Win16 compatibility,
and is not yet a full recreation of every Windows 3.1 application or API.

## What runs

* Native 640×480 logical desktop, 800×600 firmware framebuffer in QEMU; integer
  scaling/centering as supported by the GOP viewport. VMware absolute-pointer
  report parsing uses the same viewport and QEMU relative input stays logical.
* Genuine layered Program Manager, Main and Accessories window groups, File
  Manager, menu popups, system boxes, drag/capture, maximize/restore, minimize
  and reopen. Original pixel icons, independently drawn beveled frames and text.
* The application list is enumerated from actual executable media; no automatic
  launch. Double-click an icon or select with arrows, Home/End, Enter. F2/F3
  access supported guest resource/system menus; F4/F5 resize the guest client.
  Alt+F4 requests guest WM_CLOSE, Escape aborts a non-modal guest with rollback,
  F10 on the desktop releases devices and stops the kernel. Alt+Tab changes focus.
* Original Win16 NE applications: BITS, CALC, CLOCK, DECI, FILEPROB, GDITEST,
  MSGDEMO and NOTES. CALC does bounded signed integer calculations with keyboard
  and mouse. CLOCK is an elapsed-time stopwatch (not a real-time clock); real
  GetTickCount and coalescing WM_TIMER through SetTimer/KillTimer drive its update.
  Notes uses its actual Win16 resource menu and file APIs; its saved file can be
  opened in File Manager. This version runs **one guest at a time**.
* Native AArch64 MMU, GIC timer, AHCI ATAPI ISO9660 read-only application source,
  and xHCI keyboard/mouse transport. The public normal ISO has a private FAT RAM
  scratch volume (data is lost at shutdown). The inherited M4 dedicated-store
  implementation supports explicitly identified, separate disposable data media;
  never use the public ISO as a general physical disk installer.

## Boot/build

Create a new ARM64 UEFI virtual machine, attach the optical ISO read-only,
turn off Secure Boot for this unsigned image, and enable a virtual USB input
controller and keyboard/mouse. No x86 operating system or emulator is required
for the native desktop; x86 Win16 application instructions are interpreted.
Do not attach a host physical disk. The desktop boots from the optical disc.

Deterministic official build requires clang/LLD 19.1.7, xorriso 1.5.6, Python 3.
Build writes only to a new output directory and refuses to overwrite an existing
ISO, EFI image, or SHA manifest.

```
sh tools/build.sh out
(cd out && sha256sum -c SHA256SUMS)
```

Exact independently tested optical image (not in this **source-only** archive):

```
fc642c78e73a436e33a8546116051c0f81a38cbbac18e9a43a884b95c981155a  inh-desk-arm64.iso
977e4a7ac6fbd2aa5225bd482491af776c4c00a4c519236658d7a094fe33a1c6  BOOTAA64.EFI
```

Public media includes only the original executable fixtures. The existing
optional EXTERNAL_WIN16_EXE path is exclusively for local compatibility tests
using a separate, lawfully supplied NE executable; its provenance and license
are the operator's responsibility. The experimental public build requires none.
CALC/CLOCK sources and the Python NE wrapper are under `modules/accessories/src`.
Their compiled fixtures can be reproduced with GNU binutils for i386 and Python.

## Acceptance

Full actual post-UEFI QEMU ARM64 optical boot with GICv3, native AHCI, real
virtual USB keyboard and mouse (no test-injected guest messages):

```
QEMU=qemu-system-aarch64 QEMU_DATA_DIR=<qemu-data-dir> \
python3 tests/qemu_classic_full.py --iso out/inh-desk-arm64.iso \
    --firmware <AAVMF-dir> --out evidence/recheck
```

The `--firmware` directory contains AAVMF_CODE.fd and AAVMF_VARS.fd. The test
requires Python Pillow. Test results are in `evidence/classic-reference/`, with
19 actual QMP screen dumps, serial trace, and successful shutdown. Layered drag,
maximize/restore, minimize/reopen, real keyboard and pointer, Notes typing and
save/read exact bytes `ac`, calculator `12+34=46`, stopwatch progression/pause,
three clean guest exits and SATA/GIC teardown all passed. The normal public ISO
was RAM-only; no physical write or Mac persistence is claimed. Legacy M4 tests
and descriptions remain historical reference material, not proof by themselves
for M5. Host regressions, ASan/UBSan (with LeakSanitizer disabled because ptrace is restricted), independent bare-metal ARM64 Notes and deterministic rebuild logs are included. Recreate this source-only archive with `python3 tools/package_m5_source.py`.

### Compatibility and limitations

This is a working subset with checked Win16 Pascal ABI, bounded guest memory,
single-task application runtime, selected USER/GDI/window/message/resource and
file APIs, not complete Windows 3.1. Many legacy applications, arbitrary Win16
controls, advanced GDI and drivers, multiple simultaneous guests, general
purpose filesystem management and system installation remain unimplemented.
The File Manager has a real read-only application listing and RAM file viewer;
some familiar classic menus are deliberately limited, no drag-and-drop copying
or deleting is implemented. No claim is made of pixel-for-pixel proprietary
artwork or of support for every mouse/report format or hardware platform.

MIT license. Separate `NO_CLAUDE.md` is a preference, not a license restriction.

## Physical Mac acceptance

[Exact M5 Fusion acceptance](evidence/real-Fusion-M5.txt): actual classic GUI,
mouse and keyboard calculator, live stopwatch, Notes save and File Manager read
of exact text, safe shutdown. Default data remains volatile RAM. The optional
local original-asset importer is a separate workstream; no original Windows
assets are included or claimed. Actual Fusion persistent storage was established
only in the [separate M4 guarded fixture](../m4/evidence/real-Fusion-persistence-experimental.txt).
