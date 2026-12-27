# Win16 resource adapter

Original freestanding C11 implementation of five guest-facing KERNEL services over the existing validated NE reader and Win16 Pascal dispatcher. No historical Windows code/binary; fixtures are hand-authored.

| Ordinal | API | Return |
|---|---|---|
| 60 | FindResource(hModule, lpName, lpType) | AX: resource information handle, 0 failure |
| 61 | LoadResource(hModule, hInfo) | AX: loaded data handle, 0 failure |
| 62 | LockResource(hData) | DX:AX: selector:offset, 0 failure |
| 63 | FreeResource(hData) | AX: 0 success, nonzero failure |
| 65 | SizeofResource(hModule, hInfo) | DX:AX: exact on-disk allocated length, 0 failure or empty resource |

## Integration and safety

Build resapi.c against ../ne/ne.c and Win16. Allocate one resapi state and byte pool in stable disjoint caller-owned storage. State, image metadata, immutable file contents and pool must not overlap VM metadata, global heap or guest writable mappings. res_init starts a new epoch; reinitialization invalidates prior resource handles and is appropriate only after the previous isolated VM has been torn down. Use res_install to register real KERNEL callbacks before NE import resolution. Following successful app_load, register the parsed image and its actual logical module handle using res_register; the parsed image and EXE must stay immutable through unregistration. Additional NE modules can be registered separately. Zero module uses current task's module; valid instance handles translate to their module. The adapter consults the current VM's module/instance records only to validate this relationship.

Each FindResource returns a stable info handle for the resolved record within a registration lifetime. Numeric identifiers have selector zero, low word 0..32767. Names are bounded NUL-terminated guest byte strings, up to 255 bytes; no read crosses a selector. The NE exact lookup is preferred, followed by ASCII case-insensitive lookup for names (not locale-dependent folding). Text "#123" also maps to numeric 123; invalid/overflowing decimal forms fail. No special host object or host pointer is exposed. Module/image mismatch fails.

LoadResource copies the data into the caller's separate resource pool and creates a read-only, non-executable guest segment covering only that resource. Repeated loads of the same info handle return the same data handle and increment a 16-bit saturating reference count; overflow fails without wrapping. LockResource returns a stable guest far pointer at offset zero, not a native pointer. FreeResource decrements the load count; final release unbinds the selector and invalidates the data handle. Info handles remain reusable until unregister; reloading uses a fresh data handle and selector. Final release cannot unmap an active SS/DS/return target; it returns failure without decrementing the final reference. If the trusted host has already externally unmapped the segment, the final Free notifies failure and retires the stale record.

There are separate info/data handle tags (4/5, unlike automatic Win16 global handle tags 6/7), a monotonic 16-bit counter with explicit exhaustion, 96 cached resource records, and 24 registered NE modules. Never reuse resource tokens after free/unregister within the same epoch. Pool allocation reuses holes; no heap allocation, C library, native file I/O or resource-handler callbacks. Maximum mappable resource 64KiB. Find/Size may describe larger or empty resources; Load explicitly rejects them rather than supplying a bogus pointer.

API failures, e.g. no resource/bad handle/unsupported size, return the actual Win16 failure value; malformed Pascal frames are trapped by the existing dispatcher before any side effect. Detailed diagnostics are available via res_error, separately from the VM's core error. Unregister requires all data references released. It is allowed after a module was externally dropped to permit cleanup; stale module registrations are never valid for Find/Size/Load/Lock. Free releases orphaned references. Uninstall requires no registrations; hook ownership is checked before any removal and partial installation rolls back. The host should release all loaded resources, unregister images, and uninstall hooks in its app cleanup callback, before the VM epoch is destroyed.

**Intentional limitations:** the historical UnlockResource macro invokes GlobalUnlock on a resource's HGLOBAL; this adapter uses its own non-discardable RO mapping, so LockResource itself does not change a separate lock counter and does not provide GlobalLock/GlobalUnlock interoperability. A pointer's validity is bounded by the associated load references. No overlay/discard/eviction policy, resource replacement callback, AllocResource, AccessResource, SetResourceHandler, LoadString/menu/icon API, arbitrary >64KB far-pointer arithmetic, or codepage-specific name comparison. The existing NE decoders for string/menu/accelerator resources remain separate. This is not a full Windows resource manager.

## Validation

make test; make sanitize. 147,645 assertions passed on hosted GCC and ASan+UBSan. These include all five ordinals dispatched from synthetic actual stack frames, two parsed original binary NE fixtures, named/numeric selectors, pointer bounds, repeated load/free, wrong modules, zero-resource handling, stale handles/segments, busy and OOM conditions, atomic hook registration, reference and identifier exhaustion. The assertions include repeated saturation/exhaustion cycles, not 147,645 distinct APIs.

tests/cross.sh builds native AArch64 ELF and ARM64 EFI PE/COFF (link-only), without libc/default libraries; tests/qemu.sh runs the standalone ELF under QEMU virt and checks both pass marker and successful exit. Native probe parses the original fixture and dispatches all five functions through Pascal. Compiler flags include -mstrict-align for early ARM64 and -mgeneral-regs-only. All final checks passed; evidence includes the initial cross-link issue (implicit memcpy from structure copies; fixed using explicit field copies). No Mac/VMware or arbitrary third-party app compatibility claim.

References (documented public interfaces only, not implementation):
- Microsoft [Windows 3.1 Guide to Programming, §16.2.5.3](https://bitsavers.trailing-edge.com/pdf/microsoft/windows_3.1/Windows_3.1_Guide_to_Programming_1992.pdf#page=384).
- Microsoft [Windows Programmer's Reference 3.0, FreeResource](https://www.bitsavers.org/pdf/microsoft/windows_3.0/Windows_Programmers_Reference_1990.pdf#page=314).
- Microsoft [The management of memory for resources in 16-bit Windows](https://devblogs.microsoft.com/oldnewthing/20040202-00/?p=40783).
- Microsoft [Win16 resource identifier discussion, MSJ](https://www.pcjs.org/documents/books/mspl13/msj/msj6/).
- [Wine public KERNEL export metadata](https://raw.githubusercontent.com/wine-mirror/wine/master/dlls/krnl386.exe16/krnl386.exe16.spec), only ordinal/sizes cross-check.
