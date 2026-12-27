# ISO 9660 / Win16 executable-on-disc probe

This module lets the clean-room inh Desk AArch64 runtime load an original
Windows-target NE executable from a read-only disc rather than compiling its
bytes into the kernel. It is not a port or copy of Windows. Only our own
539-byte, two-segment `PROBE.EXE` is executed in these tests. No historical
executables, assets, sources, or boot sectors are included.

## What was observed

* **Host and ASan/UBSan:** 11,194 core assertions, 2,135 xorriso/interpreter
  assertions and 528 UEFI block adapter checks per mode. The counts include
  byte comparisons; they are not counts of distinct test cases. The suite
  includes 51 explicit malformed-mount cases, 4,096 deterministic layout
  mutations, a multi-sector directory with 84 ordinary entries, file reads
  across three sectors, and partial I/O errors.
* **AArch64 after bare-metal startup:** QEMU Cortex-A57, polled modern
  virtio-blk, attached read-only raw ISO. A guest without embedded ISO/EXE
  bytes read `APPS\PROBE.EXE;1`, parsed and relocated the NE, called
  KERNEL.GetVersion through the Win16 runtime, saved the actual result in the
  guest's data segment, restored SP, and exited with code 0 in six instructions.
* **AArch64 optical boot:** AAVMF/EDK2 on QEMU Cortex-A72 booted the unsigned
  AArch64 EFI test application via El Torito from a read-only SCSI CD-ROM. The
  application obtained the *whole CD* through EFI Block I/O (not the FAT boot
  partition) and executed the same original NE from that disc by pathname.
  The EFI boot image contains no NE. With the identical EFI application and
  the named file omitted from the CD, the test reported “original NE was not
  loaded” instead of passing. This fixture prints and returns to firmware; it
  is **not the standalone inh Desk desktop**.
* **Existing release interop:** the unmodified inh Desk M2.1 Rock Ridge/El
  Torito ISO mounts; all 149,504 bytes at `/EFI/BOOT/BOOTAA64.EFI` matched the
  separately built release EFI file. This is a byte comparison, not a claim
  that this reader launched the M2.1 kernel.
* This module did not test VMware Fusion, an Apple M5, physical optical media,
  other real Windows 3.1 software, or a full desktop. The freestanding
  virtio driver is a **QEMU fixture**, not a VMware/SATA driver.

## Runtime API

Add **iso9660.c** and its header. The only dependencies of the core are
freestanding C11 `<stdint.h>` and `<stddef.h>`. It does not allocate memory,
recurse, follow symlinks, or issue writes. The caller owns an `iso_fs` with
two 2048-byte scratch buffers. Serialize operations per instance; callbacks
must not re-enter it. Supply the actual physical sector count, not the value
advertised by an ISO header. A stable device snapshot is required for a lookup
or listing; invalidate and remount on media change.

~~~c
/* read_one(ctx, lba, out) returns 0 after writing one full 2048-byte sector. */
iso_fs fs;
iso_node app;
size_t got;
if (iso_mount(&fs, read_one, device, physical_sector_count) == ISO_OK &&
    iso_lookup(&fs, "\\APPS\\PROBE.EXE", &app) == ISO_OK &&
    !app.directory && app.size <= sizeof(ne_buffer) &&
    iso_read(&fs, &app, 0, ne_buffer, sizeof(ne_buffer), &got) == ISO_OK &&
    got == app.size) {
    /* app_init(...), app_load(..., ne_buffer, got, "PROBE", ...), app_run(...). */
}
~~~

`iso_lookup` accepts relative-to-root paths, leading slash/backslash and
case-insensitive ASCII names. The drive letter is the OS caller's responsibility;
route `D:\APPS\PROBE.EXE` to this mounted volume and pass `\APPS\PROBE.EXE`.
`FOO.;1` and `foo` address the same canonical basename. Without an explicit
version, the highest numeric version wins; specify `;N` for exactly that
version (1–32767). Equal winning versions or a directory/file name conflict are
ambiguous. Repeated separators are allowed. The named directory itself is
validated before lookup returns it. A trailing slash on a file is an error.
Explicit dot/dot-dot, Unicode, wildcards, drive-relative inputs and DOS LFN
alias generation are not supported. Primary names may also be longer than DOS
8.3, up to 31 disc bytes including any ISO version. Missing file versions on
disc are treated as 1.

`iso_list` validates the directory before calling the visitor, omits the two
special entries, and visits each on-disc version independently. Names are
borrowed only during the callback; a nonzero return stops with `ISO_STOP`.
No complete volume index or recursive walk is built. `iso_read` allows a
short successful read at EOF, rejects offsets beyond EOF, and reports the
exact copied prefix after device failure. Discard that prefix when loading a
program. Node handles are trusted native results valid only on the same mount,
not a serialization format to accept from guest code.

## Format profile and limits

