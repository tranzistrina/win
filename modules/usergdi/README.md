# Win16 USER/GDI adapter for the native compositor

This original freestanding C11 adapter connects the registered Win16 dispatcher
(`../win16`) to the native software window system (`../window`). It is **not the
complete USER or GDI API**, and doesn't implement proprietary Windows code or
include any historical assets. It executes native functionality behind 12
registered guest calls. The dispatcher owns Pascal argument decoding, guest
segment checking, far returns and callee stack cleanup.

## Host / loader integration

```c
static ug_state api; /* retained, one per VM for the entire session */
/* vm and wm have already been initialized. Modules may already exist. */
uint16_t user = w16_module_add(&vm, "USER");
uint16_t gdi = w16_module_add(&vm, "GDI");
if (!ug_init(&api, &vm, &wm) || ug_install(&api, user, gdi) != W16_OK)
    return; /* never enter guest on failed registration */

uint16_t hwnd = ug_bind_window(&api, native_window);
/* caller initializes and owns this separate packed XRGB8888 memory.
   Do not use the actual display buffer as a backing surface. */
wm_surface s = {pixels, pixel_capacity, pixel_pitch, client_w, client_h};
uint16_t hdc = ug_bind_dc(&api, hwnd, &s);
if (!hwnd || !hdc) return;
/* Pass real handles to guest through its own data/ABI adapter as necessary. */

/* Platform run loop, outside guest dispatch: */
ug_set_ticks(&api, platform_milliseconds_since_boot);
wm_render(&wm, ug_paint, &api); /* only when there is damage */
uint16_t exit_code;
if (ug_take_quit(&api, guest_task, &exit_code)) {
    /* host consumes pending quit, stops/disposes task per scheduler policy */
}
```

All native pointers/host functions are trusted, never exposed as guest handles.
The host must keep both `wm_state` and VM alive, serialize mutations, keep
backing buffers valid until explicitly released or native window destroyed, and
must not use overlapping VM/storage/framebuffer memory for these buffers.
Never reset the adapter or native compositor while guest references survive.
No allocations or libc calls; the adapter owns only fixed pools. CreateWindow,
GetDC, BeginPaint and similar entry points are **not installed**. Register the
modules first, install hooks once per state, and do not replace them behind the
adapter. If a hook is unavailable or conflicts, registration rolls back every
hook it added, preserving the existing hook.

HWND and HDC are allocated from the same monotonic 16-bit ID space; 0 and
0xFFFF are reserved. At most 64 mappings and 32 DCs are live, and a session can
issue at most 65,534 distinct IDs before returning zero on exhaustion. The
compositor's own generation checks reject stale windows (including child
destruction). Rebinding a still-live native window returns its current guest
handle. Unbinding explicitly forgets the mapping and its associated DCs but
doesn't destroy the window. Releasing a DC does not erase its caller's memory.
An owned DC must have the exact client dimensions at bind time; resized
windows show the intersection with the existing buffer and the native
background elsewhere. One DC per registered window. Memory DCs (owner 0) draw
only into their supplied buffer. Distinct DCs may not alias each other or the
native framebuffer. This is not a process boundary or multi-tenant isolation
layer. One guest cannot dictate native buffer addresses or callback code.

## Installed calls and behavior

These names/ordinals/signatures are from the existing Win16 dispatcher
contract, and only the limited semantics below are implemented.

| Library / ordinal | API | Implemented behavior |
|---|---|---|
| USER 6 | PostQuitMessage(int) | one pending exit code per current task, last value wins; native consumer via ug_take_quit; not a full GetMessage queue |
| USER 13 | GetTickCount() | caller-fed millisecond uptime modulo 2^32, not a simulated advancing timer |
| USER 33 | GetClientRect(HWND, LPRECT) | 8-byte LE signed 16-bit RECT, origin (0,0), right/bottom client width/height; validates entire write |
| USER 37 | SetWindowText(HWND, LPCSTR) | copies up to 255 bytes plus NUL from guest; invalid span/unterminated string traps; retains metadata & invalidates native window (no WM_SETTEXT/class-specific behavior) |
| USER 42 | ShowWindow(HWND, int) | 0 hide; 4/8 show without activation; 1/5/9 show/raise/focus fixed-geometry top-level focusable window; returns previous visible flag |
| USER 47 | IsWindow(HWND) | one for valid live mapping, zero otherwise |
| USER 53 | DestroyWindow(HWND) | native recursive destruction and invalidation of guest mapped descendants/DCs, returns Boolean |
| GDI 19 | LineTo(HDC,int,int) | one-pixel solid line excludes endpoint and updates current position |
| GDI 20 | MoveTo(HDC,int,int) | updates current position and returns previous signed-16 position packed X in AX, Y in DX |
| GDI 27 | Rectangle(HDC,int,int,int,int) | filled solid brush and one-pixel rectangular frame; excludes right/bottom edges |
| GDI 31 | SetPixel(HDC,int,int,COLORREF) | bounded pixel write, converts 0x00BBGGRR guest to 0x00RRGGBB RAM and returns actual COLORREF; FFFFFFFF on failure |
| GDI 33 | TextOut(HDC,int,int,LPCSTR,int) | up to 255 bytes ASCII incl. counted embedded NUL; bounded read, fixed transparent monochrome bitmap glyph callback |

