# inh Desk M2.0 — ARM64 Win16 integration proof

**Bootable unsigned ARM64 UEFI optical image, built from independent original code.**
This is an experimental compatibility-system milestone, not Microsoft Windows 3.1,
a port of its proprietary sources, or a claim that arbitrary historical applications
work. No Windows/IBM binaries, historical UI assets, or Microsoft code are included.

![Real post-UEFI M2.0 guest rendered in QEMU](evidence/kernel.png)

## Что уже запущено

1. AArch64 UEFI loads the ISO optical boot image and its ARM64 PE application.
2. The system obtains a compatible linear GOP framebuffer, memory map and optional
   ACPI PL011 UART, shuts down firmware boot services and switches to its own stack.
3. Native EL1 code verifies a bounded arena, BRK/ERET, changes TTBR0 to its own
   restricted identity-mapped, W^X 4 KiB tables, tests translation, guard VA zero,
   write protection, memory, BRK/ERET again and the masked generic timer.
4. Only after these checks pass: the kernel constructs one original 896-byte
   MZ/NE test executable in guest RAM (`src/ne_fixture.h`). The NE loader parses its
   two segments, resolves two imports through controlled guest thunk selectors
   and relocates its far calls. This is not yet a filesystem-backed program loader.
5. The cooperative task scheduler executes the guest using the bounded, portable
   16-bit x86 interpreter written in C, not a second x86 operating system.
   The guest executes 14 instructions across five scheduling slices: calls
   KERNEL.GetVersion and USER.MessageBox through the Win16 Pascal ABI, saves API
   results in guest memory, then exits through its original synthetic test trap.
6. USER.MessageBox reads the actual guest far-pointer strings, creates and
   focuses a window in the native window-management module, renders the guest
   message "HELLO FROM WIN16" and its caption "INH TEST". The API automatically
   returns IDOK in this one fixture; the dialog remains visible as a proof of
   rendering. The real GOP framebuffer receives its pixels through the native
   RGB-to-GOP format conversion, with pitch, bounds and full readback checks.
7. With no remaining runnable test tasks, the kernel stops at a WFE loop.
   It does not enter firmware event services or wait for keyboard input.

## Verified / действительно проверено

- Repeated builds with Clang/LLD 19.1.7 and xorriso 1.5.6 were byte-identical.
- Stdlib-only independent verifier followed UEFI El Torito, FAT16, the outer
  ISO9660 tree and PE/COFF headers: boot/visible EFI match, machine 0xAA64,
  EFI subsystem, no imported host DLLs, base relocations present.
- QEMU AArch64 `virt`, Cortex-A72, TCG, 256 MiB, AAVMF/EDK2, optical SCSI CD,
  `ramfb`: verified actual boot, separate serial diagnostics and QMP screenshot.
  Every one of the 129,600 scaled window-surface GOP pixels (480×270) matched
  the independent original host integration renderer's 240×135 RGB surface.
- Separately compiled negative ISO with `M2_BAD_NE=1`: corrupted MZ signature
  rejected before NE relocation or CPU execution, no guest surface drawn; kernel
  memory/exception/timer tests and clean halt preserved.
- Platform rejection test with `virtio-gpu-pci`: this AAVMF setup did not provide
  a supported mapped linear framebuffer; kernel rejected it before
  ExitBootServices. **This adapter was not successfully booted.**

Evidence: `evidence/kernel.png`, `evidence/guest.png`,
`evidence/serial.log`, `evidence/layout.txt`, `evidence/kernel-test.txt`,
`evidence/rebuild.txt`, `evidence/negative/`, `evidence/platform-reject/`.
The host-render reference at `tests/guest-reference.ppm` was produced by the
previous independent cross-module integration test, not copied from the VM.
The module source manifest is in `docs/module-sources.sha256`. Those modules
have independent test suites upstream; this snapshot has the integration tests.
The unchanged M1.2 source/evidence manifest is retained as provenance.

## Try it in an ARM64 VM

Use `out/inh-desk-arm64.iso` (not the ZIP and not an x86 virtual machine).
On an Apple Silicon Mac, create a custom ARM64 UEFI VM in VMware Fusion, with
Secure Boot off and CD/DVD set to this ISO. Boot from the optical device.
A blank virtual disk is optional for the experimental image; it does not install
or access a disk. If the firmware provides no compatible mapped linear GOP,
the kernel will refuse to leave firmware services. Use VM controls to power off.

**VMware Fusion on the physical Mac has not been tested**: current cloud testing
uses QEMU/AAVMF, and supported graphics/MMU regime differs between hypervisors.

## Reproduce

Tools: Clang/LLD 19.1.7 (with builtin freestanding headers), xorriso 1.5.6,
Python 3; QEMU ARM64/AAVMF and Pillow for screenshot tests. The boot image is
unsigned and has no OS runtime dependency. Build arguments and environment
may be overridden for other toolchain locations (see `tools/build.sh`).

    sh tools/build.sh out
    python3 tests/verify.py out/inh-desk-arm64.iso
    (cd out && sha256sum -c SHA256SUMS)
    sh tools/build.sh rebuilt
    cmp out/inh-desk-arm64.iso rebuilt/inh-desk-arm64.iso
    cmp out/BOOTAA64.EFI rebuilt/BOOTAA64.EFI
    python3 tests/qemu_kernel.py

    DESKFLAGS=-DM2_BAD_NE=1 sh tools/build.sh negative-build
    python3 tests/qemu_kernel.py --expect-ne-reject --iso negative-build/inh-desk-arm64.iso --out evidence/negative

The QEMU test requires a writable temporary directory for independent firmware
vars and captures. It does not use a physical disk or network. AAVMF, QEMU,
QEMU_DATA_DIR and QEMU_MODULE_DIR may select installed versions. The following
platform refusal test describes the observed AAVMF configuration only:

    python3 tests/qemu_kernel.py --gpu virtio-gpu-pci --expect-platform-reject --out evidence/platform-reject

The proper packaging target contains the positive ISO only; the intentional
negative build is not distributed as the main image.

## Limits / следующее

Native kernel and compositor are ARM64; guest x86 instructions are interpreted.
This is the first **integrated execution proof**, not a complete Win16 system.
Own tables retain firmware's compatible MAIR/TCR regime and mapping attributes,
no EL0 process isolation thus far. Hardware IRQs, GIC, keyboard/mouse/storage
drivers, installation, filesystem-backed executable loading, modal MessageBox
input, broad Win16 API/GDI, process scheduling and memory isolation, x87, full
32-bit x86 instruction set, DLL loader and original applications remain work.
The private guest segment map checks permissions and bounds in this test, but
is not an independent hardware process address space. The VM's real desktop
does not yet accept input after EBS; the static test window makes this explicit.
Full feature or pixel compatibility with Windows 3.1 requires separately
licensed test binaries and much more comprehensive testing.