* Scan sector 16 onward, at most 64 descriptors. Require exactly one
  version-1 primary descriptor and a terminator. Known boot/supplementary
  descriptors are skipped; primary namespace only. No Joliet, UDF or
  multi-volume filesystem. Single-volume, 2048-byte logical blocks. Checked
  ECMA-119 both-endian fields, volume and table extent bounds, root record,
  sector-local directory record lengths/padding, extent arithmetic, sequence
  numbers, and `.`/`..` record order, identity and parent consistency.
* 255 input path bytes, 16 components, 256 sectors (512 KiB) per directory;
  limits produce an error, not truncated output. Files use a 32-bit ISO size
  and absolute sector LBA; reads clamp at EOF before any callback.
* Reject extended attribute records, unsupported flags, associated/interleaved
  files and multi-extent files. An ordinary directory entry cannot overlap an
  ancestor's sectors; cycles in the traversed path or inconsistent parent
  links are refused. Validation is local to the visited directories; this is
  neither an exhaustive FS checker nor a proof that unrelated file extents
  do not overlap one another. On mount, path table extents are checked, but
  their contents are **not used** for traversal.
* Optional SUSP/Rock Ridge metadata is strictly bounded. The reader accepts
  delimited SP, ST, PD, regular-file/directory PX, TF, NM, RR with only
  PX/NM/TF, and the known RRIP_1991A ER identifier. Alternate Unix names are
  **never used**. At most two one-sector-bounded metadata continuations per
  record; validate both-endian fields, volume, offset, length, and repeated
  continuations. Unknown entries, device nodes, symlinks and relocated
  directories are rejected. This is intentionally not full Rock Ridge.
* Optional `iso_blockio.c/.h` fits an existing ARM64 UEFI whole-media
  EFI_BLOCK_IO_PROTOCOL to the core. It requires present, read-only media
  (no logical partitions), block sizes 512/1024/2048/4096, and a power-of-two
  I/O alignment of at most 4096 (or 0 = no requirement). No EFI write/reset
  calls are exposed. A caller-owned aligned bounce buffer prevents odd output
  addresses or a failed device read from corrupting the output. Geometry and
  MediaId are rechecked every read. Use it **only before ExitBootServices**.
  The EFI probe enumerates read-only handles in a one-CD test VM. A production
  bootloader should select its boot device by device path / explicit mount,
  not pick an arbitrary removable disc. For post-UEFI input provide a native
  block driver or pre-load and pin selected files before leaving firmware.

## Reproduce

Place this directory beside the original clean-room `app/`, `ne/`, `win16/`,
`x86/`, `tasking/src/` and `integration/tests/` sources (same shared-module
layout as their standalone tests). Host checks require C11, make, Python 3 and
xorriso; ARM checks require clang with AArch64 target, LLD and QEMU. The optical
test additionally uses the project release's EFI ABI, freestanding helpers and
FAT boot-image builder. It only creates files under the selected build folder;
it never mounts or writes a host device.

~~~sh
make test
make sanitize                   # GCC AddressSanitizer + UndefinedBehaviorSanitizer
make guest CLANG=clang-19 LD_ARM=ld.lld-19 QEMU_ARM=qemu-system-aarch64
make optical DESK_ROOT=/path/to/inh-desk CLANG=clang-19 LLD_LINK=lld-link-19 \
    QEMU_ARM=qemu-system-aarch64 AAVMF=/usr/share/AAVMF
make optical-negative QEMU_ARM=qemu-system-aarch64 AAVMF=/usr/share/AAVMF
make build/iso-compare
build/iso-compare /path/to/inh-desk-arm64.iso /EFI/BOOT/BOOTAA64.EFI /path/to/BOOTAA64.EFI
sha256sum -c MANIFEST.sha256
~~~

`XORRISO`, `CC`, `ARM_CPPFLAGS`, `BUILD`, `CLANG`, `QEMU_ARM`, and the appropriate
linker override can select local tools. No Internet or elevated guest
privileges are required by the harness. `build/fixture.iso` is the data disc;
`build/optical/iso-probe-arm64.iso` is the positive diagnostic boot disc.
The second deliberately failing disc is called `iso-missing-ne.iso`.
`evidence/` contains actual test output, not prerecorded results used by tests.
Reported builds used GCC 14, LLVM/LLD 19, xorriso 1.5.6 and AAVMF.

Format references: [ECMA-119](https://ecma-international.org/publications-and-standards/standards/ecma-119/),
[RRIP](https://bitsavers.org/projects/cdrom/Rock_Ridge_Interchange_Protocol.pdf),
[OASIS Virtio 1.2](https://docs.oasis-open.org/virtio/virtio/v1.2/virtio-v1.2.html),
[EDK2 Block I/O ABI](https://github.com/tianocore/edk2/blob/master/MdePkg/Include/Protocol/BlockIo.h).
MIT license, with the project author's separate voluntary NO CLAUDE preference.
