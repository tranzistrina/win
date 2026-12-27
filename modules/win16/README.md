# Win16 KERNEL core for inh Desk

This is **native, freestanding C11** implementing a limited part of the 16-bit guest-facing ABI. Handles and far pointers in guest registers are numeric 16/32-bit values, independent of CPU native addresses. It is not a copy of Microsoft's kernel, does not execute x86 itself, and does not boot or claim general Windows 3.1 compatibility. Everything here, including fixtures, was written for this project. No historical Windows/OS2 archive, binaries, assets or implementation code were used.

## Integration, not a simulator-only API

Build `memory.c local.c objects.c dispatch.c`; include `win16.h`. The caller owns a `w16_vm`, a byte arena for global allocations and any native storage borrowed by loaded segments. No malloc, syscalls, I/O, floating point, global mutable state or required libc. Each VM is single-threaded; serialize calls. Keep the VM and backing buffers alive, at stable native addresses, until last use. Native pointers in the VM are **not guest data**: never serialize the VM, expose its address, or forward its fields to guest code. The optional `freestanding/` headers use GCC/Clang target type macros for cross environments without an installed C sysroot. For early AArch64 kernels with translation disabled, use `-mstrict-align -mgeneral-regs-only -fno-builtin -ffreestanding`.

1. `w16_init(&vm, pool, sizeof pool)` sets up KERNEL; `vm.kernel` is its guest handle. Do not reinitialize a VM while old guest code/handles remain reachable: initialization starts a new identity epoch.
2. After loading a validated image, `w16_seg_bind_at(&vm, ne_selector, bytes, length, flags)` retains exactly that selector. Allocate separate backing stores for global heap, external segments, and metadata. Overlapping aliases are rejected even if their rights differ. Choose READ/WRITE for data and READ/EXEC for code; don't gratuitously mark data executable. Use `w16_seg_bind` when the caller does not need to choose the selector.
3. For an x86 bus map, translate its access enum **explicitly** to W16_SEG_READ=1, W16_SEG_WRITE=2, W16_SEG_EXEC=4; do not cast an arbitrary CPU enum. `w16_mem_map(&vm,w16_ptr(sel,off),n,permission)` returns a real native span or NULL, without modifying guest bytes or diagnostics. Use it **only on the trusted side**; do not cache it across a service that might move/free the memory. `w16_mem_check/read/write/fetch` expose checked alternatives with diagnostics. Reads/copies use all-or-nothing range checks; strings never cross a selector boundary.
4. Register guest modules/instances/tasks as needed; then `w16_task_switch` sets the current task. For the default local heap reserve an unoccupied subrange of writable external DGROUP and call `w16_local_attach(vm, ds, first, end_exclusive)`. Do not overlap NE initialized data or the actual guest stack. The loader/host, not this library, determines the range.
5. The loader can call `w16_export_resolve(vm, module, name, 0, &ord)` or supply NULL and a nonzero ordinal, then choose its own **synthetic guest address** for a far-call trampoline. The resolved result is an ordinal, **not** a host code address. Only implemented or bound exports resolve. The interpreter/harness must recognize its own trampoline selector+offset and trap vector, not accept an unrelated guest INT as a KERNEL call.
6. On such a trap pass registers to `w16_dispatch_ord/name` with the target module. On success copy back AX, DX, CS, IP, SP; stack cleanup and RETF were already completed. Do **not** execute an extra RETF or pop the arguments again. An error is a host-side trap; leave the CPU registers untouched. Guest API failures (for example allocation OOM or invalid handle) instead return normally with the API's failure sentinel and `w16_last_error` diagnostic.
7. For application callbacks register known signatures via `w16_hook_known(vm,module,ordinal,proc,cookie)` or define a validated custom signature with `w16_hook_add`. Hook input parameters are *values*, not native pointers. Check/read/write guest memory through the API. On a non-OK hook return the VM does not commit guest registers, but cannot undo external side effects. An adapter must validate first and perform no irreversible work on a trap. Recursive dispatch, removing an active registry entry or freeing an active SS/return CS are refused. Unregister hooks, drop noncurrent tasks, then instances/modules and borrowed segments when finished. The host owns global allocation lifetimes; dropping a task is not automatic sweeping.

## Built-in guest exports (21)

