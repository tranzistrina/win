# M3: persistent FAT snapshots on a dedicated virtual disk

Original freestanding C11 module, not a reconstruction of historical Windows
code. This independently tested module adds a crash-consistent persistence
layer below the existing inh Desk RAM FAT implementation. It does not change
the currently released GUI/ISO or its kernel today. The only disk written by
our QEMU harness is a newly created disposable image.

## Verified end-to-end behavior

1. Load and validate an initial, dedicated snapshot disk. Load its 128 KiB FAT12
   image and mount it with the existing M2.3 `w31f_ram_mount`.
2. Install the project's independently generated original `FILEPROB.EXE`
   into the RAM FAT, read it back through its pathname, relocate it and execute
   it using the actual project NE loader / x86 interpreter / Win16 runtime.
   Six KERNEL file imports, ten calls (_lcreat/_lwrite/_llseek/_lopen/_lread/
   _lclose), exit code 42, original SP restored, guest buffer contents and
   closed handles are checked. The guest is the only writer of LOG.TXT.
3. Validate RAM FAT allocation and metadata with `w31f_check`. Persist that
   entire FAT snapshot as generation 2 using 258 sector writes and three
   successful flush barriers.
4. Launch a **new QEMU process** with a distinct verification ELF and the same
   image. Mount the disk, choose the committed snapshot, mount FAT12, read
   `LOG.TXT` and compare every byte to `ABCDWXYZIJKLMN` (14 bytes). No writes,
   no flushes; the disk is identical byte-for-byte before/after this boot.
5. The same first-boot ELF refuses an invalid marker and a read-only device;
   both disposable images are compared byte-for-byte before/after.
   Initial bank A, provision marker and the untouched guard region never change.

All five steps passed on bare-metal AArch64 QEMU `virt`, Cortex-A57 with a
single modern virtio-blk device, FLUSH support negotiated. This driver is a
**test fixture**, not a production hardware driver. No persistent SATA/ATAPI
write transport, Apple M5, VMware Fusion, GUI launch, real disk or hardware
power-loss test is claimed. The assembly and QEMU controller fixture do not
depend on UEFI.

Host GCC strict C11 and ASan/UBSan ran the same edited-file transaction and
80 simulated crash scenarios: both banks in turn, every write and flush
operation, lose all or preserve some/all affected sectors, including torn
metadata. Recovery yielded the exact old or new generation, never a partial
snapshot. 784,462 assertions (mostly byte comparisons in guard sectors),
4,399 bounded reads and 881 bounded write callbacks per run. These figures
do not represent that many independent fault scenarios.

## Integration contract

Use only `persist.c` and `persist.h` in the project kernel; they depend solely
on freestanding stdint/stddef. A single trusted `persist_device` provider
supplies exact 512-byte block reads/writes and a **durable** flush. A flush
returns success only once prior writes survive power-loss under that device's
guarantees. Do not supply a no-op unless the transport guarantees write-through
durability; do not expose this provider to a guest. Read-only or unsupported
media must supply no write/flush callbacks and cannot be opened.

~~~c
persist_store store;                           /* static in the kernel */
persist_device dev = {ctx, real_sector_count, selected_read, selected_write, durable_flush};
/* UUID from the trusted offline provisioning receipt. Never read an ID
   from an arbitrary disk and use it as its own expected identity. */
if (persist_open(&store, &dev, provisioned_uuid,
                 PERSIST_M3_DISK_SECTORS, PERSIST_M3_FAT_SECTORS) == PERSIST_OK &&
    persist_load(&store, fat_ram_image, 256u * 512u) == PERSIST_OK) {
    /* w31f_ram_mount(&volume, &ram, fat_ram_image, sizeof fat_ram_image, -1, 1)
       then w31f_check(&volume); use ordinary Win16 file adapters. */
    /* At an explicit Save/controlled shutdown, once all guest/file operations
       are finished and the complete RAM FAT passes w31f_check: */
    /* persist_commit(&store, fat_ram_image, sizeof fat_ram_image); */
}
~~~

Set the expected UUID explicitly; do not auto-format, scan for writable media,
or automatically treat unknown disks as volume C:. Core callbacks, object and
input/output buffers must be stable/disjoint; never run multiple writers or
change media concurrently. The adapter must prevent hot-swap races and map
LBAs to the *same* selected disk, not a different one. Open does no writes at all.
A failed load's output must be discarded. After any failed I/O or identity
check during load/commit, the handle blocks further operations and must be
re-opened from stable disk. A failure during final flush may mean a complete
new snapshot actually reached stable storage. Reopen to find out which
generation survived. No retry on an uncertain store. Kernel should retain
unsaved RAM or offer a clearly volatile mode, not silently lose data.

