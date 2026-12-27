# Win16 NE loader and resource readers

Independent, freestanding C11 implementation for inh Desk. It maps bytes from a Windows-target New Executable into **guest** segmented memory. It never jumps to file contents, calls a host address from the file, installs a driver, or executes the DOS stub. No Windows, OS/2, or Wine source or binaries are included.

## Reproduce

From this directory, with a C11 compiler, make, Python 3, and a compiler with AddressSanitizer/UBSan:

    make test sanitize resources corpus probe
    file build/PROBE.EXE

No packages are fetched, and no existing installation of Windows is needed. The hosted suites were run on Linux. See [verification](evidence/verification.txt). The separate AArch64 verification compiled both C files with Clang 19.1.7, target aarch64-none-elf, -ffreestanding -fno-builtin -fno-stack-protector, strict warnings, and linked a relocatable object with no undefined symbols. Cross-compilation is not an execution or a Fusion test.

The independent [probe builder](examples/make_probe.py) produces a 539-byte NE EXE (SHA-256 fdace12073748e838f3b2fa7c077a0bdfa36c276d539ab5aebc455567dacf5b7). The guest instructions call KERNEL.GetVersion (ordinal 3), store AX at DS:0 and DX at DS:2, then request normal DOS process termination with INT 21h/AH=4Ch. The loader's standalone probe checks the mapped bytes, synthetic import address, DS, CS:IP and SS:SP, **not execution**. The multi-feature fixture used by the unit suite is separate and includes a synthetic USER.Ping import; that name is not a real Windows API.

## API and ownership

1. Allocate a caller-owned ne_image and call ne_parse(&image, bytes, size, &error). The input must remain immutable and alive through inspection and loading; the validated image descriptor must not be modified by the caller. Only use it after NE_OK. Do not copy its contents onto a tiny kernel stack.
2. image.bytes_needed is the exact sum of loaded segment sizes; image.segment_count is the number of ne_mapping slots required. Provide a disjoint writable arena, map array, and ne_workspace (8 KiB) and call ne_load. No libc, allocator, firmware, filesystem, or global mutable state is needed. The immutable input, result, descriptor, scratch, arrays and arena must not alias each other.
3. Give ne_load a nonzero first guest selector reserved by the caller; subsequent segment selectors increment by 8. The caller must prevent collisions with existing guest mappings and import gates. No host pointer is used as a selector. A resolver receives a module string view and either an ordinal (>0) or an exact-length name view, and returns a nonzero **guest** selector:offset. Resolve only explicitly supported API entries. Do not mutate the image, its inputs, or any of the loader storage from a callback. Keep experimental resolver actions free of side effects, since a later fixup might fail.
4. Only on NE_OK use loaded.maps, loaded.entry, loaded.stack and loaded.ds. Establish execute/read/write protections separately in the CPU/guest memory map; the original segment flags are retained. The guest CPU must enforce segment **limits**, not just 16-bit wrapping. The loader does not map a host process. Logical offset zero is valid. A zero selector means the corresponding initial register pair is unspecified (including resource-only DLLs), not a permission to execute address zero.
5. On failure, error.code and error.file_off identify a check, error.segment an optional 1-based segment. ne_parse clears image.valid. ne_load clears the *published* result, but caller-provided mappings/arena are scratch, may have been partially filled, and must be discarded. Space/capacity is checked before copying. The workspace can be reused for a different load.

Typical adapter skeleton (trusted caller owns the buffers):

    ne_image im;  /* use static/context storage in a small kernel */
    ne_workspace wk;
    ne_loaded ready;
    ne_error err;
    if (ne_parse(&im, data, size, &err) != NE_OK) return err.code;
    /* Provision arena and maps here, using im.bytes_needed and im.segment_count. */
    if (ne_load(&im, first_selector, maps, nmap, arena, cap, &wk,
                resolve, context, &ready, &err) != NE_OK) return err.code;
    /* Bind each ready.maps[i], then hand entry/stack/DS to the guest CPU. */

