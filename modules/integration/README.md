# End-to-end Win16 interoperation proof

This standalone test executes an original synthetic MZ/NE executable with two imported Win16 routines. No Microsoft or IBM program/source is included. This is a narrow, measured compatibility milestone, not a fully compatible Windows clone.

1. `fixture_build` constructs a two-segment NE in memory. Code contains two far calls with import relocations (KERNEL ordinal 3, USER ordinal 1), Pascal-order guest arguments, stores results in DGROUP, and uses a test-only exit interrupt.
2. The NE loader validates/relocates segments and assigns selectors. The CPU bus maps them through `w16_mem_map`, with distinct read/write/execute permissions. Both imports resolve to RX `INT 80h` thunk slots; the dispatcher validates the 16-bit guest far-call frame, returns in AX:DX where required, and restores CS:IP/SP.
3. A cooperative scheduler resumes the x86 interpreter at a budget of three guest instructions per slice. The `MessageBox` test adapter reads actual guest caption and text, creates a native window and draws its content; the host harness explicitly acknowledges the simulated dialog with IDOK. This does **not** implement a genuine modal message loop.
4. Check version value 0x05000a03, return value 1, preserved SP, event target/focus, guest copies and expected framebuffer pixels. The same 14 x86 instructions complete in five slices.

`tests/run.sh` runs strict host C11 and ASan/UBSan, and renders a proof image to `evidence/integration.ppm`. `tests/run-arm64.sh` compiles all modules for bare-metal AArch64, links the ELF without libc, then runs the identical test in QEMU `virt`/Cortex-A57. It uses semihosting for test log/exit only, no guest Linux and no host filesystem access inside the guest. The synthetic Win16 program itself still runs through our x86 interpreter. No VMware Fusion execution is implied.

The bootable integrated ISO is a separate milestone. Arbitrary historical Win16 apps, modal dialogs, real persistent disks, interrupts, hardware input, and complete Win16 API/resource behavior are not established by this test.
