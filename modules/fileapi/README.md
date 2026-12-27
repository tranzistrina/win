# Win16 legacy KERNEL file adapter

Original freestanding C11 implementation of six documented Win16 file entry points over the independently implemented FAT12/16 volume and Win16 VM. It accesses no host file paths or OS file descriptors. All guest files live on the single explicitly supplied FAT volume. The APIs are functional compatibility primitives, not a full DOS or Windows implementation.

## Attach to the VM

Compile `src/w16file.c` with `include/w16file.h`, sibling `fat` and `win16` core modules.

```c
static w16_file_state file_api;  /* zero-initialized, stable, not on guest heap */
static uint8_t staging[65536];  /* native, caller-owned, bounded work buffer */
w16_err e = w16_file_attach(&file_api, &vm, &fat_volume,
                            staging, sizeof staging);
```

Initialize VM and FAT before attaching. Hooks are installed transactionally through `w16_hook_known`; duplicate exports/table-full failures remove any hooks just installed by this attempt. Call `w16_file_close_task(&file_api, task_id)` at task teardown (task 0 is the bootstrap context). `w16_file_detach` removes the adapter's own hooks and invalidates handles. There are no deferred writes to flush. Do not copy/move attached objects or reenter callbacks.

| KERNEL ordinal | Pascal arguments (source order) | Return |
|---:|---|---|
| 81 | _lclose (HFILE) | AX = 0 or ffff |
| 82 | _lread (HFILE, FAR buffer, UINT count) | AX = bytes copied or ffff |
| 83 | _lcreat (FAR path, INT attributes) | AX = new HFILE or ffff |
| 84 | _llseek (HFILE, LONG signed offset, INT origin) | DX:AX = absolute offset or ffffffff |
| 85 | _lopen (FAR path, INT flags) | AX = new HFILE or ffff |
| 86 | _lwrite (HFILE, FAR buffer, UINT count) | AX = bytes written or ffff |

Guest callers use far Pascal calls (last argument nearest the far return frame; dispatcher removes argument bytes). Invalid file arguments/handles/buffers return the guest HFILE_ERROR sentinel normally through the dispatcher; invalid call frames/return addresses are rejected earlier by the VM. Native guest memory is checked against selector bounds/permissions prior to accessing files. The handle table is not exposed as guest memory.

## Semantics

* 32 simultaneous file handles per attachment, IDs 5 through 65534. IDs never reused in the same attachment, and checked against the owner task. Old task-owned handles can be reclaimed when the native scheduler destroys a task; explicit close_task is preferred. Handles are consumed only after a successful operation.
* Open access flag 0 read-only, 1 write-only, 2 read/write. Share flags exclusive (0x10), deny write (0x20), deny read (0x30), none (0x40) are enforced symmetrically against existing handles. Compatibility flag 0 permits multiple readers but excludes writers. It is an intentionally conservative approximation of DOS network sharing semantics, not an implementation of DOS SHARE.
* Create/truncate accepts attribute 0 (normal) only; it opens read/write and exclusively. FAT files with read-only attribute, and media mounted without a write callback, remain read-only. Handles requiring write fail before creation/truncation when the backend cannot be modified.
* Paths are ASCII FAT 8.3, case-insensitive, normalized slash/backslash and optional C: prefix. Both forms resolve relative to the supplied volume root. A single root directory only is not a file; other drive letters, DOS devices, dot traversal, long paths, absolute host paths and wildcards are not available. Every open uses FAT's path validation.
* Each open has its own file position; initial zero. Short reads at EOF and reads constrained by staging capacity are supported. End-of-file read returns zero. File positions remain unchanged on failures. Zero-byte read never touches its buffer. Nonzero transfers require valid contiguous spans for the full requested count. 65535 is reserved as the Win16 error value and is refused as a count.
* Seek origin 0/1/2 = beginning/current/end, signed 32-bit displacement. Negative or overflowed positions fail; positions up to 2,147,483,647 are allowed, including beyond EOF. Seeking does not allocate or extend the file.
* Writes are whole-file, copy-on-write using FAT's audited replacement operation; no partial success on invalid buffer/space/size failures. Existing prefix/suffix bytes preserved. Gaps after seeking are zero-filled. A zero-byte write truncates or extends to the current file position, ignoring its pointer. A smaller truncation may be used on a file whose old size exceeds staging; the resulting file must fit staging. Source pointer and span, access, capacity, and existing-file data are validated before publication. Failed reads from FAT stage data privately and do not deliver partial guest bytes. A failing backend may still need filesystem repair per FAT's documented limitations.

## Boundaries

* There is no host filesystem pass-through or implicit file mapping, no dynamic memory allocation, no standard stream handles, no FCB, no byte-range locking, no path current-directory state, no multi-drive/DOS network semantics, no direct host disk/VM storage driver, and no new hidden/system/read-only file attributes. This layer does not implement `OpenFile`, DOS INT 21h or Win32 APIs.
* Do not independently mutate the supplied FAT namespace while this state has live handles. A direct unlink or rename would break path-based opens; the adapter owns changes to that namespace. If multiple guests mount one shared image, synchronize externally. FAT no-heap COW requires temporary disk space for an old and new copy of a modified file.
* All native private storage (VM, file state, volume, staging, backing-block data) must remain outside guest-mapped storage. The adapter checks detectable overlaps at attach and against every guest pointer, but unrelated native code could still make unsafe mappings; block-device memory is opaque to this layer. One state per VM/volume attachment, serial execution; no concurrent calls or hook edits.
* IDs may restart at 5 on a fresh attachment. Do not keep HFILE values across detachment, VM reset, or reinitialization. Caller must respect the VM's task ID lifecycle.
* This is not a VMware/Fusion test. The tests use RAM-backed FAT12 and the actual VM dispatch stack framing (no historical software).

## Reproduce

```sh
make test
make sanitize      # ASan + UBSan; no LeakSanitizer on managed runner
make cross CLANG=clang-19
make guest CLANG=clang-19 LD_ARM=ld.lld-19 QEMU_ARM=qemu-system-aarch64
```

`guest` links the real FAT, VM and file adapter together in a freestanding ELF; the same regression cases are executed natively in an emulated Cortex-A57 with no disk devices. COFF object verifies the existing inh Desk build target compiles. On pre-MMU AArch64 code, retain `-mstrict-align -mgeneral-regs-only -ffreestanding -fno-builtin`.

Public compatibility references: Microsoft Learn documentation for [_lopen](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-_lopen), [_lcreat](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-_lcreat), [_lread](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-_lread), [_lwrite](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-_lwrite), [_llseek](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-_llseek) and [_lclose](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-_lclose). Used documented behavior only; neither historical proprietary source nor real binaries were used.
