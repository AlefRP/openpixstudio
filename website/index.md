# OpenPix Studio

OpenPix Studio is a desktop image editor. Pixel processing lives in a **C11 engine**; the
interface is **Qt 6 (PySide6)**. The workspace brings together tools, contextual options,
tabbed documents, colours, layers and history, in a **graphite** and a **white** theme — the
same colour scheme, inverted.

![The OpenPix Studio window: integrated title bar, toolbox, canvas with a transparency
checkerboard and the Studio panel](img/app-dark.png#only-dark)
![The OpenPix Studio window: integrated title bar, toolbox, canvas with a transparency
checkerboard and the Studio panel](img/app-light.png#only-light)

In the code the name is `openpixstudio` (the `openpixstudio_native` library, the CMake targets, the
`OPENPIXSTUDIO_*` variables) and projects use the `.opx` extension. Older `.phx` projects still
open and are saved as `.opx`.

## What it does

- **Raster layers** — opacity, 27 blend modes, visibility, locking, duplication, reordering,
  merging and offsetting.
- **Groups and adjustment layers** — group, ungroup and move layers between groups;
  non-destructive adjustments with a mask, re-editable, evaluated during composition.
- **Selections** — rectangle, ellipse, lasso, magic wand and the combination operators, plus
  **Select → Modify** with feather, expand, contract and border.
- **Painting** — brush, pencil, eraser, bucket, gradient and colour picker.
- **Clone stamp** — `Alt`+click sets the source; painting copies from the active layer, with
  alignment, selection, opacity and one history step per stroke.
- **Transform** (`Ctrl+T`) — scale, linked proportions, free rotation and offset, plus skew,
  distort and perspective. Transparency and off-canvas pixels are preserved; confirming
  records one reversible edit.
- **Re-editable text** (`T`) — installed fonts, size, bold/italic, colour and alignment. The
  layer keeps the text and can be reopened.
- **Smart objects** — convert, transform without accumulated loss, replace the contents and
  export the source.
- **Masks** — layer masks (reveal all, hide all or from the selection; invert, fill,
  enable/disable, load as selection, apply and delete), clipping masks, quick mask and
  painting on the mask.
- **81 adjustments and filters** (24 adjustments, 57 filters) with a live preview.
- **Fill layers**, **guides** with snapping, **alpha channels** and selection transforms.
- **Files** — `.opx` projects written atomically; imports and exports a long list of
  [file formats](formats.md).
- **Actions and batch** — record a sequence of operations and replay it over many files.
- **Command line** — edit and export with no window, or drive an open window
  ([command line](cli.md)).

## Not there yet

Paragraph text, custom shapes and vector boolean operations, editable adjustments and text
imported from PSD, and 16 bits per channel while editing. The clone stamp samples the active
layer only. Groups and adjustments compose per region with a halo; non-local effects still
recompose the whole layer at each step.

## Start here

- [Install](install.md) — packages, the installer and building from source.
- [User guide](user-guide.md) — the workspace, tools and panels.
- [Command line](cli.md) — automation, batches and AI agents.
- [Contributing](contributing.md) — repository layout, boundaries and tests.
