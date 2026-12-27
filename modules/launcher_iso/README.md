# ISO9660 adapter for the Win16 launcher

Connects the independently implemented read-only ISO9660 primary-tree filesystem to the generic filesystem-backed NE launcher. No image bytes embedded in the executable in the ARM64 test, no native host filesystem access, and no media writes.

`launch_iso_source(&adapter,&volume)` builds a `launch_fs` for `launch_init`. Keep mounted volume, caller-owned adapter, process and staging storage alive and nonoverlapping. The adapter exposes canonical DOS 8.3 aliases and collapses versioned ISO files to their highest version; ambiguous duplicate highest names and mixed directory/file aliases fail closed. Directory snapshot limit 128 primary aliases; larger directories report size error instead of presenting a partial set. No Joliet/long-name or RR alternate-name interpretation. Source callback and native output buffers are trusted and serialized.

## Reproduce

`make test`, `make sanitize`, and `make guest`. Fixture generated independently with xorriso and the project's original NE assembler helper; it contains APPS/PROBE.EXE and README.TXT. Host and ASan/UBSan tests list only the executable, reject missing and traversal paths, launch a real x86-16 program, verify KERNEL.GetVersion and exit 0, unload and clear bytes. Same in freestanding AArch64 QEMU using an externally attached read-only VirtIO disk containing the ISO; no ISO or NE image embedded in ELF. No physical Mac or AHCI validation in this module.
