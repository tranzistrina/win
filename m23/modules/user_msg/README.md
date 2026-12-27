# Win16 USER message pump and guest window procedures

This original, bounded ARM64-compatible C module adds a **single-task Win16
message loop** to the existing NE runner and native USER/GDI window system.
The trusted compositor creates a real window only when the emulated program
calls CreateWindow. A WndProc is an executable **guest selector:offset**. No
host function stands in for the application's message handler.

## Run the original program

`fixtures/msgdemo.S` is the complete, originally authored 16-bit guest.
`fixtures/make_ne.py` assembles it with GNU i386 as/ld, produces a two-segment
Windows-target NE with 23 genuine FAR CALL relocation sites, and creates the
positive EXE plus six negative/rejection files. The ready EXE is in
`fixtures/MSGDEMO.EXE`. Test launch uses the existing NE relocation mapper,
emulated CPU, Pascal dispatcher and native compositor. No historical binaries,
source trees or branded assets are required. The fixture uses this runtime's
startup/exit convention, not a fully implemented Windows WinMain startup.

From this module next to the other source modules:

    make test
    make sanitize
    CC=clang LD=ld.lld QEMU=qemu-system-aarch64 make arm64

Native tests use a C11 compiler; assembly regeneration needs Python 3 and GNU
x86 binutils. The bootable M2.2 distribution ships the positive bytes in the
kernel and does not need GNU x86 binutils for a normal EFI build.
`tests/boot_demo.{c,h}` is the FAT launcher acceptance harness integrated into
M2.2 (in the integrated copy these files sit beside user_msg.c). The
standalone `tests/iso_overlay.py` can construct an experimental staging
tree from an untouched M2.1 baseline and launcher source.

## Vertical slice

MSGDEMO registers its class and FAR WndProc; creates a top-level 18x12 client
window; reads the real CREATESTRUCT.cx and its own lpCreateParams from the
callback. Synchronous, nested SendMessage returns the guest-computed DWORD
0xc0debeef. The program posts tagged messages and uses filtered PeekMessage
both with and without removal. In WM_PAINT it calls BeginPaint, fills and
outlines a rectangle, draws a check mark with GDI lines, sets one unusual
COLORREF, and calls EndPaint. GetMessage blocks when there is no work, rather
than returning a phony WM_QUIT or spinning the guest. The harness injects
one VK_A (not physical input). The guest calls TranslateMessage, receives
WM_CHAR='a', posts WM_CLOSE, destroys its own window, posts WM_QUIT and exits
with code 77. Prebound window and HWND counts are zero in the boot test.

Final positive standalone run: **491 guest x86 instructions, 35 imports
dispatched, 11 guest callback entries.** Host, ASan/UBSan and QEMU AArch64
passed 8 test groups: positive lifecycle and rendering; short WNDCLASS or
MSG spans; data selector as a callback; wrong RETF cleanup; rejection from
WM_NCCREATE or WM_CREATE; queue-full/quit/teardown. Source-checkpoint logs
are in evidence/. MSGDEMO is a compatibility probe, not proof arbitrary retail
Win16 applications now work.

## Integration, ownership and bounds

1. Allocate a separate app_process, um_state, ug_state, wm_state, segment arena
   and guest heap for each process. Do not copy/move them while loaded.
2. In your app_services.configure, run ug_init / ug_install for USER and GDI
   before um_install. um_install replaces **only that adapter's** DestroyWindow
   and PostQuitMessage hooks, and rolls back hook registration on installation
   failure. The original ShowWindow, SetWindowText, IsWindow etc. remain live.
3. An optional lend/release surface provider ties a distinct RAM pixel buffer
   to each live window. It must not re-enter guest execution or touch unrelated
   components. Without a surface BeginPaint returns HDC=0; the app can still
   validate a paint request via ValidateRect or DefWindowProc. Actual native
   HWNDs are assigned by ug_bind_window at CreateWindow and retired on
   destruction; stale guest handles are not recycled.
4. **Only run this process through um_run**, not plain app_run/launch_step.
   `launch_open → um_run → launch_close` preserves the launcher's immutable
   NE backing storage and process ownership. UM_WAIT means a filtered
   GetMessage found no message: wake on um_post/um_key/um_post_quit or actual
   redraw work. A call while still blocked retires zero guest instructions.
   Serialize calls; no host threading, timer or input polling inside um_run.
