# Win16 integer CPU core

A standalone, clean-room 16-bit guest CPU for an otherwise native ARM64 GUI.
It interprets instructions; it does not boot DOS, implement Windows, or translate
a whole x86 PC. The two production files are `x86.c` and `x86.h`: ISO C11,
fixed-size storage, no heap, inline assembly, libc or mutable global state.
The optional x86-64 assembly oracle is **only** linked into Linux host tests.
No Microsoft/IBM source, copyrighted programs, fonts or system files are used.

## Embedding

1. Reset an `x86_cpu`; load CS:IP, SS:SP, DS and ES from the task/NE loader.
   Register indices follow Intel encoding. Selectors are guest IDs, **not**
   host pointers and **not** real-mode segment bases.
2. Implement `bus.map(opaque, selector, offset, length, access)`: verify the
   selector belongs to this task, permissions (read/write/execute separately)
   and the whole requested span against the actual segment allocation. Return
   NULL on failure. Never expose kernel memory; no MMIO or side effects.
   The core rejects data spans crossing offset FFFF even if a buggy callback
   would map them. Overlapping aliases must return pointers to the same bytes.
   Mappings must remain stable for the whole step; synchronize externally if
   necessary. The caller implements any selector privilege/descriptor checks.
3. For an imported function, a loader may relocate a far CALL target to
   executable guest bytes such as `CD F1 CA 04 00` (INT F1; RETF 4).
   The interrupt callback is a host call: it sees IP after the INT, the original
   guest call frame on SS:SP and **no synthetic hardware interrupt frame**. It
   can validate the calling convention, dispatch an allowed API and return
   a value in guest registers. Return OK to continue, STOP to cooperatively
   yield the **advanced** state, or an error to reject. A rejecting handler
   must not have made externally visible writes; the core cannot undo arbitrary
   host callback actions. An absent handler returns INTERRUPT and preserves IP.
   Never dispatch an arbitrary host function address supplied by guest memory.
4. Call `x86_run(&cpu, &bus, quantum, &used)`. BUDGET means yield and resume,
   **not** program exit. Each committed instruction costs one unit, including a
   zero-count REP; a nonempty REP costs one per completed element. Its saved IP
   remains at the first prefix until it terminates. A callback returning STOP
   costs one. Faults consume no unit. Zero budget performs no fetch. `bus.fault`
   optionally describes the offending CS:IP, first non-prefix opcode, INT
   vector or memory operation. The opcode may be unknown on prefix/fetch faults;
   fault fields have no success-state meaning.
5. The interpreter stages guest writes and executes on a local CPU copy, so a
   failed instruction commits neither registers nor a portion of a stack frame
   or word. Earlier successful REP elements *are* visible after a later fault.
   Validate direct/indirect branch targets as executable before committing to
   them. Byte loads assemble words explicitly little-endian; no misaligned
   host pointer casts. A single decoded instruction may not straddle the
   64-KiB CS boundary or exceed 15 bytes. A one-byte instruction at FFFF can
   retire and wrap IP to zero. Effective 16-bit address, SI/DI and SP arithmetic
   wraps; the subsequent physical span still has to pass segment bounds.

## Implemented instruction families

- MOV between 8/16-bit registers, memory, immediates and ES/CS/SS/DS (no MOV
  **to** CS); all 16-bit ModR/M forms, signed displacements, segment overrides,
  moffs, LEA, LDS/LES, XCHG, XLAT, CBW/CWD, byte MOVZX/MOVSX to a word.
- ADD/ADC/SUB/SBB/CMP; OR/AND/XOR/TEST; INC/DEC; NEG/NOT; unsigned and signed
  MUL/DIV (including divide-by-zero and quotient overflow), and two-/three-
  operand IMUL. CF/OF/PF/SF/ZF/AF are calculated where architecturally
  specified. Undefined flag values are not a compatibility contract.
- Shifts SAL/SHL, SHR, SAR and rotations ROL/ROR/RCL/RCR using one, immediate
  or CL counts, masking the count to five bits (286-and-later convention).
