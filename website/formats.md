---
description: >-
  Formats OpenPix Studio reads and writes: its own .opx projects, PSD and PSB with layers, PNG, JPEG, TIFF, HDR and DPX, with sRGB colour management.
---

# File formats

## Projects

OpenPix Studio projects use the `.opx` extension and are written **atomically**: a failure while
saving never destroys the previous file. The format is versioned — version 2 added masks and
text, 3 groups and adjustments, 4 clipping, fill layers, guides and channels, 5 libraries and
gradients, 6 adjustments with more than eight parameters, 7 layer styles, 8 shape paths and 9
smart objects.

Older `.phx` projects still open, and are saved as `.opx`.

## Import

PNG, JPEG, BMP, TGA, GIF, HDR, TIFF, PCX, WBMP, PNM/PAM/PFM, Pixar, Cineon/DPX and PSD/PSB.

PSD and PSB come in **with their layers**: position, name, opacity, visibility, blend mode
(27 keys), clipping, locking, layer masks, groups up to 64 levels, solid colour layers, vector
masks and named alpha channels. RGB and greyscale are accepted at 8 or 16 bits per channel (16
is reduced to 8), compressed as RAW, RLE, ZIP or ZIP with horizontal prediction.

A file is refused with a message rather than opened half-way when the signature or version is
invalid, when the mode is CMYK, Lab, indexed, bitmap, duotone or multichannel, at 1 or 32
bits, or when a side goes over 20000 px. Adjustment layers, gradient and pattern fills without
pixels, and group masks are counted in the report and left out.

An **ICC profile** found in the file is converted to sRGB when the document opens, and the
status bar says so.

## Export

PNG, JPEG, BMP, TGA, TIFF, PSD with layers, PCX, WBMP, PNM/PAM/PFM, HDR, Pixar, Cineon and
DPX.

Exporting to PSD writes version 1, RGB, 8 bits, with the layers in RLE and a composite the
other applications can read. Text, fills and shapes are written as pixels — the file does not
carry the editable source. Layer styles are baked into a copy of the pixels, which leaves the
open document untouched. Adjustment layers are left out, since the composite already shows
their effect.

Saving to PSD is **exporting**: the `.opx` project stays the complete format, and the document
does not start pointing at the `.psd`.

## Colour

Pixels are RGBA8 with non-premultiplied alpha, and the working space is sRGB. Editing at 16
bits per channel is not there yet — 16-bit files are read and reduced to 8.