5. Call um_cleanup from the process teardown hook before resetting USER/GDI.
   It releases owned windows/DCs on all exits, including interpreter faults.
   The native compositor must not independently destroy or reparent them or
   run a nested guest callback while it is painting.

Callback frames contain return offset:selector, low/high lParam, wParam,
message, HWND. RETF 10 must restore SS:SP, return to the private RX gate and
come from a guest far-return instruction. CS:IP then returns to whichever
Win16 import was in progress; the handler's DX:AX is preserved for message
returns, the other caller registers are restored. The bridge never executes
guest bytes as native code, recursively enters the Win16 dispatcher, or jumps
to a host function supplied by a guest. Pending callbacks/continuations run
before the next guest instruction. Nesting is capped at eight. Single-step
cooperation favors correctness over emulator throughput.

All pointer and structure loads/stores are span-checked, little-endian and
unaligned-safe. WNDCLASS16=26, MSG16=18, CREATESTRUCT16=34, PAINTSTRUCT16=32
bytes. Pointers inside CREATESTRUCT reference a separate guest-readable,
nonwritable scratch segment; they are valid only during creation notifications.
The optional caller parameter is passed unchanged after validating its first
byte; the guest must still respect its own data type/length. Returning FALSE
from WM_NCCREATE yields HWND=0 after WM_NCDESTROY. Returning -1 from WM_CREATE
yields HWND=0 after WM_DESTROY/WM_NCDESTROY. Waiting, peeking and dispatching
do not modify guest DOS/Win16 selectors to name host memory.

## Implemented contracts and deliberate limits

- USER #57 RegisterClass: local class name (ASCII case-insensitive, <=31 bytes),
  valid procedure inside a mapped executable NE code segment, no class/window
  extra bytes, menus, icons/cursors or brush resources. Instance 0 or current.
  Class style 0 or CS_HREDRAW/CS_VREDRAW bits accepted. At most 12 classes.
- #41 CreateWindow, #53 DestroyWindow, #107 DefWindowProc: top-level client
  windows only, positive explicit size, optional WS_VISIBLE/WS_POPUP flags.
  Accept class string or atom, title <=127 bytes. No nonclient decorations,
  child/owner hierarchy, CW_USEDEFAULT, class inheritance, or destruction of
  a still-creating window. At most 24 application windows. DefWindowProc
  provides default NCCREATE, PAINT validation and CLOSE; other unimplemented
  messages return 0. No promise of the complete historic notification sequence.
- #108 GetMessage / #109 PeekMessage: matching HWND and inclusive message
  range, 0/0 = all; PM_NOREMOVE and PM_REMOVE. Only one task. FIFO of 64 posted
  entries, independent pending quit, then low-priority dirty-window paints.
  Dirty paints repeat until validated. No timers, cross-process posting,
  HWND_BROADCAST, hooks, parent/child filter propagation or system queue.
- #110 PostMessage, #111 SendMessage, #113 TranslateMessage, #114 DispatchMessage,
  #6 PostQuitMessage. SendMessage/DispatchMessage run the guest handler
  synchronously relative to its caller, even during another callback.
  TranslateMessage is an **unmodified US-ASCII subset** (letters/digits,
  space/backspace/tab/return); no dead keys, IME, modifier layout or AltGr.
  um_key expects a Win16 virtual key, not a raw HID usage. A host supplying
  WM_CHAR itself must not also translate the same key. Time comes from
  ug_set_ticks; MSG.pt is (0,0) in this subset.
- #39 BeginPaint / #40 EndPaint use the actual per-window backing HDC,
  marking a whole-client paint scope; #125 InvalidateRect / #127 ValidateRect
  support a null rectangle (entire client, non-erasing). No complex regions,
  background erase message, DPI, menus/dialogs, general GetDC or printing.
- Invalid guest address spans, procedure targets or callback return frames
  fault the individual task. Ordinary unsupported styles, stale handles or
  admission failures return failure, not new implicit functionality. No API
  profiling outside these represented contracts; no Fusion or physical input
  assertion based on the module-only QEMU tests.

Original implementation based on public interface conventions. Ordinal and
structure reference (declarations only): [USER16 exports](https://github.com/wine-mirror/wine/blob/master/dlls/user.exe16/user.exe16.spec),
[Win16 types](https://github.com/wine-mirror/wine/blob/master/include/wine/winuser16.h).
