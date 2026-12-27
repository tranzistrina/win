# inh Desk M2.1 / native AArch64 Win16 runtime milestone

This is an experimental independent ARM64 operating-system prototype, not a finished replacement for Windows 3.1. The optical ISO boots native 64-bit ARM UEFI code, leaves boot services, installs its own restricted EL1 translation table and runs the project's original guest programs using an interpreted x86-16 user-mode CPU. No historical Microsoft, IBM or Wine binaries or source are included.

## What changed from M2.0

- Replaced the fixed, test-only import table and handwritten execution wiring with the reusable app_process runtime: NE parsing/relocation, named and ordinal imports resolved against registered KERNEL/USER/GDI exports, RX-only import thunks, bounded cooperative slices, and unload/reset.
- The kernel formats and mounts a **128 KiB volatile FAT12 RAM volume** (not a physical or virtual guest hard disk). It places two independently authored Windows-target NE files in that volume, reads them back byte-for-byte, and launches them sequentially.
- FILEPROB.EXE makes actual Win16 KERNEL file API calls backed by that FAT12 volume: create, write, seek, overwrite, close, reopen, read, reject a write to a read-only handle, and close remaining handles on application teardown. The checked result is LOG.TXT = ABCDWXYZIJKLMN, 14 bytes.
- GDITEST.EXE calls KERNEL.GetVersion and FindResource / SizeofResource / LoadResource / LockResource / FreeResource for its own original RCDATA. Guest instructions dereference ES:BX to read the resource's bytes; the loader verifies that freeing it removes the guest mapping.
- The second guest also calls implemented native USER/GDI adapters: GetClientRect, SetWindowText, GetTickCount, ShowWindow, IsWindow, MoveTo, LineTo, Rectangle, SetPixel, TextOut, PostQuitMessage. A trusted loader supplies HWND/HDC because guest CreateWindow/GetDC are not yet implemented. GetTickCount in this test receives a fixed known value, not a live system time. GDI drawing actually modifies its backing surface and the composed pixels reach the native GOP framebuffer. The tiny font belongs to the project. Title and surrounding status text are rendered by the native presentation layer.
- Corrected the inherited masked-virtual-timer polling race: after observing ISTATUS the counter is read again. It remains a polling test, not a GIC interrupt implementation.

## Results

Host execution of both programs passes:

- FILEPROB: 71 guest x86 instructions, 24 cooperative slices of <=3 instructions, 10 Win16 API calls, normal INT 21h/AH=4Ch exit code 42.
- GDITEST: 109 guest x86 instructions, 37 bounded slices, 18 Win16 API calls, exit 37; 17 unique imported thunks, Pascal stack restored; native composition, resource and app cleanup passed.

Actual AArch64 QEMU virt optical boot with AAVMF/ramfb independently verifies those results after native ExitBootServices and MMU handoff. The 480x270 rendered guest crop (129,600 RGB pixels) is identical to the nearest-neighbor-scaled 240x135 reference rendered by the same guest/module sources on the hosted platform. Known individual line, rectangle, color, focus and resource assertions run in both executions. The main EFI and ISO build are byte-for-byte reproducible. The separately compiled corrupt-NE ISO (DESKFLAGS=-DM2_BAD_NE=1) boots, detects the signature error, resets the VM, executes zero guest instructions or API calls, and leaves the kernel alive; it is a negative test, **not** the downloadable normal image.

Normal ISO SHA-256: 5d03920455b1249d1cafe22e1ce684c6a398549732b0f631e7d4a05f72ad2d25
Normal BOOTAA64.EFI SHA-256: 0ad1fc365ce1610f100cc3cacf7c79340a895c89fd87c9f077c4170b329a467c

See evidence/host-render.txt, kernel-test.txt, serial.log, kernel.png, guest.png, layout.txt, rebuild.txt, negative-test.txt and evidence/negative/.

## Reproduce

With clang 19.1.7, lld-link 19.1.7, xorriso 1.5.6, Python 3, a hosted C11 compiler, Pillow, QEMU aarch64 and AAVMF:

    sh tests/host_render.sh
    sh tools/build.sh
    python3 tests/verify.py
    python3 tests/qemu_kernel.py
    DESKFLAGS=-DM2_BAD_NE=1 sh tools/build.sh negative-build
    python3 tests/qemu_kernel.py --expect-ne-reject --iso negative-build/inh-desk-arm64.iso --out evidence/negative

For nonstandard toolchain directories, see tools/cloud-build.example.sh. Use QEMU ramfb by default; M2.0's VirtIO GPU path rejected a non-linear GOP before ExitBootServices and was not claimed as supported. Firmware choice is explicit. In a VMware Fusion ARM64 VM use an ARM64 UEFI system and disable Secure Boot for the unsigned ISO. **M2.1 normal optical boot passed on the physical MacBook Air M5 in VMware Fusion on 2026-12-27.** See [Fusion test evidence](../docs/FUSION-M5-2026-12-27.md). The QEMU-only pixel comparison and corrupt-NE test have not been independently repeated in Fusion. Do not choose an x86 guest profile.

## Remaining compatibility

No physical-disk driver or persistence, no DOS kernel, no general GUI/user input, no arbitrary EXE selection, no full Win16 API or CPU, no legacy DLL execution, no full process initialization, no multiple concurrent guest VMs, no network stack. The original programs are compatibility probes rather than historical Windows applications. M2.1's guest API calls are actual implementations for the documented subset, but the boot flow is a test harness with trusted pre-created resources and finite execution limits. It is not a full Windows 3.1 clone and should not be advertised as such.

Original module snapshots live in modules/. Root project license is MIT; the separate NO_CLAUDE note is an author preference, not an additional MIT license restriction.
