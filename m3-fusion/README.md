# M3 DIAG3 — experimental Fusion-compatible binding (QEMU verified)

**Not a verified working Fusion desktop yet.** The exact DIAG3 ISO is
`76ad9402a117bb8ca0269799a8a6a10c56f00c0a26fa4a484b162605ad3b44a6`.
This image extends the verified M3 desktop with an original multi-device xHCI
driver and pointer routing (mouse selection/Open/Exit, Win16 client pointer
messages). It contains no historical Windows or IBM software.

Use only a dedicated disposable ARM64 UEFI test VM, with no passthrough of
physical USB devices, no physical disks and no networking. On Fusion, only the
observed 15ad:077a/subsystem 077a15ad/rev00/0000:02:00.0 virtual controller is
admitted, corroborated by VMware firmware/ACPI OEM. The driver requires exactly
the four known virtual built-in USB devices (0e0f:0002 two hubs, 0003 mouse, 0006
keyboard), the full expected connected-port bitmap and bounded identity DMA.
Unknown controller/ports/IDs and legacy ownership fail closed. No general USB
or physical device support; CD access is read-only. File writes use RAM FAT.

## Verified evidence
- DIAG3 on QEMU: all five original NE programs, real keyboard and native SATA
  optical reads, GICv3 periodic IRQs; 76 SATA reads, 0 writes.
- On the same DIAG3, actual virtual mouse **and** keyboard selected and opened
  MSGDEMO, delivered Win16 pointer messages and WM_CHAR 0x61, returned 77,
  clicked Exit, quiesced SATA and timer. See `evidence/qemu-v3-mouse`.
- No-SATA media negative run after EBS: no guest launched, the retained on-screen
  error diagnostic was visible, safe halt. See `evidence/no-sata-media`.
- `evidence/qemu-v3` denotes the exact DIAG3 keyboard run. Earlier evidence
  folders are earlier candidate snapshots, not claims about DIAG3.

## Real Fusion testing
1. Read-only USB probe: 15ad:077a, BDF 0000:02:00.0, BAR0 0x3fd00000 length
   0x80000, ECAM 0x40200000 identity; four connected ports 5–8. Fusion host log
   confirmed all four devices are built-in virtual keyboard/mouse/hubs, and
   no physical USB attached.
2. Standalone active lab reached EBS, black screen; not a pass.
3. Initial merged image returned Not Found before EBS. DIAG2, with ACPI OEM
   recognition, reached post-EBS native kernel and displayed "Desktop stopped -
   check device status"; cleanup erased detailed status. No interactive input
   verified on Fusion. The last test VM was stopped and window closed.
4. DIAG3 adds persistent diagnostics (last 48 lines), including shell stage,
   own MMU/timer, SATA mount/source, USB result/stage/completion and PORTSC.
   The Mac disconnected before this run. **DIAG3 Fusion testing pending.**

## Reproduce
Build with clang 19.1.7, LLD and xorriso 1.5.6:
```sh
sh tools/build.sh out
python3 tests/qemu_desktop.py --help
python3 tests/qemu_mouse.py --help
python3 tests/qemu_failure_trace.py --help
```
Decompress `dist/inh-desk-arm64-m3-diag3.iso.gz` to `inh-desk-arm64.iso` and
verify the checksum in `dist/SHA256SUMS`. MIT license and separate voluntary
NO CLAUDE preference apply. Read stable QEMU M3 at ../m3.
