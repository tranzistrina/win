# Third-party test input and tools

**This is a source-only compatibility patch.** It does not redistribute the
compiled TransmissionZero EXE, linked Open Watcom RTL, Open Watcom installer,
toolchain binaries or generated header containing the EXE bytes. Build the
test image locally with build_upstream.sh; the project itself remains source
licensed under MIT except third-party notices and materials under their own
terms.

TransmissionZero's Win16 Example Application 1.4:
- Source: https://github.com/TransmissionZero/Win16-Example-Application/tree/38921f05e442af20e52b253c714500ada0eccd68
- tag: rel/v1.4; annotated tag object 4a126ea40f13d29af1693f7079704a71900501e8
- Upstream license: Unlicense, exact License.txt copied alongside this notice.
- Original C/RC inputs used without any content changes. Case-sensitive Linux
  builds merely create symbolic links for header filenames.

Open Watcom toolchain and linked runtime:
- Release: https://github.com/open-watcom/open-watcom-v2/releases/tag/2026-12-05-Build
- Installer: https://github.com/open-watcom/open-watcom-v2/releases/download/2026-12-05-Build/open-watcom-2_0-c-linux-x64
- Official asset SHA-256: edfa16747c02fa962dca1489dde2233257c93182b46dc1dbf42a6ea1492f74ad
- Source of compiler and RTL: https://github.com/open-watcom/open-watcom-v2/tree/863c45c6e5a507a5466c38fbbb7cf1171b23c5f8
- Release annotated tag object: eff22c47d2bbffd99cd9cc356b434ffe312e6b13; peeled commit 863c45c6e5a507a5466c38fbbb7cf1171b23c5f8.
- License: Sybase Open Watcom Public License version 1.0; exact included copy
  of the official installer license. The compiler reported Version 2.0 beta
  Dec 5 2026 08:28:26 (64-bit).
- The EXE generated locally contains Open Watcom copyrighted runtime code.
  This runtime is not MIT or Unlicense simply because the application code is.
  The license §2.2(d) requires a source-availability notice in the object
  code and related documentation when deploying covered object code; other
  §2.1 / §2.2 conditions also apply. The test binary already contains a runtime
  copyright string but we did not verify full notice compliance in its code.
  For that reason this package intentionally excludes the linked binary and
  binary-derived C header, not just the large compiler toolchain.
- Any use/reproduction/modification/distribution of the Open Watcom covered
  software is subject to its license; do not use covered software if you do
  not accept its terms.

Toolchain SHA-256 from the exact installed official asset:
```
63c33bc9f01cffb262c038b20817d0aabc163db2c3f3c2c3da6be33b6ed62b06  binl64/wcc
c322d34b7d3ff97957a804a29b4d13a88bb90500699b64c566300d88db429e11  binl64/wlink
ff0c5580720e3deb033d10dc4d5faebf0ca8663a18f88457ab38bdc6eb1f063e  binl64/wrc
4cd37339481939b4b621f84cb7179d35b79935421d9223082ec2ade8ec05d02d  lib286/win/clibs.lib
fa31b73f142358967a8cb0f650c5a168a6fdf4ffaf376ab1120143d1477201c0  lib286/win/windows.lib
```

Actual first tested EXE 4,838 bytes:
dabad51b8cc29b604850fdcf6aad4ebe99784a4f092cadaf4237662c23c0acda

Second independent local build: 
d70d3e99da4afa4c0ef60ace93d437891920819b011dce9afaa6b0d9a13d38a7

Exactly two bytes at offsets 0x10D2-0x10D3 differ in this rebuild, in
VS_FIXEDFILEINFO.dwFileDateLS timestamp field of the version resource.
All code/relocations and remaining bytes are unchanged. Neither executable
was modified or normalized for the test. The full import list and build
commands are documented in the patch README.
