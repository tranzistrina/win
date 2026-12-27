# Native window and software raster module

Original, freestanding C11 code for an AArch64 desktop. It is an application-side
**native API**, not the USER/GDI export table of Windows 3.1. No historical
source, binaries, assets or fonts are included. The two production translation
units are `wm.c` and `raster.c`; include `wm.h` from native code. No allocation,
floating point, graphics library, device access, threading, or libc symbols are
needed. The C11 compiler must provide the freestanding standard type headers.
Licensing follows the enclosing project.

## Embed

Allocate a `static wm_state` (it contains both pools) and supply a valid
caller-owned `wm_surface`. `words` is the capacity in **32-bit pixels**, not in
bytes; `stride` is the pitch in pixels, including any padding. Dimensions must be
1…32767, and the final addressed row must fit. Colors are opaque 32-bit raw words
in the format expected by the supplied surface; channel order belongs to the
platform layer. Use a RAM framebuffer and copy damaged regions to display memory
with the target device's pixel masks, write protocol, cache maintenance and
memory attributes. This module does not configure GOP or interrupt handlers.

```c
static wm_state desk;                  /* single owner / single event thread */
wm_surface fb = { pixels, capacity_words, pitch, width, height };
wm_handle h;
wm_info d = { WM_DESKTOP, {20,12,220,134}, window_color,
              WM_VISIBLE | WM_FOCUSABLE, 17 };
if (wm_init(&desk, &fb, desktop_color) != WM_OK) return;
if (wm_create(&desk, &d, &h) != WM_OK) return;
wm_render(&desk, my_painter, app);    /* immediate first frame */
```

All API rectangles carry **edges** `{left,top,right,bottom}`; right/bottom are
exclusive. Window origins are relative to the parent's client origin, and lie in
[-32768,32767]. Window width and height lie in [1,32767]. The screen-coordinate
window bounds and its on-screen intersection through all visible ancestors are
available separately via `wm_screen_bounds`. `wm_query` retrieves local geometry,
flags, color, tag, and parent. A child never draws or receives hit tests outside
its ancestor chain. Top-level windows and sibling groups may overlap; for
children more recently created means higher in that sibling group. Raising and
lowering a parent move its descendants as one unit. `wm_at` inspects from front to
back. At most 64 live windows, of arbitrary nesting within that bound.

Handles encode a slot and its generation. 0 denotes the desktop / no focus /
no capture; never use it for an application window. Stale handles remain invalid
until the *state is reinitialized*. On generation exhaustion the slot is retired
rather than silently recycling an old handle. Destroy recursively invalidates
the subtree, drops its queued traffic, clears dead focus/capture, and clears a
dead related-window handle in other pending focus notifications. No destroy
message is sent to a recipient that no longer exists.

## Input and event delivery

Feed decoded platform input to `wm_input_key`, `wm_input_text` (one valid Unicode
scalar), and `wm_input_pointer`; the module is not a keyboard or mouse driver. A
pointer button-down picks its target *before* raising its top-level window and
focuses the nearest focusable ancestor. A click on empty desktop clears focus.
Captured pointer input goes to the capture owner, even outside the window or
viewport; capture does not change focus or stack order. Release capture
explicitly via `wm_set_capture(w,0)` (hide and destroy release affected captures
automatically). Coordinates delivered with pointer messages are local and
saturate to signed 32-bit if necessary. Pointer button/modifier encoding and key
numbers belong to the caller. Optional wheel, repeat and multi-click mapping are
the adapter's job. Text commits are separate from physical/logical keys.

Call `wm_poll` to remove one FIFO record. For focus changes the delivery order is
old FOCUS_OUT, new FOCUS_IN, then any initiating button event. `a` is the related
handle for focus notifications; for other input `a` is the key/button/scalar and
`b` the modifiers. Custom `wm_post` records carry two unsigned 32-bit values.
Capacity is 128 messages. If a click or focus transition cannot be fully queued
it returns `WM_FULL` **without changing the focus, stack or partial queue**. Drain
and retry; there is no automatic replay of failed input. Only adjacent pointer
moves with the same target, button state and modifiers are coalesced. The
saturating `wm_rejected` counter indicates admission failures. `wm_pending` counts
only FIFO messages. A hidden but not destroyed window can have previously
queued input; it is not retargeted to a different window.

