# Guarded M3 native SATA persistence: experimental QEMU-only adapter

Independent incremental module. It is not part of the verified optical driver or
desktop release. No changes were made to those snapshots or to any Mac or
physical disk. It adds WRITE DMA EXT and FLUSH CACHE EXT only in a dedicated,
explicitly authorized persistent disk path; no public command passthrough,
formatting, TRIM, partitioning or arbitrary disk writer is provided.

## Trust boundaries and integration contract

Use one **separate, dedicated** AHCI controller / explicitly selected BDF and
port, not the live CD controller or another existing controller. The adapter is
currently limited to QEMU ICH9 `8086:2922`, PCI class `010601`. A trustworthy
platform layer must verify QEMU virtual machine identity, selected PCI segment,
BDF, BAR, port, device ownership, DMA mappings and RW intent from a trusted
configuration. Never infer virtual/authorized write access from a disk
signature alone. Do not select the first disk found or any passthrough device.
If read-only or unknown, refuse **before** enabling write authority; no fallback.

For M3 kernel integration, before ExitBootServices prepare the dedicated HBA and
its pinned, contiguous DMA region using the same proven PCI BAR5/ECAM and
identity-translation validation used by the CD path. Preserve exactly the HBA
MMIO range, one PCI config page and DMA allocation as RW/NX after own TTBR0
switch. The MMIO must have the proper device type. Set PCI MEM/BME only on the
verified dedicated HBA. Caller supplies the full barrier, clock/poll budget,
CPU-to-device / device-to-CPU cache synchronization, trusted cfg32 callback
bound to that one PCI function, and bus address (which need not equal CPU VA).
Never use UEFI protocols after EBS. Keep cache-line ownership isolated and use
real transport durability guarantees. No production PCI BAR assignment by this
library; the hardcoded addresses in tests/guest.c belong only to the fixture.

Use distinct pah_* internal types; simultaneously linking the immutable AHCI CD
driver is safe. Call sequence (conceptual; error handling required):
```c
pah_session session = {0}; /* pinned lifetime, possibly static storage */
persist_device dev = {0};
pah_policy policy = {
    .cfgctx = validated_ecam_context, .cfg32 = validated_config_read,
    .qemu_virtual = verified_virtual_platform, .dedicated = owner_verified,
    .allow_write = trusted_per_disk_explicit_rw_permission,
    .expected_port = provisioned_port
};
pah_open(&session, &policy, &ops, provisioned_port,
         pinned_dma, dma_bus, dma_bytes, provisioned_uuid, &dev);
/* Require PAH_OK above; then use persist_open, persist_load, filesystem
   validation, persist_commit with the same trusted provisioned UUID. */
pah_close(&session); /* check; KEEP DMA pinned if any failure/port still owns */
```

All arrays, state structures and callback buffers must be disjoint; callbacks
are synchronous, single-owner and may not reenter. Never hand a disk capability
to interpreted NE application code: expose only ordinary checked file I/O to
its RAM FAT layer. Do not retain or call stale callbacks after close/reopen.
Session and DMA remain reserved while hardware may own them, even on a failed
open/close, timeout or poisoned port. Never reuse the allocation until a safe
close or hardware disable/reset by the platform.

The virtual disk must have exactly **2048 physical/logical sectors of 512 bytes
(1 MiB)**, ATA LBA48, and FLUSH CACHE EXT support, a model string of exactly
`INH-DESK-PERSIST`, and serial `INHPST` plus 14 uppercase hexadecimal digits of
the first seven bytes of the trusted expected UUID. For the test UUID
39332438-2dc0-4e49-8727-df53123eabc1 the serial is
`INHPST393324382DC04E`. This shortened serial is an extra device guard, not a
substitute for the complete marker UUID: LBA0 includes the full expected
nonzero 128-bit ID, magic, format/version, sector geometry, reserved bytes and
CRC32. Opening itself issues only IDENTIFY and reads; no mutation. Every
mutation rechecks configuration, ATA IDENTIFY and LBA0 before issuing a bounded
one-sector WRITE DMA EXT (0x35) or no-PRDT FLUSH CACHE EXT (0xea). Errors poison
the handle. A read or write failure cannot be retried on the same live store.

