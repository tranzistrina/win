# M5.1 — optional official Microsoft WinFile artwork

Native ARM64 UEFI experimental desktop, derived from the frozen `m5` milestone. This variant uses eight authentic graphics from the official Microsoft WinFile `original_plus` source tree, commit `b25c3426d88858b7612cc25fedfbe63d4649e305`. Microsoft assets remain MIT licensed; their original license, checksums and pixel mapping are provided in `importer/asset-import/official-winfile/`. No proprietary Windows 3.1 operating system source, binaries, fonts, or icons are included. This is not a full Windows 3.1 clone.

## Run in VMware Fusion on Apple silicon

Download `dist/inh-M5-WinFile-MIT.iso.gz`, decompress with `gunzip`, attach the ISO to a new ARM64 UEFI guest and boot. It is the exact ISO tested on Apple M5. The boot and File Manager artwork were observed in Fusion and F10 safely closed the desktop; switching C: by mouse was not confirmed in that Fusion run. The complete application, drive, window, cursor and exit regression passed in QEMU, including 2,336 exact rendered official pixels. See `overlay/evidence/winfile-mit/` and `overlay/docs/M5-local-assets.md`. The screenshot below is real QEMU framebuffer output.

![File Manager](overlay/evidence/winfile-mit/07-file-manager-front.png)

## Rebuild or import your own authorized resource files

Copy the frozen `m5` source tree to a disposable workspace, overlay `overlay/` on it, then use `importer/asset-import/asset_import.py` with the exact official mapping. See the [importer README](importer/asset-import/README.md), [official asset notice](importer/asset-import/official-winfile/NOTICE.md) and [renderer build instructions](overlay/docs/M5-local-assets.md). Keep generated local resource headers private unless redistribution is authorized. The ordinary M5 build remains byte-identical to the frozen M5 (no asset table). Synthetic test assets are independently authored test fixtures only.

## Licensing

The project root license is MITNC-1.0 for work to which the owner can apply it. Previously granted MIT rights and third-party licenses are preserved. In particular, the archived importer retains its own original MIT notice, and Microsoft's WinFile assets are separately MIT, not MITNC. The original Microsoft notice is also embedded in the official-assets ISO.

ISO SHA-256: `22035a76d365baf92bd067aed5c0f074537060b3b5b6baf119c0626aa1db6145`.