| KERNEL ordinal | API | Return |
|---|---|---|
| 3 | GetVersion | DX:AX, virtual profile 0x05000A03: Windows 3.10, DOS 5.0; no actual DOS service implied |
| 5, 7–11 | LocalAlloc, LocalFree, LocalLock, LocalUnlock, LocalSize, LocalHandle | AX; LocalLock is a **near** offset in the supplied guest DS |
| 15–22 | GlobalAlloc, GlobalReAlloc, GlobalFree, GlobalLock, GlobalUnlock, GlobalSize, GlobalHandle, GlobalFlags | GlobalLock returns selector:offset in DX:AX; GlobalSize and GlobalHandle also use DX:AX, the rest AX |
| 36 | GetCurrentTask | AX |
| 47 | GetModuleHandle | AX, case-insensitive registered base name, NULL/current, or a zero-high-word module/instance identifier |
| 88, 90 | lstrcpy, lstrlen | far destination in DX:AX or byte count in AX |
| 107, 152 | SetErrorMode, GetNumTasks | previous per-task mode / number of registered tasks in AX |

The return column describes the documented guest values, not undocumented contents of scratch registers of specific Windows releases. For a WORD result DX is preserved; VOID preserves AX and DX. No host diagnostic numbers are misrepresented as MS Windows error numbers. Unknown handle, selector, unsupported flags, bounds, permissions, lock state, unavailable export, invalid frame, and invalid return target have distinct diagnostics. Diagnostics are per task (or bootstrap if no task); switching task context and CPU address translation preserve them.

**Far Pascal ABI.** Arguments are pushed left-to-right. SS:SP at entry points at the little-endian return IP, then return CS, then arguments in *reverse declaration order*. Each word uses 2 bytes; DWORDs and FARs use 4 little-endian bytes (FAR: offset then selector). For example `GlobalAlloc(0x0002,0x00000100)` appears on the stack as `retIP, retCS, 0100h, 0000h, 0002h`, low-address first. All bytes, plus execute permission at return CS:IP, are checked **before invoking a handler**. Frames cannot wrap at 64 KiB; a valid frame ending exactly at 0x10000 leaves 16-bit SP=0. Only far Pascal, not cdecl/varargs/interrupt-stack calling conventions.

**Callbacks** (signatures only, not pretend implementations): USER: MessageBox #1, PostQuitMessage #6, GetTickCount #13, GetClientRect #33, SetWindowText #37, ShowWindow #42, IsWindow #47, DestroyWindow #53. GDI: LineTo #19, MoveTo #20, Rectangle #27, SetPixel #31, TextOut #33. File I/O is on **KERNEL**: _lclose #81, _lread #82, _lcreat #83, _llseek #84, _lopen #85, _lwrite #86. These entries are **unsupported until bound** to native implementations, not linked to the host filesystem by default. Synthetic tests bind callbacks for SetPixel, PostQuitMessage and _lread. Window/GDI, FAT and NE functionality belongs to other modules.

## Memory subset and finite limits

