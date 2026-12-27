# End-to-end Win16 NE resource apps

This acceptance module runs three original Windows-target NE binary fixtures through the project's real app runtime, not a simulator of API results. The native application runner parses the file, applies NE named/ordinal import relocations, constructs x86 guest code/data/stack, runs CPU instructions in bounded slices and dispatches five KERNEL resource calls through genuine far Pascal frames. Fixtures contain only code and data produced for this project.

- examples/RESOURCE.EXE: finds RCDATA #1 (KERNEL.FindResource **by name**, others **by ordinal**), obtains size, calls LoadResource twice, confirms shared handle via caller inspection, locks the resource, reads the four-byte signature `ROK!` through guest ES:BX instructions, frees both handles, exits 42.
- examples/STALE.EXE: same, then deliberately reads the final freed mapping. Correct behavior is a controlled X86_MEMORY fault rather than accessing reused/native storage.
- examples/LEAK.EXE: leaves one loaded reference, exits 42; real native application cleanup frees that reference before unregistration and VM reset.

Original machine code and complete NE layout are in tests/gen.py. Regenerate with `python3 tests/gen.py build`; compare build/normal.exe, stale.exe, leak.exe with examples files. Parser sees one resource, two guest segments, five resolved imports. Global resource bytes are mapped RO/NX, not exposed to host I/O.

The app lifecycle is important: install resapi in app_services.configure, then after app_load succeeds register p.module and &p.image before app_run. In app_services.cleanup, release all remaining refs, unregister modules, uninstall hooks. The test explicitly validates each result and cleanup, including guest SS:SP return to the initial value and loaded selector invalidation. The fixture is a test program, not a full Windows application or claim of running third-party Windows apps.

## Results/reproduce

```sh
make test
make sanitize
tests/run-arm64.sh
```

201 hosted assertions passed for the three programs; same tests under ASan+UBSan passed. Native AArch64 bare-metal QEMU ELF (no unresolved symbols) ran the same scenarios and reported:
`ARM64 NE RESOURCE APP PASS: real guest far calls, ES:BX data, stale pointer fault, unload cleanup`.

The ARM64 test reuses the project integration's explicitly named bare-metal semihosting runtime; small GCC/Clang target integer headers included for setups without sysroot. No original Windows images, VMware Fusion, user laptop or host OS APIs are involved. Full OS ISO integration belongs to the kernel project.

The resapi limitations remain in ../resapi/README.md (in particular its independent RO handles do not implement Win16 GlobalUnlock macro interoperation or discardable huge resources).
