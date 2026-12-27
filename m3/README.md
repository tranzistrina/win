# inh Desk M3 — unified ARM64 desktop (QEMU verified)

Original experimental native ARM64 environment with a Win16/x86-16 interpreter; **not Windows 3.1 or a full compatible replacement**. No Microsoft or IBM source or binary is included.

## Boot and use
Decompress `dist/inh-desk-arm64-m3-qemu.iso.gz` into `inh-desk-arm64.iso` and check its SHA-256 against `dist/ISO-SHA256SUMS`. Boot an ARM64 UEFI test VM from this optical image; it is unsigned. The native storage path requires a SATA/ATAPI drive; the tested QEMU configuration uses SCSI optical boot plus a separate SATA optical attachment of the same read-only ISO. The exact test setup is documented in `tests/qemu_desktop.py`.

Select an original NE application with Up/Down, Enter to open. MSGDEMO waits for real USB keystrokes; Shift+A sends WM_CHAR 0x41 and exits. Escape can return from MSGDEMO and F10 exits the session and quiesces native devices. The Win16 file API writes only to a volatile RAM FAT; no physical disk writes.

## Verified
- Two actual ARM64 QEMU boots, GICv2 and GICv3: post-EBS private TTBR0, periodic hardware IRQs through desktop idle and blocked guest, native AHCI/ISO9660 reads, external xHCI input.
- Five original EXEs: BITS -> 73, DECI -> 74, FILEPROB -> 42 and verified RAM LOG.TXT, GDITEST -> 37, MSGDEMO -> 77 following a real shifted keystroke. Six launches/returns including Escape on reopened MSGDEMO.
- 76 read operations on SATA, zero writes in either run. F10 safely quiesced SATA and disarmed the timer. Screenshots, logs and tests are included.
- This exact unified ISO is **not yet verified in VMware Fusion**; this build's xHCI is QEMU-only. Fusion diagnostics identified a virtual xHCI controller, but the active standalone lab has not shown output on Fusion. Do not equate that with working Fusion input.
- The separate `modules/persist` module passed two independent QEMU boots and fault tests; it is not integrated into this ISO.

Build from the source directory with clang/LLD 19.1.7 and xorriso 1.5.6:
```sh
sh tools/build.sh out
python3 tests/qemu_desktop.py --help
```
The SHA-256 source manifest covers all published files other than itself. The ordinary MIT license and separate voluntary NO CLAUDE note apply.
