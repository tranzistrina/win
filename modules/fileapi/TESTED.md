# Verification
* Host GCC strict C11 with -Wall -Wextra -Wpedantic -Werror: 417 passed test/check expressions (includes per-call ABI checks for stack and return registers). Actual Win16 vm, FAT12 RAM fixture, six registered KERNEL hooks.
* AddressSanitizer + UndefinedBehaviorSanitizer: same 417 passed, no diagnostics. LeakSanitizer disabled because runner restricts ptrace.
* ARM64 COFF object compiled using clang-19 with -mstrict-align; linked native bare-metal ELF of the same suite and the VM/FAT/file modules had no undefined symbols or libc dependency.
* Actual Cortex-A57 QEMU guest with synthetic FAT12 disk in RAM, no storage/network devices: W16-FILE-ARM64: PASS; exit status 0.
* Test vectors include hook registration rollback; every file ordinal; normalized paths; ordinary create/overwrite/truncate; holes and zero-byte extension; signed seek/overflow; read-only/access and symmetric sharing; independent positions; stale/foreign/task handles; dropped task cleanup; full table and exhausted ID; bad/far pointers; guest permission checks and stack-return validation; staged short read; read failure on second cluster without modifying guest bytes; backend write error leaves position unchanged; bound private staging rejected; detach removes exports.
* No Mac/VMware Fusion testing, no physical disks and no original Windows program binary used.
