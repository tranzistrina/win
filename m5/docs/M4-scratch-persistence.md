# M4 desktop scratch persistence integration

This patch integrates the independently tested two-bank snapshot store with
the M3.4 Program Manager. It does not expose a raw disk to Win16 code.
Executables still come from the selected read-only launch source; the existing
Win16 KERNEL file hooks operate only on a separate private 128 KiB RAM FAT12.
The native transport must be explicitly selected and must provide durable
flush semantics. The lab disk has 2048 sectors, the provisioning UUID
39332438-2dc0-4e49-8727-df53123eabc1, and its own dedicated HBA. No boot disk,
CD or arbitrary attached medium is ever a writable scratch volume.

State shown at the top of the desktop:
- STORE ON: valid writable dedicated store. Load complete snapshot at boot.
- READONLY: valid read-only snapshot loaded. Subsequent edits remain RAM-only.
- RAM ONLY: no available/valid store. Start a blank volatile scratch FAT.
- UNSAVED: a snapshot commit failed; new RAM contents retained, further storage
  writes disabled. The medium may contain the older or new complete generation.

Transaction boundary is an application lifetime. Copy the full validated RAM
FAT just before loading an app. After normal exit, unload the entire app and
file hooks, check FAT consistency, compare bytes and commit only a changed
snapshot. A forced stop, error, input disconnection or corrupt working FAT
restores the prelaunch RAM image without physical writes. If the persistent
commit fails, the desktop reports it, retains current RAM, and avoids retries.
This is intentionally not per-file flush semantics. A guest that never exits
does not publish its changes; user should not assume an unsaved app is durable.
Only one guest and one snapshot writer are supported.

Contract: include shell.h and call
`m4_desktop_run_with_storage(source, root, optional_device)` after explicit
native transport selection. Call transport close once shell returns. Existing
`m3_desktop_run_with_source` and `m3_desktop_run` remain volatile. The default
firmware must not opt in to a writable disk just because a matching UUID was
found. For QEMU integration only, use the transport lab compile flag and
dedicated PCI BDF/controller, same marker and emulator identity restrictions.
For unspecified, read-only, unsupported or physically unavailable platform,
the ordinary desktop still starts. Do not equate this test with VMware
Fusion or physical SATA support.

The storage core preserves its strict writable API and adds
`persist_open_readonly`: validates exactly the same marker and complete-bank
checks with callbacks forced to NULL for write/flush, so even a supplied
write-capable provider cannot commit via a read-only handle.

Actual checks:
- Existing legacy host desktop regression: original 3 selected NE apps,
  four launches/returns, Shift+A, app reopen, Escape.
- Independent host desktop boot/restore/fallback tests: a real FILEPROB task
  writes LOG.TXT (ABCDWXYZIJKLMN) through KERNEL and normal app teardown;
  258 writes, 3 flushes. Another process reopens the same synthetic snapshot
  and checks the exact file before launching anything; zero writes.
  Valid read-only, wrong marker and failure cases; rollback, no-op commit and
  write disable after uncertain completion. All rerun with ASan+UBSan.
- ARM64 QEMU default no dedicated disk: full M3.4 desktop catalog, keyboard,
  five original NE programs, six launches, all expected return states and
  actual WM_PAINT/selection pixels, 76 optical reads and zero writes, GICv3
  periodic IRQ, clean F10 shutdown.
- The combined native AHCI + desktop test uses a separately built lab ISO and
  `tests/qemu_shell_persist.py`. It generates its own 1 MiB raw images and maps
  the dedicated disk only to QEMU's explicit second emulated SATA controller.
  It exercises cold boot, real keyboard selection of FILEPROB and commit,
  second boot without auto-execution, a wrong UUID, and no attached disk.
  Native full integration passed four independent QEMU sessions:
  first boot 1037 reads / 258 writes / 3 flushes; second cold boot restored
  exact LOG.TXT before any guest launch (774 reads / 0 writes / 0 flushes);
  wrong UUID (1 read / 0 writes / 0 flushes); absent dedicated disk.
  All end with normal desktop F10 shutdown. The complete raw snapshots
  for read-only boot and rejected device remain byte-identical; first commit
  leaves the original bank and guard sectors unchanged. The optical ISO
  remains unchanged. Evidence in combined tree evidence-m4/shell-native/.

All files are original clean-room code. No Mac launch or real storage writes.
