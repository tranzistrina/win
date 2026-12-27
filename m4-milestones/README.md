# M4 — independently verified development milestones

Target: an independently implemented native ARM64 environment, with user-mode x86-16 interpretation and documented Win16 APIs. These milestones are distinct tested builds, not a claim that one already contains every feature.

| Capability | Actual evidence |
| --- | --- |
| VMware Fusion USB mouse | [MacBook Air M5 acceptance](evidence/fusion-mouse.txt): two HID interfaces (absolute EP81 motion, EP82 button transitions), actual clicks select and Open DECI/MSGDEMO, and Exit safely shuts down |
| SATA VMDK boot | [MacBook Air M5 acceptance](evidence/fusion-disk.txt): boot from sole VMDK without CD, five original apps and F10, VMDK SHA unchanged |
| Independent Win16 program | [Fusion acceptance](evidence/fusion-independent-app.md): upstream TransmissionZero Win16 Example Application 1.4, original NE binary locally compiled; menu/About, Alt+A, OK, Esc, File/Exit, exit 0. Open Watcom RTL is third-party licensed; its linked executable is excluded from public release. |
| File persistence | ARM64 QEMU cold-boot and crash tests with a separate explicitly marked synthetic 1 MiB SATA disk: original Win16 app save, 258 writes/3 flushes; recovery 0 writes; wrong UUID, wrong geometry, missing disk, interruption all fail closed. Fusion native SATA write is NOT enabled or verified. |
| Practical application | Original NOTES.EXE keyboard editing, Backspace, file save, clean exit. QEMU verified exact `ac` saved and recovered from cold boot. Fusion verified the UI and menu save in volatile RAM. |

The mouse and disk patches here are independent deltas from M3.4, not a combined installer. Default public media will contain only project-authored programs. The external fixture can be locally built using pinned source and the compiler's separate license. Historical Microsoft/IBM code, binaries, icons or fonts are not included.

## Next visual milestone

M4's list-based Program Manager is a technical test shell, not a faithful Win3.x/NT3.1 classic desktop. M5 targets a 640×480 classic layered window desktop, teal field, beveled gray window frames, title/menu bars, draggable/minimize/maximize group windows, original pixel icons, groups Main/Accessories, a functional file manager and practical accessories. Preserve the verified native ARM64, Win16 API, and input/storage behavior rather than replacing functionality with a visual mockup.
