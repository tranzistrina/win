# Win16 application launcher

Original freestanding C11 launcher over the existing `app_process` runtime. It reads a selected executable by canonical DOS 8.3 path into a caller-owned buffer, resolves/executes it via the NE loader and x86 interpreter, holds file bytes alive until unload (NE resource views may point into the byte image), and erases the loaded image after unload or a failed read/load. No native execution, no arbitrary host filesystem access, and no allocation.

- `launch_init`: requires disjoint, initialized empty app process, arena, heap, context and image. Mount/source and service callbacks are trusted; serialize calls and keep all objects alive.
- `launch_list`: browses one directory via a trusted filesystem source, lists directories and EXE aliases only, returns written/total separately. A short capacity truncates listing but reports total. Unsupported DOS filename characters and dot entries are excluded by FAT adapter; no traversal, drive prefix, empty component or trailing separator.
- `launch_open`: validates path, .EXE extension, referenced file stat, exact nonempty size and complete read. Invalid NE/import uses existing app diagnostics. No guest code executes before `launch_step`.
- `launch_step`: bounded cooperative execution, returns existing runtime status and budget.
- `launch_close`: performs service cleanup, resets VM and clears image. No concurrent applications or list while a guest is active.
- `launch_fat_source`: concrete FAT12/16 adapter. Generic `launch_fs` supports future ISO9660/VFS adapter without changing guest loader.

Only a conservative ASCII DOS 8.3 subset is selectable, with optional leading slash. Native callers must supply valid nonaliasing output pointers; the guest cannot access this native API directly. Application choice is a trusted host action; a graphical launch menu and real persistent disk driver are separate milestones.

## Tests

`make test`, `make sanitize`, and `make guest`. The latter cross-compiles all modules to freestanding ARM64 with no undefined symbols and runs the same test body in QEMU using semihosting. Override CLANG/LD_ARM/QEMU_ARM/ARMFLAGS to match the available toolchain.

43 assertions validate root/nested listing, capacity, lowercase canonical paths, rejected traversal/drive/doubled separators, missing/empty/damaged NE, selected PROBE.EXE and APPS/FILEPROB.EXE (real Win16 kernel and file API far calls, exit 0/42), verified LOG.TXT bytes, no second launch while active, cleanup and buffer erasure, short/failed I/O. Host, ASan/UBSan and real AArch64 QEMU PASS. No physical-disk driver or Fusion test in this module.