## Invalidate and paint

Call `wm_invalidate(w,h,&local_rect)` on application content changes; a null rect
means the entire client. Geometry, visibility, color, focus, stack changes,
create and destroy invalidate affected screen rectangles. A bounding rectangle
coalesces accumulated damage; a desktop repaint notification is generated when
the FIFO is empty, without taking a queue slot. It is emitted at most once until
`wm_render`. This is a **native compositor wake-up**, not a Win16 WM_PAINT for
an individual window. The notification rectangle is a snapshot: query
`wm_damage` immediately before presenting and `wm_render` will always use the
latest damage. To ensure progress under a sustained input stream, bound the
number of records processed per frame and render whenever `wm_damage` is true.

Render fills the damaged desktop background, then fills affected opaque window
backgrounds and calls the supplied painter back-to-front. A painter may use
trusted per-window application data or an offscreen surface; its `wm_canvas`
has a local origin and effective screen clip. Use the `wm_*` raster primitives
or shrink the clip with `wm_clip`; **do not** replace/expand its bounds or write
unclipped to a raw surface. State-changing window operations are not supported
from a painter; dispatch them later. Callbacks for lower windows can run even
when fully occluded, but the final image respects z-order. Without a painter
windows still show their assigned opaque colors. There is no implicit backing
store; a painter must be able to reproduce its content. This design redraws
what was uncovered when a window is moved or removed.

Raster operations include pixel, solid rectangle, one-pixel frame, reversible
endpoint line, clipped source-copy blit, transparent bitmap-glyph text. Lines skip
directly to the clipped major-axis interval, so even extreme input endpoints
cost at most one screen dimension. Overlapping blits on the *same* surface
handle both copy directions; partially aliased surface views (different bases or
strides) are not supported and return false. A font callback maps each codepoint
to up to 32×32 bitmap bits in caller-defined glyphs; bit 0 is leftmost. Unavailable
or malformed glyphs are skipped. This is **not** a TrueType, DBCS, raster-op,
region or Win16 font implementation.

## Verify

```sh
make test
make sanitize                 # GCC/Clang, ASan and UBSan
CC=clang LD=ld.lld QEMU=qemu-system-aarch64 ./tests/aarch64/run.sh
```

The last command builds and runs a separate, RAM-only, freestanding QEMU
`virt`/Cortex-A57 smoke with no guest filesystem/network or firmware services.
It is **not** a Fusion test and does not change the main EFI image. Only the test
harness uses semihosting to print a marker and quit. On a partial Clang install,
supply its matching resource headers with `CPPFLAGS=-resource-dir=/path/to/clang/19`.
Target builds for a guest before memory attributes/MMU are set should use
`-mstrict-align -mgeneral-regs-only -ffreestanding -fno-builtin`.

Checks recorded for these sources:
* Host GCC: 8/8 suites, 2,090,285 assertions (includes per-pixel comparisons).
* ASan + UBSan: same 8 suites and assertion count, no sanitizer diagnostics.
* Raster cross-checks: 3,200 clipped lines against an incremental independent
  algorithm; 2,600 deterministic blits against a snapshot model; all 49
  signed overlap offsets for a 4×4 block. Scene: 1,000 mutations checked at
  every framebuffer pixel for both color and pointer recipient.
* Separate native AArch64 QEMU execution: `WINDOW_ARM64_PASS 594 guest checks`.
* Multiplatform link: both AArch64 ELF and ARM64 EFI-compatible COFF objects
  link without standard library calls; the COFF link check is not a runnable
  system image.

Remaining integration: call from the native desktop, handle hardware input,
map historical 16-bit handles/messages/exports, implement controls, dialogs,
menus, fonts, clipboard, and application API compatibility above the core.
Neither old binaries nor every original detail become supported by these tests.