- PUSH/POP words (including segment operands and immediate pushes), PUSHA/POPA,
  PUSHF/POPF, SAHF/LAHF, CLC/STC/CMC, CLD/STD, ENTER/LEAVE.
- Short/near Jcc, SETcc, LOOP/LOOPE/LOOPNE/JCXZ, direct/indirect near/far
  CALL and JMP, RET/RETF with optional Pascal stack cleanup. NOP, PAUSE.
- MOVS/CMPS/STOS/LODS/SCAS in byte/word variants; bounded REP, REPE/REPNE,
  DF and applicable segment overrides. INT imm8, INT3 and INTO via callback.

## Deliberate limits

Not a full 286/386 emulator. No hardware IRQs/iret, DOS/BIOS, DOS extender,
VxD, protected-mode descriptor tables, real-mode address/paging model, x87,
32-bit address/operand-size overrides, LOCK, port I/O, multi-core atomic
operations or timing emulation. Decimal adjust, several 286/386 opcodes and
undocumented encoding aliases are not supported. No dynamic code generator.
Selector loads are not full hardware descriptor-load fault emulation; access
is validated through the bus. POPF changes only supported arithmetic flags
and DF, not system privilege flags or IF. Reserved or unsupported operations
return explicit states rather than skipping unknown bytes. A passed CPU test
does not establish that a real Win16 binary, its imports or its GUI work.

## Reproduce

    make check                  # strict C11 with -Werror, deterministic tests
    make sanitize               # same suite under AddressSanitizer + UBSan
    make freestanding           # core object only, no test/oracle dependencies
    nm -u .build/x86.o           # no external references in the tested builds
    make NATIVE=0 BUILD=.build-portable check

An x86-64 Linux host adds native, independently executed shift/rotate oracle
instructions. Any C11 host can run the portable suite: exhaustive byte ALU
results/defined flags and independent arithmetic, edge/random word cases,
every Jcc over all flag combinations, 16-bit effective addresses including
segment overrides, far calls with stack arguments, INT/FAR return, signed and
unsigned divide corner cases, call rollback, permissions, bounded REP resume,
and 32,768 generated short instruction/segment contexts. The generated inputs
check clean fault recovery, they are not proofs that every x86 instruction
is implemented. For freestanding AArch64:

    clang --target=aarch64-none-elf -std=c11 -O2 -Wall -Wextra -Wpedantic \
      -Werror -mgeneral-regs-only -mstrict-align -ffreestanding -fno-builtin -c x86.c -o x86-arm64.o

CPU behavior reference: [Intel Software Developer's Manual, volume 2](https://www.intel.com/content/www/us/en/developer/articles/technical/intel-sdm.html).
Only published instruction semantics and original synthetic instruction fixtures
are used; no source or machine-code test fixture was taken from Windows.

### Executing the entire portable test suite on ARM64 without a Mac

    sh tests/aarch64_semihost/run.sh

Needs Clang with AArch64 support, ld.lld and qemu-system-aarch64. The script
compiles the same portable tests as a standalone AArch64 ELF, starts `virt`
with a Cortex-A57 CPU, no disks or network, reports over semihosting, and
propagates the guest's exit code. This is not a VMware VM or the GUI ISO.
Optional tool path overrides: `AARCH64_CLANG`, `AARCH64_LD`, `AARCH64_QEMU`,
`CLANG_RESOURCE_DIR`, `QEMU_DATA_DIR`, `BUILD_ARM`, and `TEST_TIMEOUT` (seconds).
Test-only mini-libc provides just formatting, byte copies/comparisons and exit.
`-mstrict-align` matters for this stand-alone test with MMU off: Clang may
otherwise lower even a byte-array initializer into an unaligned 64-bit load;
it fails at reset-time memory attributes before the interpreter is reached.

Verified on GCC x86-64 native and ASan/UBSan: 3,052,926 assertions, including
9,548 additional shift/rotate oracle cases executed by the host CPU. Also
executed on QEMU Cortex-A57, compiling the core and portable test program with
Clang 19 for AArch64: **3,019,508 assertions**, exit 0. Both exercise 691,728
ALU cases and 32,768 deterministic short inputs (12,093 successful instructions,
20,675 rejected with original CPU and guest RAM preserved).
