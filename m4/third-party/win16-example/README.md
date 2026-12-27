# M4: real compiler-generated Win16 GUI application compatibility

Drop-in modules/app/app.c, app.h and modules/x86/x86.c for the M3.4 tree.
x86.h is unchanged. The production NE parser and relocator were **not
modified**: the actual application compiled by Open Watcom already parses
and relocates under its supported subset. The USER/GDI adapter updates are
separate changes from the M4 USER agent and must also be present for the
interactive test below; this package does not duplicate that agent's work.

## Real workload and measured outcome

TransmissionZero Win16 Example Application version 1.4, pinned
38921f05e442af20e52b253c714500ada0eccd68, Unlicense, compiled unmodified with
official Open Watcom 2.0 beta x64 build dated 2026-12-05. See
third-party/NOTICE.md and exact license files. Locally built EXE is **not**
distributed in this source-only package because it includes Open Watcom
covered runtime code. See build_upstream.sh.

Unmodified M3.4 loader host and native ARM64 QEMU parsed the actual 4,838-byte
NE. Seven resources (two icon images, group icon, menu, version, dialog,
accelerators); two segments and 0x1D48 bytes total allocation. Required
imports (unique):

- USER: 1 MessageBox, 5 InitApp, 6 PostQuitMessage, 42 ShowWindow,
  53 DestroyWindow, 57 RegisterClass, 87 DialogBox, 88 EndDialog,
  107 DefWindowProc, 108 GetMessage, 113 TranslateMessage,
  114 DispatchMessage, 124 UpdateWindow, 156 GetSystemMenu,
  173 LoadCursor, 174 LoadIcon, 177 LoadAccelerators,
  178 TranslateAccelerator, 410 InsertMenu, 452 CreateWindowEx.
- KERNEL: 3 GetVersion, 30 WaitEvent, 49 GetModuleFileName,
  51 MakeProcInstance, 52 FreeProcInstance, 91 InitTask.

The first original M3.4 failure was unresolved USER.1 (MessageBox) at
NE relocation file offset 0x096A before any guest instruction. No dummy
imports were installed to make this result pass.

With the integrated M4 USER/GDI modules and this startup/CPU patch, the
real original unmodified EXE executed and:

1. Created a window titled "Win16 Example Application", 320x200. The
   original guest WM_GETMINMAXINFO callback supplied bounds 220x110.
2. Entered GetMessage wait after 589 guest instructions, 19 native API calls.
3. Reached its original About dialog through a resource-driven menu command,
   parsed the real 4 controls and entered the guest callback.
4. OK returned to the original message pump. A second About opened via actual
   Alt+A through Win16 TranslateAccelerator in the guest loop. Escape invoked
   the original dialog cancellation callback.
5. File/Exit invoked the guest's destruction path and PostQuitMessage. The
   original compiler's runtime called INT 21h/AH=4Ch with exit code 0.
6. Cleanly unloaded the process. Totals **1,574 guest instructions, 55 native
   API calls, 16 guest callbacks**, identical on hosted C11, ASan/UBSan and
   native AArch64 Cortex-A57 QEMU.

No boot of the original Windows OS, no Microsoft binaries, no fake imports
or patch of the application's executable instructions. The fixture is a
real independently authored Win16 EXE, not a specially authored opcode
test. These are native ARM64 application runtime tests (bare-metal QEMU ELF),
not a claim that the full M4 optical ISO or VMware Fusion was tested here.

## Bounded startup/CPU behavior

- Resolve additional KERNEL hooks lazily only when an actual import appears;
  legacy applications have zero extra hook entries and no startup PSP.
- InitTask is register-aware inside the existing authenticated guest import
  thunk path; first call only, on the mapped task stack and its own DGROUP.
  CX gets the declared stack size, DI the instance, DX normal show, SI zero
  previous instance. A 256-byte in-process guest read-only nonexecuting,
  zeroed PSP supplies an empty command tail at ES:BX=PSP:0081. Stack metadata
  is written only after validating writable range and executable return.
  No DOS execution environment, external applications or host PSP.
- WaitEvent models the one posted startup event, consumes it once; later
  generic waits explicitly remain unsupported (actual app blocking continues
  through USER.GetMessage).
- GetModuleFileName returns the bounded synthetic path C:\\APPS\\<NAME>.EXE
  for the current application, not an actual host path. Invalid mappings
  fail; output remains NUL-terminated within caller capacity.
- MakeProcInstance returns an identity far pointer only into the task's
  actual code segment with its own instance/DGROUP; no native pointer or
  generated executable callback allocation. FreeProcInstance validates
  the same scope. Per-task USER callback scheduler provides correct DGROUP.
  No DLL, cross-task or arbitrary code thunks.
- INT21 AH=30h reports only a synthetic DOS 5.0 version after startup;
  no general DOS service is added. Existing AH=4Ch task exit is unchanged.
- 0F 01 /4 mod=3 SMSW r16 returns only virtual protected-mode bit (1).
  No host machine-status access, privileged loads or descriptor operations.
  Memory-form SMSW and other group opcodes remain unsupported.

Targeted negative/compatibility tests passed in host and ARM64: repeated
InitTask even with a valid forged return frame rejects transactionally;
PSP read-only/nonexecuting with exact 256-byte limits; all eight SMSW r16
encodings work, memory and other group forms decline without CPU mutation;
previous original BITS/DECI NE fixtures exit 73/74 without any extra startup
hooks or PSP allocation. These are in evidence/m4-guards.txt.

## Reproduce locally (without distributing a linked third-party binary)

    sh build_upstream.sh
    MODULES=/path/to/merged/M4/modules UPSTREAM_EXE="$PWD/build-local/Win16App.exe" PROBE_DEFS=-DINTERACTIVE_TEST TEST_LABEL=m4 sh probe/run.sh host

Use mode arm with the M4 native toolchain:
    MODULES=/path/to/merged/M4/modules UPSTREAM_EXE="$PWD/build-local/Win16App.exe" PROBE_DEFS=-DINTERACTIVE_TEST TEST_LABEL=m4 sh probe/run.sh arm

Requires official Linux x64 Open Watcom, hosted cc, clang-19, ld.lld-19,
QEMU 10.0.13, Python 3 and the normal M4 build environment.
QEMU_DATA, CPPFLAGS, ARM_CC, ARM_LD and MINI_RUNTIME can be set explicitly.
The harness generates private header arrays locally, excluded from git.
For baseline M3.4 diagnostics omit INTERACTIVE_TEST; the same entry point
records unresolved imports but never treats it as application execution.
Set a distinct TEST_LABEL for independent runs. See evidence/ and notices.