All string/resource ne_view values are borrowed byte spans, generally **not NUL terminated**. No transcoding or universal case folding is applied.

## What is implemented

- MZ pointer at 0x3c, 64-byte NE header with target 2, checked independent relative/absolute table offsets, segment file ranges, nonoverlap among initialized segments and their fixups. Uses bytewise LE reads, no packed/unaligned casts. BSS-only segments and the special 64-KiB encoded lengths work. A zero file sector means no stored segment bytes.
- Eager mapping of fixed and movable segments: copy initial data, zero-fill remaining space; reserve the automatic data segment's initial local heap and, for SS=DS, stack. Default SP ends below the initial heap when SS=DS and the on-disk SP is zero. This reserves bytes: it does not implement a heap or initialize a Windows process.
- Fixed and movable entry bundles, skipped ordinals, constant exports. Exact, case-sensitive exported-name lookup across resident and nonresident tables; module-name lookup from the imported-name table. Segments/ordinals on disk are 1-based and resource iteration is zero-based.
- Fixed internal, entry-ordinal internal, and imported-by-name/ordinal relocations. Types supported: low byte (0), selector (2), far 16:16 (3), offset 16 (5). Non-additive chain links are read from the immutable file/zero-fill view until 0xffff. A per-segment bitset rejects cycles and overlapping patch sites. Additive low byte and 16-bit offsets wrap at their respective widths. Unknown types fail explicitly.
- Resource table payload bounds, ordinal and named types/IDs, enumeration and direct lookup by raw identifier. Resource data is borrowed, not copied. Named identifiers compare exact bytes deliberately.
- Optional [resource decoders](ne_resources.h): Win16 RT_STRING blocks (16 length-prefixed byte strings, empty slots preserved); version-0 nested RT_MENU templates (flat preorder rows with parent index, depth, command and title); 5-byte RT_ACCELERATOR rows (flags/key/command through the terminal entry). No recursion or allocation. Menu/accelerator outputs support a count-only pass. Do not render partial rows if the decode returns an error. Strings use the guest's code page, not Windows NT's UTF-16 resource layout.

## Deliberate compatibility boundaries

This is neither a DOS environment nor a complete historical module loader. No OS/2 NE/LX, PE, Win386, iterated or 32-bit-default segments, self-loaders, OS fixups, additive selector/far-pointer relocations, 32/48-bit pointer fixups, arbitrary reloc overlaps, ring transitions, automatic DLL search, movable-segment eviction, historical prolog rewriting, application startup, or individual initialization of instances. Header flags may describe shared/readonly/preload/discardable intent; segmentation remains private and eager, and the embedding runtime enforces permissions. No original Windows applications were used in these module tests. Resource readers do not implement Win16 UI, dialog/font/bitmap decoding, codepage conversion, or window message dispatch.

Policy limits prevent accidentally committing unbounded kernel resources: files <=64 MiB, <=254 segments, <=512 module references, <=4096 ordinal slots/fixups/resources, each segment <=64 KiB, segment/resource shifts <=15. Resident metadata must precede segment payloads (and precede the nonresident-name table when present). Ambiguous overlapping claims, malformed/truncated chains, or unavailable imports fail. Valid but unusual inputs can be refused; parse is structural validation for this subset, not a certificate of complete Win16 conformance. The program and its mapped input remain untrusted. Do not grant host code execution or host OS APIs based solely on a successful parse.

## Format references

Implementation and fixtures are original. Interface facts were checked against [Microsoft Windows 3.1 SDK Programmer’s Reference, Vol. 4, chapters 6–7](https://www.bitsavers.org/pdf/microsoft/windows_3.1/Microsoft_Windows_3.1_SDK_1992/PC30211-0492_Programmers_Reference_Volume_4_199204.pdf) and [The MS-DOS Encyclopedia, appendix K](https://msarchive.pcjs.org/mspl13/msdos/encyclopedia/appendix-k/) for chained/additive relocation semantics. The Windows 3.1 SDK's source-type values take precedence over values printed in older descriptions.