The adapter rejects LBA0 and every LBA >=515 before a write command can be
issued. It authorizes only LBA1..514, the two 257-sector snapshot banks. The
higher-level unchanged persist.c selects and modifies only the inactive bank
using three mandatory durability barriers. This is not a generic filesystem
driver, and the callback is not a hostile caller security boundary. Do not
expose it directly. The test verifies both the adapter range and the
higher-level bank selection. Identity/CRC do not authenticate against hostile
hardware; the trusted platform selection remains mandatory.

ATA IDENTIFY does not universally expose a reliable per-disk read-only
property for fixed HDDs. The caller must pass correct trusted read-only policy.
QEMU ide-hd cannot attach a read-only block backend as such; tested the trusted
deny-write path with QMP counters and separate device-side injected I/O failure.
Do not claim physically detecting hardware write protection. QEMU-only
whitelist intentionally rejects Fusion or other physical hardware. No Mac
writable configuration is provided.

## Tests

ARM64 TCG `virt,highmem=off`, Cortex-A57, memory 128 MiB, one QEMU ICH9 AHCI
controller at test PCI slot 2, fresh regular-file 1 MiB synthetic disk, no other
storage, no network. Native ELF fixture, no enabled caches or IOMMU. QMP and
semihosting are test-only; the M3 kernel's own TTBR0 and UEFI optical path were
not combined with this writable test. The unchanged original NE FILEPROB and
persist FAT transaction are real project code. Host independently compares
complete image bytes and QMP block accounting.

1. First boot: original FILEPROB.EXE in runtime writes LOG.TXT; exact guest
   data, normal exit 42 and 10 KERNEL calls checked by fat_transaction.
   Generation 1 -> 2, 258 writes (132096 bytes), exactly three flushes.
   Byte changes were strictly within inactive bank sector 258..514.
   LBA0, the entire other bank and unused tail identical.
2. **Different QEMU process** loads generation 2 and verifies LOG.TXT
   `ABCDWXYZIJKLMN` byte for byte. Zero writes and flushes, whole digest unchanged.
3. Explicit read-only policy: zero reads/writes/flushes.
4. Wrong marker UUID (but matching ATA serial): one sector read, zero writes.
5. Wrong ATA serial (but matching disk marker): zero disk sector operations.
6. Direct callback write to LBA0: rejected; handle blocked; no write/flush.
7. Direct callback write to LBA515: rejected; handle blocked; no write/flush.
8. blkdebug injected EIO on legal LBA258 WRITE: handle blocked; no later
   flush or mutation; complete image unchanged. If quiesce fails, the fixture
   preserves pinned DMA and stops; it does not recycle it.

All eight boot tests passed. `evidence/run.txt` records before/after hashes
and QMP operation counts. Per-boot logs and JSON counters are separate.
`changed-sectors.json` is the independently derived sector list.

## Run

Requires the immutable M2.3 source tree, GCC/Clang, AArch64 Clang/LLD, Python 3
and QEMU. No network or privileged/block-device access. Supply only the
original source checkout path to the build. The run script takes no disk path;
it makes and exclusively uses its own temporary fresh files.

```sh
tests/guest.sh ../m3-baseline/inh-Desk-M2.3-arm64
python3 tests/run.py
```

Tests do not write to the baseline. Programmed command headers and PRDT follow
the Intel AHCI 1.3.1 specification; ATA IDENTIFY words 83 and 106 and FLUSH
CACHE EXT are from the published ATA/ATAPI-8 command set. This independent
module uses the project's original AHCI code as a private separate copy with
the additional checked write path. Ordinary MIT; NO_CLAUDE note separate.