* 64 live global/borrowed segments combined, one contiguous caller arena, 1..65536 bytes per nonempty segment. `GlobalAlloc` supports FIXED, MOVEABLE, ZEROINIT, and DISCARDABLE with MOVEABLE. Zero-length movable allocation creates a discarded handle. Fixed-zero and >64 KiB allocations are rejected. Guest allocations never expose previous native bytes: even unspecified new bytes are initialized to zero. Sizes are exact requested bytes; placements are 8-byte aligned within the arena.
* Fixed global handle equals its selector. Movable global handle is separate; only a validated selector can address data. An automatic selector never silently wraps: descriptor indices 32..8190, less any used by explicit NE bindings. Used indices (including alternative TI/RPL spellings) are retired until the entire VM is destroyed. Module/instance/task IDs have a separate finite monotonic series with disjoint type tags; only explicit registrations are recognized. No arithmetic-selector huge pointers, LDT hardware, aliases, paging, DOS PDB or privileged guest operation.
* For **protected-mode** nondiscardable global allocations, GlobalLock returns a stable selector without increasing lock count; for discardable blocks a byte lock count nests. Locked discardable objects refuse free, reallocation and discard. GlobalUnlock returning zero on final release is not an error. When supported, reallocation preserves the same guest handle, copies retained bytes even across overlapping physical ranges and zeroes growth. On OOM or unsupported options it leaves old allocation unchanged. Zero+MOVEABLE discards a discardable unlocked block; a later nonzero reallocation restores it. GMEM_MODIFY changes a movable block's discardability without resizing. No eviction/compaction policy, DDE/share flags, automatic data-segment lock emulation or arbitrary global flag combinations.
* Up to 96 live local blocks across registered DGROUP heaps. Fixed handles are actual near offsets; movable handles point to a 2-byte DGROUP cell and LocalLock returns a separate near data offset. Cells are descriptive, not trusted as authoritative metadata. Local storage is zeroed and lock saturation never wraps. To prevent a stale local handle becoming valid for another object in the same DS, freed fixed offsets/handle-cell addresses **are not recycled**; movable *payload* space is reusable. This favors deterministic safety over historic allocation policy. A small or very long-lived heap can exhaust its ascending allocation prefix early. No LocalInit/LocalReAlloc, local discard/compaction/purge, or full local heap ABI; registration is host-side.
* 24 modules, 32 instances, 16 tasks, 64 additional native export hooks, 12 parameters per hook. Module and export names here are printable ASCII without whitespace, slash or colon, 1..31 bytes, case-insensitive, not full filenames or arbitrary NE names. The subsystem models identity/error state, not task scheduling or all DOS/Windows loader globals. SetErrorMode stores the mask; it doesn't introduce DOS error UI.
* Writes to an undersized lstrcpy destination fail without altering it. Overlapping copies have memmove semantics; unterminated strings fail. ANSI bytes are copied raw, without DBCS conversion or locale collation. `lstrlen` returns the 16-bit length bit pattern, not a host signed int.
* No API conformance was inferred from running original Windows or third-party applications. A small test suite succeeding does not establish API parity.

## Reproduce

On a host with a C11 compiler:

```sh
make test
make stress
make sanitize      # GCC ASan+UBSan; Linux host
```

For native target checks with clang and LLD installed:

```sh
CLANG=clang LLD=ld.lld LLDLINK=lld-link ./tests/cross.sh
QEMU=qemu-system-aarch64 ./tests/qemu.sh
```

`cross.sh` builds an ARM64 ELF + PE/COFF link probe, both without a C runtime; `qemu.sh` executes the standalone ELF and requires an explicit pass marker **and** successful semihosting process exit. The PE file is **link-only**, not a deliverable OS or EFI installer. Host tests use synthetic stack frames; the native probe tests only its declared paths. For an NE binary traversing the actual CPU and file/window adapters see the separate integration suite.

Final validation: 10 functional groups / 17,211 checks (including cycling the available auto-selector IDs), 12,000 deterministic allocator operations / 401,558 content/state comparisons, repeated with ASan+UBSan. Separate native ARM64 smoke test passed under QEMU TCG. Logs are in `evidence/`; they include the initially failed clang and pre-strict-align ARM attempts for reproducibility. No tests on the user's Mac/Fusion were performed by this module.

## Interface references

* Microsoft, [Windows 3.1 Programmer's Reference, vol. 1](https://bitsavers.trailing-edge.com/pdf/microsoft/windows_3.1/Windows_3.1_Programmers_Reference_Volume_1_Overview_1992.pdf), and [3.1 Guide to Programming, chapters 15–16](https://bitsavers.trailing-edge.com/pdf/microsoft/windows_3.1/Windows_3.1_Guide_to_Programming_1992.pdf): protected-mode global/local memory behavior and 16-bit ABI.
* Microsoft [KB 61285, Global Lock Count Changes in Windows 3.x](https://ftp.zx.net.nz/pub/Patches/ftp.microsoft.com/MISC/KB/en-us/61/285.HTM) and [16-bit calling conventions](https://devblogs.microsoft.com/oldnewthing/20040102-00/?p=41213): semantics, argument order and return registers.
* Microsoft [GetVersion history](https://devblogs.microsoft.com/oldnewthing/20190627-00/?p=102626) and [KB 92936 archive](https://jeffpar.github.io/kbarchive/kb/092/Q92936/): version packing.
* Wine's **public export metadata only** was used to cross-check names, ordinals and parameter widths: [KERNEL](https://raw.githubusercontent.com/wine-mirror/wine/master/dlls/krnl386.exe16/krnl386.exe16.spec), [USER](https://raw.githubusercontent.com/wine-mirror/wine/master/dlls/user.exe16/user.exe16.spec), [GDI](https://raw.githubusercontent.com/wine-mirror/wine/master/dlls/gdi.exe16/gdi.exe16.spec). No third-party implementation code is included.
