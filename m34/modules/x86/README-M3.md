# M3 Win16 integer CPU compatibility extension

This standalone clean-room C11 interpreter is a compatibility layer for the
native ARM64 OS, not a full x86 machine or a Windows 3.1 implementation.
The public ABI and data layout in `x86.h` are unchanged. Replace the M2.3
`modules/x86/x86.c` with this version, leaving `x86.h` identical.

## What is new

The published x86plus core was restored byte-for-byte from
[tranzistrina/win/modules/x86plus](https://github.com/tranzistrina/win/tree/main/modules/x86plus);
see PREV.sha256 for its complete original manifest and UPSTREAM-README.md
for the original documentation. All 21 source and test files used here
matched their published SHA-256, including x86.c starting SHA b5f5dd54... .
The old core is retained solely for an executable negative control in
evidence/upstream-x86.c.

In addition to the prior BT/BTS/BTR/BTC, BSF/BSR, SHLD/SHRD and 8086-word
integer/string/call support, this milestone implements:

- 27h DAA, 2Fh DAS: packed-BCD correction after byte addition/subtraction.
  AL corrected, AH unchanged, CF/AF/SF/ZF/PF defined.
- 37h AAA, 3Fh AAS: unpacked single decimal digits, correct AX carry/borrow
  adjustment, AL high nibble cleared, CF/AF defined.
- D4 ib AAM, D5 ib AAD: unpack/combine digit pairs in base 10 or another
  encoded byte radix. For AAM the unsigned radix is 1..255; zero returns
  X86_DIVIDE without committing the CPU or guest writes. AAD immediate 0
  is mathematically defined. SF/ZF/PF derive from final AL. AH and AL are
  written as defined by this instruction rather than preserving the old AH.

No dependence is introduced on x87, host floating-point state, privileged
operations, protected-mode hardware tables, 32-bit operand/address prefixes,
or dynamic executable host code. Flags undefined by the instruction remain
outside the compatibility contract. Truncated immediates, unsupported LOCK,
invalid spans and other existing faults stay transactional.

Semantics reference: [Intel SDM volume 2](https://www.intel.com/content/www/us/en/developer/articles/technical/intel-sdm.html).
Only published instruction semantics and original fixtures are used.

## Tests

All commands below are run from this directory. The Linux native hosted and
QEMU Cortex-A57 tests were performed; no Mac or VMware Fusion test was done
by this module author.

    make check sanitize fixture-check freestanding
    sh tests/check_decimal.sh
    sh tests/compare_decimal.sh

The final two scripts compile an independent static 32-bit Linux i386 ELF.
If a kernel does not execute compatibility-mode ELF binaries (as on the
current cloud computer), explicitly provide QEMU_I386=/path/to/qemu-i386.
The original native x86-64 oracle remains independent for bit operations.
BCD instructions cannot execute in long mode, so do not claim a hardware
BCD result from the user-mode QEMU alternative.

The independent i386 stubs execute the real instruction encoding and return
only AX and defined FLAGS, over 1,310,464 vectors. The direct comparison
against QEMU 10.0.13 produced **1,302,208 exact equal outputs**. The **8,256
differences** are exclusively AAM with immediate >=128, where QEMU returned
AH=0 and the unadjusted AL when the unsigned radix should divide AL into
quotient 1 and remainder. Intel specifies the encoded radix and unsigned
digit division; the implementation retains that behavior rather than
replicating this QEMU discrepancy. Portable tests independently require
AH*radix+AL == original AL and AL < radix for every AAM; for AAD they compare
a repeated-add mathematical reference. An additional 40,000 valid two-digit
packed-BCD additions/subtractions check the arithmetic directly.
The common subset excluding all 32,768 high-radix AAM vectors has
1,277,696 vectors, digest b85b1d93; full candidate digest 91133653.

Hosted and ASan/UBSan (each): 4,313,288 decimal assertions,
1,417,294 bit operation assertions with 215,040 native x86-64 comparisons,
3,052,335 unchanged original regression assertions. On Cortex-A57:
4,313,288 decimal, 987,216 bit tests, 3,018,917 original regression
assertions. No faults or sanitizer issues. Exact original dynamic counts
changed only because 589 formerly unsupported generated inputs now run.
See evidence/m3-*.txt; the original corpus source is unchanged.

## Actual NE guest programs

Both original examples are assembled from .code16 assembly and wrapped into
a Windows 3.10 target NE file, including the actual far-call relocation to
KERNEL.GetVersion. No historical Microsoft, IBM or Wine binary is included.

- `tests/fixtures/BITS.EXE`: 39 guest instructions, 13 slices, one imported
  API, exit 73; results are 8000:0000:0002, C72A:DC72.
- `tests/fixtures/DECI.EXE`: 49 guest instructions, 17 slices, one imported
  API, exit 74; decimal arithmetic checks and ASCII digits "56" computed
  by guest code (7x8 using MUL + AAM + ASCII conversion; AAD reverses it).
  Baseline x86plus stops at the first missing DAA, before any API call.

`tests/run_bits_app.sh` and `tests/run_decimal_app.sh` exercise the unchanged
M2.3 NE loader, app process, KERNEL, task scheduler and interpreter; they
confirm the outputs, original stack restoration and unload. All new DECI
host, host sanitizer, and bare-metal AArch64 application entry tests passed;
BITS passed host and ARM64. The starting baseline DECI negative control
passed. For example:

    export MODULES=/path/to/inh-Desk-M2.3-arm64/modules
    sh tests/run_bits_app.sh host
    sh tests/run_decimal_app.sh host
    BASELINE_X86="$PWD/evidence/upstream-x86.c" sh tests/run_decimal_app.sh old
    sh tests/run_decimal_app.sh sanitize

Use mode `arm` for the ARM ELF test. These are actual app runtime tests,
not a rebuilt M2.3 ISO or a test of the final merged M3 GUI. Previous
x86plus optical boot evidence is in its upstream repository.

Portable freestanding suites:

    X86_SUITE=baseline sh tests/aarch64_semihost/run.sh
    X86_SUITE=bits sh tests/aarch64_semihost/run.sh
    X86_SUITE=decimal TEST_DEFS="-DDECIMAL_COMMON_COUNT=0x137f00 -DDECIMAL_COMMON_DIGEST=0xb85b1d93" sh tests/aarch64_semihost/run.sh

Set optional AARCH64_CLANG, AARCH64_LD, AARCH64_QEMU, CLANG_RESOURCE_DIR,
QEMU_DATA_DIR and TEST_TIMEOUT to select the same ARM toolchain as M2.3.
All tests and fixtures are independent of proprietary code. For integration,
use only manifest-listed files (plus SHA256SUMS), not .build*.
