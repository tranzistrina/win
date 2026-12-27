# M4 USER + X86 + guarded desktop persistent scratch (combined acceptance)

This isolated tree merges the M4 USER/NOTES optical-tested source and tested
16-bit interpreter/app changes into the M4 native dedicated-store desktop.
The underlying transport, explicit disposable-disk policy, two snapshot banks,
RAM FAT transactions, and read-only executable source remain unchanged.

Compared with the native store candidate, the merge includes the new USER
message/menu/dialog implementation and resource parser; the upstream independently
compiled public-domain WIN16APP.EXE and original NOTES.EXE fixtures; interpreter
support tested against that upstream executable; menu/system toolbar and
360×240 guest backing; and a distinct storage-mode status alongside the menus.
Only the two publicly known test note bytes "ac" are emitted as an acceptance
marker. Arbitrary typed note content is not logged as hexadecimal.

## Combined native tests

Build with dedicated QEMU-only storage enabled, then run the test:

~~~sh
DESKFLAGS=-DM4_QEMU_PERSIST_TEST sh tools/build.sh out-persist-user
python3 tests/qemu_notes_persist.py out-persist-user/inh-desk-arm64.iso evidence-m4/notes-native
~~~

The script creates *only* its own fresh temporary 1 MiB raw disk images.
An explicit second virtual ICH9 AHCI controller / BDF 00:06.0, provisioned
UUID, exact geometry and emulator model/serial are required; the ISO remains
read-only on its independent optical controller throughout. No hardware disks,
Mac or VMware Fusion are accessed.

Five independent UEFI / post-ExitBootServices / private TTBR0 QEMU ARM64 boots
were observed:

1. Keyboard selects independently compiled WIN16APP.EXE. Its actual resource
   menu and About dialog (including title and icon pixels) render; Alt+A
   reopens the dialog; normal exit occurs without any storage commit.
   Then select original NOTES.EXE, type a,b,Backspace,c and select resource
   menu Save, then resource menu Exit. Actual Win16 file calls create
   NOTES.TXT and wrapper validates exact hex 6163. Normal task release commits
   complete checked FAT to the dedicated disk: 1037 reads, 258 writes, 3 flushes.
2. Fresh QEMU process uses same disk. Before any guest is launched, desktop
   loads committed generation and performs real FAT read of NOTES.TXT, verifies
   exact two bytes "ac"; 774 reads, zero writes/flushes. **This validates a
   cold persisted file, not loading the text field on an editor reopen.**
3. Fresh process reloads previous committed note. Opens Notes, attempts a new
   character and Save, presses Escape, confirms application rollback without a
   commit: 774 reads, zero writes/flushes. Disk compared byte-for-byte unchanged.
4. Wrong UUID → RAM ONLY, actual Notes file interaction still works, dedicated
   disk gets one read and no writes/flushes; byte-identical.
5. No second HBA/disk → RAM ONLY, Notes interaction and desktop still work.
   All five end via F10 and actual IRQ/device cleanup.

The ISO SHA remains constant throughout; boot 1 modified only inactive bank,
never marker/original bank/guard region. Each cached snapshot is validated by
its own CRC and FAT audit. Snapshot commit after clean application exit,
rather than live editor autosave, remains the documented persistence policy.

Existing legacy desktop host test, complete storage-host regression under
ASan/UBSan, and independent Notes host/bare-metal ARM64 regressions are supplied.
Native logs, screenshots and blockstats are in evidence-m4/notes-native/.
No hardware/VMware Fusion acceptance is implied. Toolchain/test provenance
for WIN16APP.EXE stays with its upstream source and license in
modules/user_msg/fixtures/upstream. The exact upstream NE binary was not
modified during this merge.
