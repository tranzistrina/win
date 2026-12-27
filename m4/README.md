# inh Desk M4 — ARM64 Win16 research desktop

Original clean-room ARM64 UEFI system and experimental Win16 NE loader/runtime.
Native desktop mouse and keyboard, six original demonstration programs
(BITS, DECI, FILEPROB, GDITEST, MSGDEMO, NOTES), original resource menus/UI,
read-only optical or GPT/EFI boot-disk application source, explicit RAM scratch.
Not a complete Windows 3.1 replacement. No historical Microsoft/IBM binaries or
source. No optional external Watcom-linked Windows application in public media.

**Safe default**: optical and GPT/VMDK media are executable source only. All
application data changes stay in volatile RAM. An experimental dedicated
snapshot volume is deliberately disabled in default builds. Additional SATA
controller admission on this optical profile fails closed rather than taking
over unknown disks. Physical USB passthrough/autoConnect must be disabled;
use only the verified isolated virtual controller profiles. The separate
guarded QEMU persistence lab is testing only, not a public persistence-enabled
image. Do not mount arbitrary disks for writing.

## Public artifacts

- ISO: SHA256 `c138eb1ba7c020b93ab960c4edeb05752570407d596df32520ec4a01552ef5ee`.
- VMware monolithicSparse VMDK: SHA256
  `dde9fe91ed2ec8a3b9d12ebe508039e8c91bb31ba5093410452b6aeb29c35212`.
- GPT source raw disk: SHA256
  `01c8940cf9a89e2c8fb57e2b1a8fd6dd4214a89e0f5f6437df973b088d1d70e1`.
- Manifest `PUBLIC-MEDIA.sha256`. Source/proof archive excludes all generated
  disk and ISO binaries and optional external files. Independent media
  verifier checks GPT mirrors/CRCs, FAT32/inner FAT12 chains and exact same
  six original application bytes. VMDK->raw conversion matched every byte; independent optical/EFI/GPT/EFI builds were byte-identical.

## Tested results

- Real VMware Fusion on MacBook: exact final optical image booted and RAM ONLY
  displayed. Actual mouse chose MSGDEMO, clicked Open; Shift+A exited 77.
  Selected NOTES using End and mouse Open, typed a b Backspace c, clicked
  original menu Save then Exit, NOTES exited 0 in RAM-only mode. Mouse clicked
  desktop Exit; green safe shutdown. The exact final VMDK also passed in Fusion as the sole SATA disk with no CD, both programs and mouse/menu workflow, safe exit and unchanged VMDK SHA.
- QEMU full optical and exact VMDK (UEFI virtio boot, no CD) both passed actual
  USB tablet click selection/Open, guest WM_MOUSE dispatch, Shift+A/WM_CHAR 41
  and exit77, NOTES edit ac and mouse resource-menu Save/Exit; guest exact
  RAM NOTES.TXT bytes 61 63. Desktop mouse Exit and native GIC cleanup.
  Optical 32 read / 0 write; boot disk 29 read / 0 write. Both original media
  hashes unchanged. QEMU ARM EDK2 SATA hard-disk boot attempt had no firmware
  mapping (EFI shell before our EFI); QEMU VirtIO boot tests exact VMDK bytes.
- Verified native mouse v2 behavior on actual Fusion in its preceding branch:
  absolute EP81 pointer reports, relative EP82 button reports; independent
  DMA rings/snapshots combined, exact real HID report descriptors validated,
  centered viewport mapping, click-launch/exit verified. The final unified
  ISO uses this same source.
- Guarded separate QEMU lab: 5 boots on fresh disposable synthetic 1MiB devices
  only: actual save 258 writes/3 flushes; cold restore ac zero writes; Escape
  rollback zero writes; wrong UUID zero writes; missing disk pass. Additional
  matching synthetic disk tested against public default: pre-EBS rejection of
  extra controller, no guest launch, 0 data-disk reads/writes/flushes. Raw lab
  media and lab executable are not published.

- Separate experimental Fusion COMMIT-ONCE/VERIFY-ONLY fixture passed on a new marked 1MiB VMDK: 258 writes, 3 flushes, cold read of LOG.TXT with zero writes, no changes outside the inactive bank. See [actual evidence](evidence/real-Fusion-persistence-experimental.txt). **No write-enabled desktop media is included.**

Read `README-UNIFIED.md` for builds, tests and compatibility limitations.
MIT license; NO_CLAUDE separate non-binding author preference.
