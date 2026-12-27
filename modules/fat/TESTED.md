# Verification

* GCC, strict C11 warnings as errors: 10 groups, 11,241 passed check expressions.
* Same deterministic corpus under AddressSanitizer + UndefinedBehaviorSanitizer: 10 groups, 11,241 passed, no diagnostics. Host LeakSanitizer disabled because this runner restricts ptrace.
* FAT12 and FAT16 mtools/dosfstools independent interoperability: both module-authored test volumes passed fsck.fat 4.2 read-only; mcopy imported saved data byte-for-byte; the module read files written by mtools on each volume and on fresh mkfs.fat FAT12/16 volumes. Exporter 17 checks; four imports of 13 checks each.
* Independent project M1.1 boot-medium integration check: mounted its FAT16 boot image, audited it, traversed /EFI/BOOT, and read/verified the MZ signature of BOOTAA64.EFI; 13 checks. Not a VMware boot test.
* LLVM/Clang 19.1.7: freestanding AArch64 ELF and ARM64 EFI-compatible COFF compiled; ELF had no undefined references. Strict ARM alignment and no libc needed.
* Actual bare-metal AArch64 QEMU Cortex-A57 guest: W31F-ARM64: PASS; exit status 0. No laptop or Fusion involved. Guest used an explicit RAM block device, not a real storage driver.
