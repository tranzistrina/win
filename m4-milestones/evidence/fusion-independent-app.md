# Physical-host VMware Fusion acceptance (reported by the project coordinator)

The exact positive M4 UI optical ISO tested on the owner's Mac in VMware Fusion:
SHA-256 e323e92f2b9f43416ef4e7570730c945a6e4191d6df4640350d8fc0658192b48.
The separate coordinator performed the Mac test; the cloud module author
did not operate that computer.

Observed PASS:
- End/Enter selected and launched the unchanged independently authored
  Win16 Example Application, rather than automatically running a probe.
- F2 Help/About displayed the resource-derived About title, original icon,
  two original labels and OK. Font renders the copyright character as '?'.
- Return closed modal; Alt+A opened it again; Esc dismissed it.
- F2 File Exit yielded normal exit0.
- Up/Enter launched original NOTES; typed a b Backspace c, visible glyph
  pixels (small in this layout). F2 Save/Exit exited0.
- F10 safe shutdown.

This establishes the visible interactive path on the owner's actual Mac/Fusion
for that exact ISO and input sequence. It does not assert permanent disk
persistence: this image uses a volatile RAM scratch FAT filesystem. The QEMU
run independently verifies saved bytes 61 63. No actual Mac data files were
inspected by the cloud module author. Later resize/parser experiments are
separate and not covered by this Fusion result.