The transport is responsible for exclusive ownership and detecting a media
replacement. The 128-bit identifier is an accidental-disk safety marker, not
an authentication credential; a maliciously manufactured clone with matching
contents can pass it. CRC detects accidental corruption/torn writes, not
adversarial rewrites or every conceivable corrupt byte pattern. An image must
be protected against unsolicited modification and backed up normally.

## Disk format version 1 (all numbers little-endian)

512-byte sectors. Default M3 dedicated disk: 2048 sectors, exactly 1 MiB,
one immutable marker sector, two 257-sector banks containing 256-sector
snapshots. No MBR/GPT or host-recognizable FAT boot sector at LBA 0. No automatic
formatting or repair by the runtime. LBA 515 onward is reserved and never
written by this module.

| LBA | Content |
|---|---|
| 0 | immutable provisioning marker |
| 1 | bank A commit metadata |
| 2–257 | A FAT image |
| 258 | bank B commit metadata |
| 259–514 | B FAT image |
| 515–2047 | unused/guard |

Marker offsets: 0 = 8-byte magic INHPST01; 8 = version u32; 12 = 512 u32;
16 = total disk sectors u32; 20 = payload sectors u32; 24 = 16-byte binary UUID
in standard UUID network byte order; 40–507 = all zeros; 508–511 = CRC32.

Bank header offsets: 0 = 8-byte magic INHSNP01; 8 = version u32; 12 = slot index
u32 (0 or 1); 16 = same UUID; 32 = total sectors u32; 36 = payload sectors u32;
40 = nonzero generation u64; 48 = full payload CRC32; 52–507 = all zeros;
508–511 = header CRC32. Header CRC covers bytes 0–507 inclusive. CRC-32/ISO-HDLC
is zlib.crc32-compatible, polynomial 0xedb88320 in reflected form.
The entire snapshot is hashed including free FAT sectors.

Generic supported payload is 1–4096 sectors and actual disk size must exactly
equal the caller-provided geometry. Bank B begins at 2+payload_sectors;
both banks together occupy 3+2*payload_sectors sectors including marker.
Unknown, short, oversized, mismatched and unprovisioned media are refused.

Commit ordering:
* Recheck sector 0, active commit record and checksum of the active payload.
* Zero inactive commit record; durable FLUSH.
* Write inactive payload sectors; durable FLUSH.
* Write one complete generation record; durable FLUSH.
* Now update in-memory current bank. Generation never wraps.

Open requires at least one valid complete bank; it checks both headers and
payloads before accepting either. Of two valid banks, only consecutive distinct
generations are accepted; the greater wins. A corrupted/incomplete bank may be
ignored if the other is valid. Device I/O failure during validation aborts
opening; it is not misreported as an incomplete bank. No claim is made for a
transport that violates completed writes or flush ordering.

## Provision a new file, never a physical drive

The format utility uses exclusive creation, refuses existing files, devices
and symlinks, and never opens a real raw disk for writing. Do not provide
existing paths or `/dev/*` or assign the resulting custom snapshot format to
an existing machine's system disk. Its payload is an empty conventional FAT12
image unless a precisely 131072-byte initial payload is supplied. Filenames
and file contents remain managed by the existing FAT12 / DOS API; only the
containing snapshot format is custom.

~~~sh
python3 make_disk.py my-experiment.img --uuid "$(python3 -c 'import uuid; print(uuid.uuid4())')"
~~~

The displayed UUID is the separately recorded trusted configuration for that
specific image. Using this one example script does not add a persistence
controller to the released inh Desk boot ISO or make it work in Fusion;
that requires a platform transport with correct DMA, exclusive disk binding,
write/flush, and error handling. The writable example UUID in
`tests/common.h` is for the disposable test image only.

## Reproduce

Use the original M2.3 source tree for the unchanged runtime, FAT and NE builder.
Host needs CC, Make, Python 3; ARM needs clang19, LLD and QEMU with virtio-blk.

~~~sh
make test DESK=/path/to/inh-Desk-M2.3-arm64
make sanitize DESK=/path/to/inh-Desk-M2.3-arm64
make guest DESK=/path/to/inh-Desk-M2.3-arm64
sha256sum -c MANIFEST.sha256
~~~

`CLANG`, `LD_ARM`, `ARM_CPPFLAGS`, `QEMU_ARM`, `QEMU_DATA` override toolchain
paths. QEMU test creates only a temporary subdirectory of `build/guest`,
copies a synthetic initial image, and stores the final test copy
`build/guest/committed-test.img`; never attach a host disk. `build/` outputs
are not needed to rebuild this module. Actual logs in `evidence/`.

MIT license and separate voluntary NO CLAUDE author preference, consistent
with the underlying inh Desk source.
