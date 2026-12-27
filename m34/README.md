# inh Desk M3 Fusion DIAG4

Independent diagnostic branch of DIAG3; no historical Microsoft/IBM code.
Full M3 ARM64 desktop (native UEFI optical boot, ExitBootServices, own TTBR0,
SATA /APPS, GIC timer, real keyboard/mouse launcher and five original NE demos).

**Safe scope:** test only on the already observed isolated disposable VMware VM,
no real USB device or pass-through/autoconnect. Exact virtual xHCI 15ad:077a,
subsystem 077a15ad, revision00, BDF 0000:02:00.0; VMware firmware/ACPI OEM;
four connected USB2 root ports 5–8, mask F0; complete built-in VID/PID/speed
tuple check before SET_CONFIGURATION; hubs disabled/skipped; no physical USB,
storage writes, hubs, SMMU or general host-controller support.

## DIAG4 correction

Real DIAG3 Fusion failure screen: GIC SETUP1, MMU/TIMER3, SATA MOUNT/SOURCE3,
SHELL STAGE6, RUN/SATA CLOSE/TIMER STOP6, SATA PREP79 MOUNT STAGE D0,
AHCI RESULT0 ISO9660 RESULT0; USB PREP C OPEN18 RESULT6 XHCI STAGE3
COMPLETION0 HALT0. CAP01200020, USBCMD0, USBSTS11; PORT1–4 000002A0,
PORT5–8 000202E1. Root agent observed that exact screen on the user's Mac.
SATA and app selection worked through list stage. xHCI returned UNSUPPORTED
before selected-port/port reset because the connected USB2 ports had zero
negotiated speed following the controller reset.

Change: read Supported Protocol capabilities to verify only known USB2 root-port
ranges (no overlapping or unknown ranges, no USB3 reset commands). Keep the
exact connected-port bitmap and virtual device whitelist. On each verified
USB2 root port, issue a bounded standard USB2 Port Reset; await PR=0, PED=1,
CCS=1; then read negotiated LS/FS/HS speed. Do not interpret Speed before the
port has negotiated a link. Invalid speed *after* successful reset, disconnect
or timeout still fails closed. Trace before/after PORTSC and USB2 mask visible
on persistent failure screen.

## Verified cloud QEMU results

ISO SHA256 58ab4da547f75fac8444d6fb2091599c03fab58d704026711b92596c6809351d.
- Host/mock + ASan/UBSan: exact DIAG3 000202E1 speed-zero-before-reset state
  negotiates FS/LS/HS in mock; post-reset zero/invalid speed, timeout/unplug,
  USB3-only/missing/overlapping ranges rejected. No writes on range rejects.
- ELF/PE EFI and optical layout verified. Independent rebuild EFI and ISO
  identical bytes.
- QEMU ARM64 full M3: 5 original NE / 6 launches and returns, 76 AHCI
  optical reads / zero writes, GICv3 periodic IRQ during idle and blocked
  GetMessage, F10 clean shutdown. Real QMP keyboard input, not synthetic.
- QEMU dual USB keyboard+mouse: actual mouse click selects and opens MSGDEMO;
  guest WM_PAINT and real WM_MOUSE events verified; a enters guest WM_CHAR
  0x61 and exit 77; mouse Exit and cleanup pass.

## Actual VMware Fusion acceptance (MacBook)

**PASS** on the exact DIAG4 ISO hash above. The Program Manager displayed all
five original NE programs. Actual captured keyboard input selected and launched
BITS (exit73), DECI (74), FILEPROB (42), GDITEST (37 with drawing visible) and
MSGDEMO. MSGDEMO visibly waited for keyboard input with its original guest window;
real Shift+A woke the Win16 program and it completed exit77. F10 showed the green
"Desktop closed - safe to power off" status.

**Mouse not verified on Fusion:** a click on the DECI list row did not change
selection. Native two-device QEMU mouse acceptance remains valid; do not infer
Fusion mouse support from it. Only this confirmed virtual Fusion configuration
was tested, not arbitrary hardware or arbitrary Win16 applications. The exact
observations are documented in evidence/real-Fusion-acceptance.txt.
The previous DIAG3 snapshot remains separately saved. No source or ISO changes
were made after this successful acceptance.

## Reproduce

```sh
cc -std=c17 -O2 -Wall -Wextra -Wpedantic -Werror -I modules/input tests/test_usb2_reset.c modules/input/hid.c modules/input/usb_boot.c -o /tmp/test_usb2_reset
/tmp/test_usb2_reset
sh tools/build.sh out
python3 tests/verify.py
python3 tests/qemu_desktop.py --out evidence/qemu-keyboard
python3 tests/qemu_mouse.py --out evidence/qemu-mouse
```

Compiler clang/lld-link 19.1.7, xorriso 1.5.6; QEMU ARM64, EDK2/AAVMF, Pillow.
Ordinary MIT; separate optional NO_CLAUDE note.

## Published image
The repository includes the exact tested Fusion image compressed as
`dist/inh-desk-arm64-m34-fusion.iso.gz`. Decompress to `inh-desk-arm64.iso`,
check `dist/SHA256SUMS`, then attach it as SATA CD/DVD to an isolated ARM64 UEFI
VM with the verified virtual USB configuration described above. No physical
USB pass-through or physical disks. Use number keys 1–5, Enter, and F10.
