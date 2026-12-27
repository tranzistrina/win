# w31fat: native FAT filesystem module for inh Desk

Original, freestanding C11 implementation of the documented FAT12 and FAT16 on-disk formats. It does **not** contain Windows, OS/2, DOS, or other historical source or binaries. This is a filesystem library, not a VM disk driver, bootloader, or implementation of the Win16 API.

## What works

* Explicit whole-volume mount or primary MBR partition 0–3; 512-byte logical sectors, from 1 to 128 sectors per cluster. Type inferred from the data-cluster count, not the label string. All callback LBAs are checked against the selected volume and device; malformed parameters return an error.
* ASCII, case-insensitive DOS 8.3 paths; slash or backslash; enumerate/list/stat, file reads at an offset, create/replace/truncate, rename within one directory, unlink, mkdir and rmdir. Root directories are fixed-size; subdirectories grow through cluster chains.
* Zero-length files, partially filled sectors, 12-bit entries that straddle sectors, FAT mirroring, caller-supplied DOS timestamps, read-only media/files. No heap, libc, OS calls or global filesystem state in the core. One AArch64 volume object is 9,832 bytes; use static storage, not a small interrupt stack.
* Full pre-write audit, including mirror comparison, directory `.` and `..`, linked and orphan clusters, duplicate cluster ownership, loops, exact file lengths and invalid/free/reserved/bad cluster links. A lookup rejects multiple matching short entries. Bad clusters are never allocated. There is **no** automatic repair. Reading and mounting need not validate unrelated files; call `w31f_check` for the volume audit.
* On an ordinary no-space failure, an existing file stays intact. A replacement builds a separate chain, flushes data and FAT, publishes a single directory entry, flushes it, then frees the old chain. Preflight includes any needed directory-growth cluster. Copies of old/new data are never intentionally interleaved into the same active chain.

## Caller integration

Include `include/w31fat.h`, compile `src/w31fat.c`, and pass a block device with a sector count and synchronous 512-byte read callback. Write, flush and clock callbacks are optional. A NULL write callback forces all mutations to fail read-only.

```c
static w31f_volume fs;
w31f_dev dev = { .ctx = ctx, .sectors = disk_sector_count,
    .read = read_512, .write = write_512, .sync = flush_disk };
int err = w31f_mount(&fs, &dev, W31F_SUPERFLOPPY); /* or primary MBR index */
if (!err) err = w31f_check(&fs);
if (!err) err = w31f_put(&fs, "/NOTE.TXT", "Hello", 5, W31F_UPSERT);
char text[6] = {0};
size_t bytes = 0;
if (!err) err = w31f_read(&fs, "/NOTE.TXT", 0, text, sizeof text - 1, &bytes);
```

For an in-memory image, include `w31fat_ram.h` and compile `examples/ram_device.c`. Pass the already formatted image and its size to `w31f_ram_mount`; mode writable=1 changes *only* its bytes in RAM. No reset/reboot persistence unless the caller supplies a durable external backend. Never treat the boot ISO's optical volume as writable. Flush the underlying block cache in the sync callback, or make every sector write durably ordered before returning.

Use `-ffreestanding -fno-builtin -mgeneral-regs-only -mstrict-align` on early AArch64 code if the MMU is off. Without strict alignment a compiler can synthesize unaligned word stores from adjacent byte operations even in valid C. No assembler is needed for the library; `tests/arm_start.S` is only a target test entry.

## Deliberate limitations

* FAT32/exFAT/NTFS, GPT and extended MBR traversal, formatting, LFN/OEM-codepage addressing, DOS device names, wildcards, drive letters, relative dot traversal, current working directory, and cross-directory moves are not implemented. You may pass a GPT partition as an already-sliced block device. Path depth is capped at 24 components. Empty path and a single slash mean root; trailing/repeated separators are rejected.
* Valid LFN entries are skipped for enumeration. Their files can be read/replaced via the 8.3 alias; rename and delete are refused so an LFN cannot be left dangling. No LFN contents/checksums are interpreted. Classic FAT timestamps are caller's packed DOS date/time or 1980-01-01. No ACL, owner, timezone or Unicode support.
* Mutations are conservative: exact chain size required (preallocated files or unusual volumes may be read-rejected as inconsistent), no orphan clusters beyond those marked bad, FAT16 dirty/error flag blocks writes, and root/subdirectory depth/shape must match accepted semantics. Global check is not a full substitute for a forensic FAT checker; it does not, for example, interpret all historical filename attributes or verify all VFAT sequences.
* Whole-file memory buffer only for writing; random reads are available. There is no append-in-place, journal, implicit mounting, streaming copy, caching across callers, or hard guarantee after physical power loss/torn writes. Failure midway may leave an orphan chain, temporarily empty directory growth cluster, or divergent FAT copies. The failed mutable instance latches read-only. Work from a copy and use an independent checker offline before further writes. FAT12 has no clean/dirty flags.
* Serial calls only; one writer, no concurrent writers/remounts, no callback reentry. A full allocation/ownership audit runs before **each** mutation, prioritising correctness over speed on large volumes. Paths and caller buffers must not alias the volume's private scratch data.

## Reproduce

```sh
make test                          # GCC/Clang, deterministic in-memory corpus
make sanitize                      # ASan, UBSan; Linux toolchain
# On a ptrace-managed runner where LeakSanitizer cannot attach:
make sanitize ASAN_DETECT_LEAKS=0
make interop                       # also requires dosfstools + mtools
make cross CLANG=clang-19          # freestanding AArch64 ELF + ARM64 EFI-compatible COFF
make guest CLANG=clang-19 LD_ARM=ld.lld-19 QEMU_ARM=qemu-system-aarch64
```

The guest starts from a bare-metal AArch64 ELF on QEMU `virt`, with UART, disk and networking unused; its semihost calls print the result and exit. It makes a synthetic FAT16 disk in RAM, creates a directory/file, renames, remounts read-only, verifies all 1,401 bytes, rejects a write, remounts writable, deletes and audits. No Fusion or Mac hardware is required for these checks, and they are not evidence of testing on Fusion.

The hosted test creates freshly allocated RAM images. Optional import reads regular image files, and --fixtures exclusively creates new files. Independent interoperability tests run `fsck.fat -n`, exchange payloads byte-for-byte with `mcopy` in both directions, and read independently formatted `mkfs.fat` images. The shell harness never uses mount, loop devices, sudo, /dev devices or real disks.

**Format reference:** Microsoft, [FAT: General Overview of On-Disk Format, v1.03](https://www.pcjs.org/documents/papers/microsoft/MS_FAT_OVERVIEW_103-2000-12-06.pdf). Only public format semantics were used. Project license: MIT; `NO_CLAUDE.md` is a separate voluntary preference.
