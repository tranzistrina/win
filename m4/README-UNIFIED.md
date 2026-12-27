# Unified final M4 source and acceptance

Source represents accepted M4-unified-core with verified actual Fusion mouse v2:
strict exact virtual xHCI admission; HID Boot keyboard, bounded report parser
for mouse absolute/relative; dual interrupt rings for actual VMware composite
mouse, per-interface button snapshots, centered GOP inverse transform. Existing
GIC, own MMU, AHCI optical, UEFI read-only GPT boot prefetch, Notes/KERNEL and
USER resource UI/menus, and guarded persistence remain otherwise unchanged.
No changes to GUI M5 branch.

## Build public media

Use fresh output directories. Clang/lld-link 19.1.7, xorriso 1.5.6, Python 3.
Environment EXTERNAL_WIN16_EXE and DESKFLAGS must be unset for public builds.

```sh
unset EXTERNAL_WIN16_EXE DESKFLAGS BUILD_DISK
sh tools/build.sh out-optical
BUILD_DISK=1 sh tools/build.sh out-disk
qemu-img convert -f raw -O vmdk -o subformat=monolithicSparse,adapter_type=lsilogic out-disk/inh-desk-arm64.raw out-disk/inh-Desk-M4.vmdk
```

Compiler output is deterministic; VMDK metadata CID may vary between conversions
but the tested VMDK roundtrip raw is bit-identical. Boot ISO or VMDK on separate
disposable verified ARM64 VM; disable Secure Boot and real USB passthrough.
Do not connect system disks/physical USB devices to this experimental guest.

## Verify

```sh
python3 tests/verify.py out-optical/inh-desk-arm64.iso
# Independently extract /APPS from optical with xorriso, then pass each of
# the six original EXEs as --app to tests/verify_bootdisk.py with matching EFI.
python3 tests/qemu_final_m4.py --out evidence/final-optical
python3 tests/qemu_final_m4.py --boot-disk --disk-format vmdk --transport virtio --iso out-disk/inh-Desk-M4.vmdk --out evidence/final-vmdk-virtio
```

Guarded development laboratory only (never publish/use on real storage):
```sh
DESKFLAGS=-DM4_QEMU_PERSIST_TEST sh tools/build.sh fresh-lab
python3 tests/qemu_notes_persist.py fresh-lab/inh-desk-arm64.iso evidence/persist-guarded-lab
```
The latter harness creates its own temporary synthetic disks, validates exact
UUID, checks bank/guard changes and hashes. Do not supply real/user disk paths.

Third-party transmissionzero example compatibility test remains opt-in local:
external executable must be supplied by operator to build script validator.
Neither that executable, linked Watcom runtime, embedded private header, nor
local-external binary image is contained in the public package. Source notices
are retained. Existing and new original fixture apps included only.

## Scope of verification

Actual Fusion selected six-app normal image acceptance test proves mouse and
keyboard launch/menu handling in the tested VM; not full Win16 compatibility,
any other hardware, or production-ready filesystem writes. QEMU verifies
actual guest WM_MOUSE dispatch, five preexisting apps in predecessor builds
and original Notes save semantics. Guarded persistence results are QEMU-only.
Exact observed proof is separated in evidence/real-Fusion-final.txt. No changes
to accepted EFI or media files after tests.