ShowWindow has no maximized/minimized placement state. Other commands return
`W16_E_UNSUPPORTED`. Showing with activation preflights the focus queue,
including a hidden target; hide on a full focus-change queue does not change
the window. DestroyWindow does not synthesize arbitrary guest window procedure
callbacks. Invalid HWND gives false for ShowWindow, IsWindow, DestroyWindow;
void calls GetClientRect and SetWindowText trap on an invalid handle. An invalid
HDC returns false for Boolean drawing calls and FFFFFFFF for long position/color
calls. Invalid far pointer, unsupported palette COLORREF on SetPixel (returns
FFFFFFFF), non-ASCII TextOut, unsupported show mode, and invalidated objects have
explicit behavior rather than successful no-ops masquerading as compatibility.
The dispatcher returns traps without committing registers; tests assert this.
GetClientRect and SetWindowText follow the existing historical void-return
contract, not the evolved Win32 Boolean ABI.

Backing pixels and native compositor must use the same `0x00RRGGBB` RAM layout.
The host configures the display device's independent output packing. The default
DC selects black pen/text and opaque white brush, configurable through trusted
`ug_dc_colors`. No object-selection, ROP, color palette, transform, alpha, path,
font storage, DBCS or code-page converter. Supply an isolated glyph callback
with `ug_set_font`; it must be pure/non-reentrant, and may supply up to 32×32
one-bit glyph masks. Missing/invalid glyphs are skipped by the native rasterizer.
A nonzero TextOut without any font provider traps; unsupported bytes do not
partially draw. Preconfigured glyph drawing is transparent-only, not Win16's
default DC background mode. The copied window title is accessible through
`ug_title` for the host's eventual non-client chrome. The title is not rendered
automatically by this client adapter.

MessageBox is intentionally not installed: no real Win16 modal/user input loop
exists yet. Keep any earlier synthetic integration test hook separate.

## Verify

```sh
make test
make sanitize
CC=clang LD=ld.lld QEMU=qemu-system-aarch64 ./tests/aarch64/run.sh
```

Run from the usergdi directory next to the window and win16 modules. Clang
needs its matching freestanding headers; add
`CPPFLAGS=-resource-dir=/path/to/clang/19` for a partial installation.
The QEMU harness is a separate ARM64 RAM program. No UEFI integration or physical
Mac test was performed. It runs the same five suites as the native host, with
synthetic guest registers and actual decode/dispatch, not an x86 binary
interpreter. Tested using GCC on x86-64 and Clang 19.1.7 + LLD + QEMU Cortex-A57:
5/5 suites, 4,474 assertions in each of host, ASan/UBSan, and native ARM64 guest;
no unresolved symbols in final ELF, successful ARM64 COFF link with
`/nodefaultlib`.

## Public semantics references

The historical signatures/ordinals are maintained separately with the
dispatcher. Modern analogous behavioral references are used for independent
reimplementation, not a claim that the modern ABI equals Win16:

- https://learn.microsoft.com/windows/win32/api/winuser/nf-winuser-showwindow
- https://learn.microsoft.com/windows/win32/api/winuser/nf-winuser-postquitmessage
- https://learn.microsoft.com/windows/win32/api/sysinfoapi/nf-sysinfoapi-gettickcount
- https://learn.microsoft.com/windows/win32/api/wingdi/nf-wingdi-lineto

Only documented interface concepts are used; no leaked/historical source
material was fetched or consulted.
