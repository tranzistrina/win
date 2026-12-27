# Native ARM64 USB input

Original clean-room C17 input module. In the **separate QEMU optical input lab**, a
native driver takes over an explicitly dedicated virtual xHCI **after ExitBootServices**.
A real QEMU USB interrupt transfer reaches the native window manager; neither firmware
console events, UART injection nor synthetic reports simulate the hardware in that test.
The standalone lab is not the regular OS, a full USB stack, a Win16 USER message
pump, or evidence that VMware Fusion has booted it.

## Layers

- `hid.c`: boot keyboard/mouse transitions to a 64-event focus-independent FIFO.
  Call `hid_interrupt_in` with the boot protocol (1 keyboard, 2 mouse), **actual**
  successful IN transfer length, and the unaltered packet (no report ID). First
  8/3 bytes used; trailing fields ignored. No toggle on retransmission, duplicate
  key removed, ErrorRollOver/POSTFail/ErrorUndefined do not change state.
  HID_FULL means **retry exactly this packet after draining**: no partial enqueue
  or partial state updates. Mouse delta is signed and clamped without overflow.
  Detach queues key/button releases; if full, drain then retry detach. One caller
  serializes all operations; no allocation, locks, timer repeat or LED writes.
- Native key events keep page-07 USB usage, modifier bitmap, physical Set-1 make
  (E0 encoded in high byte); unsupported scancodes are 0. US ASCII handles letters
  with shift XOR caps, digits, common punctuation, space/tab/CR/backspace.
  Ctrl/Alt/GUI suppress printable text; shortcuts, numpad state, international
  layouts, dead keys/IME, extended Print/Pause sequences and typematic are not implemented.
  Caps follows the press edge regardless of slot order. Relative mouse supports
  3 buttons, no wheel or high-resolution/tablet input.
- `usb_boot.c`: length-bounded configuration-descriptor reader, selects alternate
  setting 0 of a HID boot interface and a single-transaction interrupt IN endpoint.
- `hid_wm.c`: routes through existing WM focus, pointer hit-test/capture and
  target-local coordinates. A busy/full WM leaves the front event queued for
  retry; unfocused keys/text are consumed instead of reaching a later window.
  Drain the sequence before changing focus if key and text must target the same
  window. `WM_EV_KEY_DOWN.a` is a HID usage, **not** a Win16 virtual-key.
- `hid_win16.c`: isolated US usage-to-VK and transition, previous, context,
  extended and scan bits for lParam. Choose this keyboard path with TranslateMessage
  **or** enqueue the translated text; never generate two WM_CHAR messages.
- `xhci_boot.c`: command, event, EP0 and interrupt DMA rings; root reset,
  EnableSlot/AddressDevice/EvaluateContext/ConfigureEndpoint, bounded descriptor
  parsing, SET_CONFIGURATION and SET_PROTOCOL(boot), one interrupt IN in flight.
  The endpoint is not rearmed while the application FIFO is backpressured.
  Bounded polls and descriptor/status checks, direct USB2 LS/FS/HS only, one
  non-hub device on a **dedicated** controller, first configuration, max
  descriptor length 1024, packet size <=64, 4KiB pages, no scratchpads. Tests exercised
  QEMU's declared device speeds only. No MSI/IRQ, USB3, hubs, SMMU mapping,
  noncoherent cache maintenance, general hot-add/enumeration, stall recovery
  or support for two devices on one controller simultaneously. Unplug is handled;
  start a fresh controller on reattach. A non-OK start may already have started
  DMA: call xh_stop and keep DMA storage mapped until successful halt. Never point
  this prototype at the controller of mounted storage. FW release, exclusive
  ownership, correct register aperture, device-coherent DMA, and barriers are
  **platform responsibilities**, not inferred from PCI class alone.

## Reproduce

Sibling module `../window` required. For the optical test, set PROJECT_ROOT to
an inh Desk M2.1+ source tree supplying its own clean-room efi.h, GOP helpers,
original font, mini_runtime.c, and deterministic FAT16 image builder.

```sh
make test controller
ASAN_OPTIONS=detect_leaks=0 make sanitize controller-sanitize   # ptraced containers only
PROJECT_ROOT=/path/to/inh-desk CC=clang-19 LINK=lld-link-19 tests/guest/build.sh
python3 tests/guest/run.py --iso .build/lab/input-lab.iso --out .build/result-kbd --device keyboard
python3 tests/guest/run.py --iso .build/lab/input-lab.iso --out .build/result-mouse --device mouse
python3 tests/guest/run.py --iso .build/lab/input-lab.iso --out .build/result-missing --device missing
```

QEMU AArch64 `virt`, EDK2, xorriso, Python + Pillow. Override QEMU, QEMU_DATA_DIR,
AAVMF, CC, LINK, XORRISO, CPPFLAGS as needed. In the EFI app firmware PCI I/O
identifies specifically 1b36:000d at a root PCI function; BAR0 and ACPI MCFG/SPCR
must be valid, identity-mapped, and a linear GOP framebuffer supplied. After EBS
the app uses a private stack and saved addresses; **this lab retains the firmware's
page tables**, unlike the general OS's separate TTBR0 self-test. EDK2 owns optical
SCSI loading, not the USB event tested. Lab logs QMP-injected key transitions to
its own test UART and shows text in the window. It does not read host keyboard input
outside the guest. The standalone probe intentionally refuses unknown hardware before
EBS; not a Fusion or physical-machine test.

## Measured acceptance

See evidence/ for serial logs, exact framebuffer captures and run summaries. Independent
host input: Shift+A reaches focused down/char/up, **all 140 pixels** of its scaled
5x7 glyph match. 40 further B down/up cycles exercise command-independent transfer
and event ring wrap without loss or duplicate text. Unplug while C is held emits
a release before halt. Separate mouse boot: movement 25/18 -> 21/14 client; left
button changes foreground pixels, then unplug produces release. Missing-controller boot
refuses before releasing firmware. Native tests include 200,000 deterministic
descriptor/report inputs, caps, rollover, bounds, WM FIFO retry and distinct VK/lParam.

Public specifications (protocol facts only; no historical Microsoft/IBM source or assets):
[USB-IF HID 1.11, Appendix B](https://www.usb.org/sites/default/files/documents/hid1_11.pdf),
[Intel xHCI 1.2b](https://cdrdv2-public.intel.com/625472/625472_xHCI_Rev1_2b.pdf),
[Microsoft keyboard input overview](https://learn.microsoft.com/en-us/windows/win32/inputdev/about-keyboard-input).
