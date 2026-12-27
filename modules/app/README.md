# Win16 application runtime

A standalone, reusable execution boundary for the project's original NE reader, x86 interpreter, Win16 ABI, and cooperative scheduler. It runs **guest** code via the interpreter on ARM64. It never uses an NE address as a native function pointer, never executes the DOS stub, and performs no DOS/host system calls. A successful run of our probes does not imply compatibility with all Windows 3.1 applications.

## Usage and lifetime

Allocate one app_process in stable caller-owned storage, with disjoint guest segment and global-heap arenas. There is no native heap allocation. Use app_init once for each new process object (or after explicitly unloading). app_load is accepted only in APP_EMPTY. A failed accepted load completely resets VM state and leaves APP_EMPTY, with its diagnostic retained. A successful load leaves APP_RUNNABLE:

    app_status result = app_init(&proc, segment_arena, segment_bytes,
                                  global_heap, heap_bytes);
    if (result != APP_OK) return result;
    result = app_load(&proc, immutable_exe, exe_size, "MYAPP", &services);
    if (result != APP_OK) return result;
    // In a kernel service/outer scheduler, run a finite slice:
    uint32_t used;
    result = app_run(&proc, 500, &used);
    // APP_BUDGET -> ready for a later slice, APP_STOP -> normal exit,
    // APP_FAULT -> stop and inspect diag. No automatic endless loop.

Maintain the immutable EXE byte buffer through unload. Inspection via proc.image (resources etc.) borrows that buffer. All buffers, app_process, services configuration, and the trusted callback context must stay valid for the duration of their use; never move/copy an initialized app_process or hand it to untrusted guest code. The optional module name parameter is a trusted caller-supplied ASCIIZ label (31-byte maximum), *not* an executable filename or a request to search on disk. Native callers must not alias runtime result storage with the object/arenas or modify active internals. This is a cooperative single-threaded module, not thread-safe.

app_run executes at most the requested number of guest instructions (see x86_run's counting semantics). Zero budget is permitted and runs no instructions. It delegates each slice to a one-slot task scheduler. On budget exhaustion the process remains resumable. On fault/exit the task is reaped, and code/data remain available for trusted debugging until app_unload. Fault diagnostics include phase, NE error offset and segment, import name/ordinal and Win16 ABI error, last decoded CPU fault, and scheduler error. diag.abi is a gateway-level diagnostic; a guest-visible API failure that returns normally is not necessarily a CPU fault. instructions, slices, and api_calls are saturating counters.

app_unload is required before reusing arenas or loading a different EXE. It safely discards the whole private VM and all guest global/local heap blocks, bindings, thunk table, instances and task state, even when local handles were not freed. Guest selectors and object identities may be reused by an entirely fresh VM: never keep a far pointer/handle across unload. The caller must enforce this lifetime for any external objects/GUI/file handles as well. Arena contents are not a secure data-erasure facility; no old bytes are mapped into a new guest (NE copies/zero-fills its assigned segments and Win16 global allocation zeroes allocated memory). app_load, app_run and app_unload reject reentrant calls during a slice/configuration/cleanup. Do not call app_init from those hooks.

## Configuring APIs

Built-in KERNEL services need no callback. Use app_services to register external services before linking. Its configure(ctx, vm) runs once per valid NE load attempt, before import resolution. Use w16_module_add and verified w16_hook_known declarations for native USER/GDI/KERNEL-file adapters; only actual registered exports resolve. A custom trusted hook can use w16_hook_add with an explicit signature. No generic host symbol lookup, DLL loading, or fake import stubs exist. The matching cleanup(ctx, vm), if supplied, runs exactly once on rollback or unload after services were accepted (including partial setup failure). It must release resources owned by that adapter. Reset then removes all VM-local registrations. Use only deliberate trusted registration, not a module name parsed from an untrusted file as a host operation.

## Guest address space and stops

- At most W16_MAX_REGIONS-1 (currently 63) NE segments, bound to exact selectors starting at 0x1007 with step 8. The 64-region Win16 limit also counts runtime allocations and a thunk segment; fewer segments leave more dynamic space. Collisions and exhaustion fail, never silently remap. RX-only/executable-only code and read-only or RW data reflect the on-disk segment bit 7. Data and global allocations are NX in the interpreter.
- An automatic writable data segment, file-backed CS:IP and a valid writable stack are required. Initial local heap is attached to the reserved tail of DGROUP; a conflicting explicit stack/heap layout is rejected. Guest DS/ES and SS:SP start from loader-provided selectors/offsets. No historical startup-register protocol, PSP or DLL initialization is synthesized.
- A dedicated RX selector 0x5007 holds at most 128 two-byte INT 80h stubs, one per deduplicated module/resolved ordinal. An import by name and its ordinal alias share a slot. The CPU bus rejects odd entry and out-of-range fetches, and the interrupt callback checks exact original instruction address, slot, selector, vector, bytes and post-INT IP before dispatch. Direct INT 80h in app code never dispatches. A far return to the thunk segment itself is rejected; the Win16 ABI validates the entire argument/return frame and executable return address. Only registered import targets enter the native adapter. RX protection applies to guest operations, not arbitrary trusted native writes.
- INT 21h/AH=4Ch is a narrowly implemented process-exit event with AL status (not a DOS environment). Other interrupt vectors/operations are not implemented. Nonexistent or misbehaving API callbacks trap. A budget-expired process keeps its guest state and can be scheduled again or unloaded by the caller.
- The guest is not a trusted native program. Even a parse-success result has no authority over the host. Native service adapters must validate their guest-derived values, implement permission/policy boundaries, and avoid side effects when returning a dispatch error.

## Tests

Run from this directory in the modules tree:

    make test sanitize
    tests/run-arm64.sh

The latter needs Clang, LLD and QEMU virt; uses the existing integration/tests/a64_runtime.c, a64_runtime.h, a64_entry.S, a64_probe.ld as the project's shared bare-metal test harness. Set CC/LD/QEMU and optionally CPPFLAGS for a nonstandard toolchain. The semihosting logging is test infrastructure only, not part of app.c. No Windows binaries or personal computer are needed.

Our two fixtures: independent NE PROBE.EXE (generated from the NE module's probe; actual far call and DX:AX writes); separate handwritten EXE with ordinal and named alias for KERNEL.GetVersion and USER.MessageBox. The USER hook is an explicit test adapter, not a complete native implementation. Negative tests exercise unresolved and corrupted imports, deliberately conflicting selector/module registration, partial-setup rollback, code write/data execute denial, a forged direct INT 80h, odd/out-of-range thunk, an attempted guest write into RX thunk, invalid stack, infinite loop budget, dispatch error, heap cleanup and repeated loads. Test reports are in evidence/. 224 checks passed on hosted and ASan/UBSan builds, and the same suite completed on native AArch64 code under QEMU virt.

## Compatibility limits

No multi-app shared Win16 VM, dynamic loading/GetProcAddress glue, historical EXE/DLL startup registers, guest DLL execution, segment sharing, import OS fixups, full CPU emulation, task messaging UI, or full USER/GDI; the parent project builds those adapters separately. A single trusted VM per application is deliberate isolation; no native memory or files are reachable unless explicitly registered by a trusted module adapter. Neither the full OS boot ISO nor VMware Fusion is tested here.
