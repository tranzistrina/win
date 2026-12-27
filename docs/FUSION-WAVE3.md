# Fusion acceptance — 2026-12-27, second development wave

MacBook Air M5, macOS 26.6.2, VMware Fusion ARM64 UEFI, fresh test VMs, 1 vCPU / 512 MiB / SATA CD / no disk / no network. All ISO hashes matched the corresponding cloud-built images. All test VMs were stopped, and all their guest windows closed after the tests. No existing VM or host data was modified.

## M2.2 (normal ISO, visual PASS)

SHA-256 `505dda6ab50e493f186e849fd2af4f6df03af8ae8d4c0c766a7b966c10f59c9c`.

Visible in the guest window:

```
EXIT BOOT SERVICES: OK
Private stack + arena: PASS
Pre/Post BRK / ERET: PASS
Own TTBR0 MMU: PASS
Masked timer (5 / 20 ms): PASS
RAM FAT / NE / WIN16: PASS
3 NE APPS / GUEST WNDPROC / VOLATILE FAT
GUEST HWND / WM_PAINT / WM_CHAR
TEST-INJECTED KEY / EXIT 77
```

The Original GDI app and a separate MSGDEMO check mark were visibly rendered. This confirms the guest-created HWND and Windows message demonstration on Fusion; guest keyboard event in M2.2 is synthetic. The 491 guest instructions, 35 API calls, 11 WndProc calls and pixel comparison were independently recorded in QEMU and are not separate Fusion measurements.

## M1.4 (final GICv3 ISO, visual PASS)

SHA-256 `e6b286d95f7b5a95776ccd179f41ae8fa6ddc024b9b6d67eebb86257771b2c56`. Four Fusion test candidates were used (a/b/c/d); final d is the published image. Native GIC timer IRQ PASS; count 2; PPI 27; BRK after real IRQ PASS; GIC version 3, reason 0, phase 8; IAR 27, RPR before 16, after 255; both observed GICR ACTIVE before values 0; STOPBITS/FAILBITS 0. First and second deliveries and final BRK provide independent proof, not a fabricated ACTIVE field. See [full M1.4 evidence](../m14/FUSION.md).

## Native SATA CD optical probe (visual PASS)

SHA-256 `31c74ea6fd73101072965f2d63ac082bf2128eebdfd344f3f00c691f46a506c0`. CD-only test image (no hard disks attached; HDD commands disabled). The guest used native AHCI/ATAPI after EBS, ISO9660 and the general NE launcher:

```
AHCI POST EXIT BOOT SERVICES
SATA CD ONLY: HDD COMMANDS DISABLED
HBA VERSION 0000000000010300
IMPLEMENTED PORTS 000000003FFFFFFF
SATA CD SECTORS 00000000000010EF
SATA CD -> ISO9660 -> /APPS/PROBE.EXE PASS
GETVERSION PASS; 6 X86 INSTRUCTIONS; EXIT 0
AHCI OPTICAL GUEST PASS
```

VMware log reported EFI VMware Virtual SATA CDROM Drive. The screen was observed directly, not constructed from a QEMU log. This is native optical reading, not a writable disk implementation. QEMU block statistics confirm zero writes in that environment; the Fusion machine had no guest hard disk.

## M2.3 scope

QEMU ARM64 optical boot with dedicated QEMU xHCI (PCI 1b36:000d), real USB input to original guest Win16 MSGDEMO, and exact reference-rendering comparison passed. Shift+A reached WM_CHAR 0x41, plain a reached 0x61, disconnect while waiting did not falsely succeed. The image is intentionally limited to the validated QEMU controller and was **not run on Fusion**. GICv3 and SATA are separate validated component/ISO tracks, not yet combined with M2.3 into one supported desktop release.
