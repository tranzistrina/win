# Win16 integer CPU core: 386 word-sized bit operations

A standalone, clean-room 16-bit guest CPU for an otherwise native ARM64 GUI.
It interprets instructions; it does not boot DOS, implement Windows, or translate
a whole x86 PC. The two production files are `x86.c` and `x86.h`: ISO C11,
fixed-size storage, no heap, inline assembly, libc or mutable global state.
The optional x86-64 assembly oracle is **only** linked into Linux host tests.
No Microsoft/IBM source, copyrighted programs, fonts or system files are used.

## What changed since the M2.1 snapshot

The existing interpreter already executed ordinary byte/word arithmetic and
division, string moves, shifts, near/far calls, ENTER/LEAVE, SETcc and MOVSX.
This patch adds the missing operations for indexed bitmaps and shifting a
32-bit value held in **two 16-bit registers**. For 386-capable Win16 guests; it
does not claim these opcodes execute on a 286. The public C header, CPU layout
and bus/loader ABI are byte-identical to M2.1; replace only `x86.c`.

| Mnemonic | Added encoding(s), default 16-bit operand and address size |
| --- | --- |
| BT, BTS, BTR, BTC | `0F A3/AB/B3/BB /r` and `0F BA /4../7 ib`; register or word in memory |
| BSF, BSR | `0F BC/BD /r`; word source in register or memory, word register destination |
| SHLD, SHRD | `0F A4/A5/AC/AD /r`; immediate byte or CL count; register or word in memory |

A register bit index for a memory bit string is signed: at base 0024h, index
−1 is bit 15 of the word at 0022h, whereas +17 is bit 1 at 0026h. A register
destination and an encoded immediate use the low four index bits. Segment
overrides still work, and the complete 2-byte access must fit the segment.
Only CF is updated by the bit-test functions. A zero scan source sets ZF; the
previous destination is kept as a deterministic implementation choice, **not**
an x86 guarantee. Double-shift counts are masked to 5 bits. An effective zero
preserves the full result and flags (memory destination permissions are still
checked); count 1 defines OF; undefined flag bits and results for counts 17–31
must not be relied on. All guest faults stay transactional. No LOCK, FS/GS,
32-bit address/operand prefix or privileged operation was added.

Reference: Intel's [instruction set reference, vol. 2](https://www.intel.com/content/www/us/en/developer/articles/technical/intel-sdm.html)
and the [Intel 80386 Programmer's Reference Manual, bit and byte instructions](https://pdos.csail.mit.edu/6.1810/2017/readings/i386/s03_04.htm).
All guest programs and interpreter code here are original; the manuals are used
for behavior, not as implementation source.

### A runnable guest, not just opcode unit tests

`tests/fixtures/BITS.EXE` is a 1,088-byte native-to-the-guest Windows-target
NE produced from the original **16-bit x86 assembly** in `bits.S`. It modifies
three adjacent words (including a negative offset), scans for set bits, verifies
both double shifts, calls the real imported KERNEL.GetVersion through a relocated
far call and terminates with code 73. The old CPU stops on BTS at 0006h after
two instructions; the new CPU reaches exit 73 in 39 guest instructions (13
slices, one Win16 import), with the original stack restored.

- `make check sanitize fixture-check`: portable C reference, actual native
  x86-64 register and memory instruction oracles (Linux x86-64 only), original
  regression under ordinary and sanitized host builds; reassemble the committed
  NE and compare all bytes. Fixture rebuild needs GNU x86 `as`/`objcopy` and
  Python 3; it is not needed to run the prebuilt EXE. Guest `bits.S` is valid
  16-bit code, whereas `bit_oracle_x64.S` is *separate* host-only code.
- `X86_SUITE=bits sh tests/aarch64_semihost/run.sh` (omit the variable for
  the unchanged baseline corpus) builds an AArch64 ELF and executes it in
  QEMU without an OS. Optional tool path variables below.
- `MODULES=/path/to/M2.1/modules sh tests/run_bits_app.sh host`, or replace
  `host` with `sanitize`/`arm`. Compiles the real app loader/scheduler, NE,
  KERNEL thunks and candidate core, loads the released fixture, checks its
  exit and data and unloads the process. Pass `BASELINE_X86=/path/to/old/x86.c`
  with `old` to run the negative control through the **same entry point**.
- `python3 tests/optical_smoke.py /path/to/inh-Desk-M2.1 evidence/optical`
  assembles a clean temporary copy of M2.1 with the new core and a third
  original NE on its volatile FAT12 volume, builds the full optical ARM64
  ISO, boots through AAVMF in QEMU, and checks guest output, the imported KERNEL call
  and the original GDI framebuffer checks. It does not modify an input project
  or external disk, publish the temporary ISO or launch VMware Fusion. Requires
  the M2.1 clang/lld/xorriso/QEMU/AAVMF/Pillow toolchain; use the build
  variables described by M2.1. Put `lld-link-19` on PATH rather than
  exporting `LINK`: the Microsoft-compatible linker also interprets that
  environment variable as a list of input arguments. This is a validation overlay, not an installer.

### Verified scope and evidence

- Host + ASan/UBSan independently passed **1,417,294 extension assertions**
  each; actual silicon executed 198,656 register result/flag comparisons
  (all 65,536 values for each scan direction) plus 16,384 memory/carry
  comparisons (including unaligned bases, negative offsets and high-bit
  immediates). The register and immediate encodings are both exercised.
  Undefined results/flag bits are **not** compared to hardware.
- Native AArch64 bare-metal QEMU passed **987,216** portable extension assertions.
  The original corpus was not weakened: 3,052,924 assertions on native x86
  and 3,019,506 on AArch64. Two more random inputs execute now, instead of
  failing as unsupported; this changes the dynamic assertion count by two.
- Booted the three-program optical ISO through AAVMF/ARM64 QEMU. See the
  [boot log](evidence/optical/serial.log), [QEMU proof](evidence/optical-test.txt)
  and [screen](evidence/optical/kernel.png). In order: FILEPROB exit 42,
  BITS exit 73, GDITEST exit 37; **219 guest instructions, 29 registered API
  calls** across the three, all 129,600 scaled reference
  pixels matched. The initial attempt failed before boot on an exported LINK
  path; the successful rerun changed the host environment only. The optional
  x86 VGA ROM warning is not an ARM64 UEFI ramfb failure.
- Source/evidence are listed in `SHA256SUMS`. The unmodified parent module's
  baseline digests are retained in `evidence/BASELINE.sha256`. No VMware or
  real historical Win16 application compatibility is inferred from this probe.
  This is a user-mode integer extension, not a complete Windows 3.1 system.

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

Historical M2.1 baseline **before this extension**, on GCC x86-64 native and ASan/UBSan: 3,052,926 assertions, including
9,548 additional shift/rotate oracle cases executed by the host CPU. Also
executed on QEMU Cortex-A57, compiling the core and portable test program with
Clang 19 for AArch64: **3,019,508 assertions**, exit 0. Both exercise 691,728
ALU cases and 32,768 deterministic short inputs (12,093 successful instructions,
20,675 rejected with original CPU and guest RAM preserved).
