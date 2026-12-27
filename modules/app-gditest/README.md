# GDITEST — original synthetic Win16 NE application

This is a test of the **combined** native runtime, not a separate handwritten
mock dispatcher. `fixtures/make_gdi.py` generates genuine two-segment Windows
NE EXE files with an original 16-bit x86 program, module/import tables and far
call relocation records. No Windows source code, installed binaries, or
historical assets are used. The four generated EXEs are tiny, original test
fixtures for this runtime. They are **not** standalone apps ready for Windows
3.1 because the test host provides initial resources.

## Full chain

The shared `app/app.h` runner parses the NE, configures the registered native
USER/GDI hooks, resolves imported names and ordinals, applies relocations, maps
the guest segments, chooses its task, executes the x86-16 interpreter in
bounded scheduler slices and dispatches actual Pascal call frames. The native
USER/GDI adapter updates the native compositor and distinct caller-owned
application backing surface. No function is substituted merely to pass this
fixture. The synthetic font supplies two original 5×7 glyphs through the normal
font callback.

Integration limitation: before running the guest, the native test host provides
a hidden window and a separate RAM DC. It writes their real 16-bit handles into
the guest DGROUP at offsets 0 and 2. Proper CreateWindow/GetDC guest API entry
points are not present yet. No WM_PAINT dispatch, menu/dialog, app WndProc or
historical compatibility is claimed. PostQuitMessage posts an observable
pending exit request; the guest then actually exits through DOS-compatible
INT 21h/AH=4Ch. The native owner consumes the quit request and unloads the
application. This doesn't simulate GetMessage or a DOS service beyond the
runner's explicit exit.

## Original guest source (readable intent)

The Python emitter constructs real instructions from the following sequence,
using PUSH in Pascal argument order and far calls through NE relocation:
```text
USER.GetClientRect(hwnd, DS:0004h)
USER.SetWindowText(hwnd, DS:0040h) ; "Original GDI app"
USER.GetTickCount()               ; returns caller-fed DX:AX = 7654:3210
USER.ShowWindow(hwnd,5)           ; previous visibility false; activate
USER.IsWindow(hwnd)
GDI.MoveTo(hdc,2,3)               ; previous point DX:AX = 0000:0000
GDI.LineTo(hdc,14,3)
GDI.LineTo(hdc,14,12)             ; two import forms resolve to one thunk
GDI.Rectangle(hdc,20,7,38,21)
GDI.SetPixel(hdc,30,4,0x00112233) ; COLORREF -> native RGB 332211
GDI.TextOut(hdc,4,24,DS:0060h,2)  ; counted "AB"
USER.PostQuitMessage(49h)
MOV AX,4C25h
INT 21h                          ; exit 37
```
Return values are written by actual guest MOV instructions into DGROUP. The
test verifies them, stack restoration, task-specific quit delivery, host
backing pixels and independent per-pixel compositing, including a child window
occluding part of the rectangle and the correct backing pixels exposed when
the child is destroyed. Guards cover padded row strides and external bounds.

**Negative EXEs**
- BADRECT.EXE passes a far output pointer at offset FFFFh. The dispatcher
  raises W16_E_BOUNDS before writing its RECT or drawing anything.
- BADTEXT.EXE reaches the final counted text call with offset FFFEh. The ten
  earlier API calls have their real effects, then the invalid read traps
  before rendering text or posting quit.
- BADIMPORT.EXE imports a nonexistent USER routine. Linking rejects it,
  restores the empty VM, and runs trusted cleanup without entering x86 code.

## Reproduce

From this directory, next to app, ne, x86, win16, tasking, usergdi, window,
integration modules:
```sh
make test
make sanitize
CC=clang LD=ld.lld QEMU=qemu-system-aarch64 tests/run-arm64.sh
python3 fixtures/make_gdi.py .build
```
The last command explicitly emits the 4 EXEs and C header (used in all builds).
ARM64 test shell uses the existing integration harness for semihosting and a
RAM-only Cortex-A57 guest. It needs matching Clang freestanding headers,
and does not access a network, filesystem/disk, or firmware inside the guest.
There were no Mac/VMware Fusion or historical Windows EXE executions. The
fixture under test runs the identical guest bytes on x86-64 host and AArch64
native interpreter. The ELF is an actual ARM64 build.

Observed results: normal guest **73 x86 instructions, 12 real API calls, 25
scheduler slices** at quantum 3, 11 unique imports. Total **31,031 assertions**
per run; host, ASan/UBSan, and native QEMU ARM64 all pass. Pixel comparisons
account for most assertions rather than separate test cases. The screenshot is
from the actual host framebuffer of the normal run, enlarged via nearest
neighbor only. Original 80×54 pixels, child occludes/right segment of the
gray rectangle. It is not a screenshot of a historical Windows desktop.
