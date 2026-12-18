---
description: >-
  Formats OpenPix Studio reads and writes: its own .opx projects, PSD and PSB with layers, PNG,
  JPEG, TIFF, HDR and DPX, palettes and .cube lookup tables, with sRGB colour management.
---

# File formats

Eighteen formats open and fifteen of them save. The difference matters in one place: a
project is the only file that keeps everything — the layers, the masks, the text you can still
edit — and everything else is either a flat image or a format that drops something on the way.

## What opens, what saves

| Format | Extension | Opens | Saves | |
| --- | --- | :-: | :-: | --- |
| Project | `.opx` | ● | ● | Everything the document has |
| Photoshop | `.psd` | ● | ● | Opens with layers; saves flattened to pixels |
| Large document | `.psb` | ● | — | Opens with layers |
| PNG | `.png` | ● | ● | 8 or 16 bits, with alpha |
| JPEG | `.jpg`, `.jpeg` | ● | ● | Quality is yours to set |
| TIFF | `.tif`, `.tiff` | ● | ● | 8 or 16 bits |
| GIF | `.gif` | ● | — | First frame |
| BMP | `.bmp` | ● | ● | |
| Targa | `.tga` | ● | ● | |
| PCX | `.pcx` | ● | ● | |
| Radiance HDR | `.hdr`, `.pic` | ● | ● | High dynamic range |
| Pixar | `.pxr` | ● | ● | |
| Cineon | `.cin` | ● | ● | Film scans |
| DPX | `.dpx` | ● | ● | Film and video |
| Netpbm | `.pbm`, `.pgm`, `.ppm`, `.pnm`, `.pam` | ● | ● | |
| Portable float | `.pfm` | ● | ● | Floating point |
| WBMP | `.wbmp` | ● | ● | One bit |
| Older projects | `.apx`, `.phx` | ● | — | Saved back as `.opx` |

## Projects

A project is written **atomically**: the new file is complete before it takes the old one's
place, so a crash or a full disk never costs you the version you had.

The format is versioned, and each version added something:

| Version | What it brought |
| --- | --- |
| 1 | Pixel layers and the selection |
| 2 | Per-layer masks, and the source of a text layer |
| 3 | Groups and adjustment layers |
| 4 | Clipping masks, fill layers, guides and alpha channels |
| 5 | Gradients with several stops, and pattern fills |
| 6 | Adjustment layers with more than eight settings |
| 7 | Layer styles |
| 8 | The paths of shape layers |
| 9 | Smart objects, with their corners and the original |

Saving writes the **oldest version that can hold the document**, so a simple project still
opens in an older build of the program. Files written under the two previous names of this
application open too, and are saved back as `.opx`.

## PSD and PSB

PSD and PSB come in **with their layers**: position, name, opacity, visibility, blend mode
(27 keys), clipping, locking, layer masks, groups up to 64 levels, solid colour layers, vector
masks and named alpha channels. RGB and greyscale are accepted at 8 or 16 bits per channel (16
is reduced to 8), compressed as RAW, RLE, ZIP or ZIP with horizontal prediction.

A file is refused with a message rather than opened half-way when the signature or version is
invalid, when the mode is CMYK, Lab, indexed, bitmap, duotone or multichannel, at 1 or 32
bits, or when a side goes over 20000 px. Adjustment layers, gradient and pattern fills without
pixels, and group masks are counted in the report and left out.

Exporting to PSD writes version 1, RGB, with the layers in RLE and a composite the other
applications can read — 8 bits per channel, or 16 when you ask for them. Text, fills and shapes are written as pixels — the file does not
carry the editable source. Layer styles are baked into a copy of the pixels, which leaves the
open document untouched. Adjustment layers are left out, since the composite already shows
their effect.

!!! note "Saving to PSD is exporting"

    The `.opx` project stays the complete format, and the document does not start pointing at
    the `.psd`. If you edit the PSD and save again, you are exporting again.

## Palettes and lookup tables

| File | Extension | What it is |
| --- | --- | --- |
| Swatches | `.aco`, `.ase` | Colour palettes, read and written |
| Lookup table | `.cube` | A 1D or 3D LUT, applied as a colour grade |

A `.aco` file carries its colours in whichever space it was written — RGB, HSB, CMYK, Lab or
greyscale — and each is converted on the way in. A `.cube` is loaded by the **Colour lookup**
adjustment, so a grade made somewhere else can be applied here.

## Colour

Pixels are RGBA8 with non-premultiplied alpha, and the working space is sRGB. An **ICC
profile** found in a file is converted to sRGB when the document opens, and the status bar says
so.

Editing at 16 bits per channel is not there yet: a 16-bit file is read and reduced to 8. The
bit depth you can still choose is the one in the file you write — `--depth 16` on the
[command line](cli.md), for `.png`, `.tif` and `.psd`.
