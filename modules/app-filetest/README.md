# Original NE file-system integration probe

This is a test of the **real shared inh Desk app runtime** plus the six Win16 KERNEL file hooks and native FAT12/16 module. All source and the synthetic NE program are original; no Windows/OS2 code, historical executable, host file-system pass-through, or actual disk is used.

`make_fileprobe.py` builds FILEPROBE.EXE and an equivalent C byte fixture. It emits a small MZ/NE (Windows-target) with original x86-16 instructions, two segments (code and automatic data/stack), KERNEL imports by both ordinal and name, and actual far relocations. The program performs ten far calls in Pascal order:

1. _lcreat("C:\\log.txt",0)
2. _lwrite(...,"ABCDEFGHIJKLMN",14)
3. _llseek(...,4,0)
4. _lwrite(...,"WXYZ",4)
5. _lclose(...)
6. _lopen(...,0)
7. _lread(...,32)
8. _lwrite on readonly handle (expects ffff)
9. _lclose(...)
10. _lopen again (intentionally leaves one handle open)

It stores the actual guest results in DGROUP and exits via INT 21h AH=4Ch with code 42. The shared runtime parses and relocates its image, resolves and deduplicates all six imports, interprets machine code and genuine far-call frames, dispatches FAT file operations, and cooperatively schedules the guest with three-instruction quanta. Native harness checks the saved AX/DX results, original stack pointer, six import thunks and ten calls, actual byte content of LOG.TXT (ABCDWXYZIJKLMN, 14 bytes), the identical bytes read by the guest, and FAT consistency both before and after unloading. It deliberately omits one close to test adapter teardown.

The same image runs a second time with readonly FAT media: _lcreat and the corresponding operations result in guest HFILE_ERROR, while the subsequent open/read returns the preserved exact bytes. A third load edits one relocation to a structurally valid but unavailable KERNEL ordinal and checks that configured hooks and handles are rolled back before any guest executes. This proves an original guest through all layers; it is **not** evidence of running actual Microsoft/third-party Windows software or hardware persistence.

## Run

From this directory beside sibling `app/`, `ne/`, `x86/`, `win16/`, `tasking/`, `fat/`, `fileapi/` and `integration/`:

```sh
make test
make sanitize    # managed runner: ASan/UBSan, LSan disabled
make guest CLANG=clang-19 LD_ARM=ld.lld-19 QEMU_ARM=qemu-system-aarch64
```

The test reconstructs all fixtures deterministically. `guest` links the full native C stack without default libraries (the original sibling integration harness provides a small freestanding memcpy helper for the interpreter's compiler-emitted copy). QEMU Cortex-A57 uses only RAM; no real disks, network, laptop, or VMware Fusion are accessed.

* Host GCC strict C11 warnings-as-errors: 44 passed checks.
* AddressSanitizer and UndefinedBehaviorSanitizer: 44 passed checks, no diagnostics.
* Full AArch64 ELF linkage, no undefined symbols; Cortex-A57 QEMU: NE-FILE-ARM64: PASS, exit 0.
