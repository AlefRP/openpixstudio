# Changelog

Everything worth knowing about each release of OpenPix Studio. The newest version comes
first; `Unreleased` collects what is already on `main` but has no version yet.

The release workflow reads the section of the version being tagged and uses it as the
release notes on GitHub, so what you write here is what people read when they download.
Write for someone who uses the program, not for someone who reads the diff.

## Unreleased

## 0.1.0 — 2026-12-17

The first public release. The engine and the interface have been in development for a
while; this is the first time they are packaged for other people to install.

### The editor

- **Layers and groups** with 27 blend modes, masks, locking, duplication, reordering,
  merging and offsetting. Groups nest up to 64 levels, and a locked group locks what is
  inside it.
- **Adjustments and filters**: 81 of them — curves, levels, exposure, hue and saturation,
  blurs, sharpening, noise and more — with a live preview before you commit.
- **Selections**: rectangle, ellipse, lasso, polygonal lasso, magnetic lasso and magic
  wand, with union, subtraction and intersection, plus *Select → Modify* for feathering,
  expanding, contracting and bordering.
- **Painting**: brush, pencil, eraser, bucket, gradient, colour replacement and a clone
  stamp that keeps alignment, selection and opacity per stroke.
- **Transform**: scale with linked proportions, free rotation, offset, skew, distort and
  perspective. Transparency and the pixels outside the canvas are preserved, and
  confirming the gesture records one reversible edit.
- **Re-editable text** with any installed font, style, colour and alignment, and **smart
  objects** that convert, transform without loss and can be replaced.
- **History** by state, with actions you can record and replay over a folder in batch.

### Files

- Its own `.opx` project format, which keeps layers, masks, groups and history settings.
  Projects from the earlier names (`.apx`, `.phx`) still open.
- Imports PNG, JPEG, BMP, TGA, GIF, HDR, TIFF, PCX, WBMP, PNM/PAM/PFM, Pixar, Cineon/DPX
  and PSD/PSB. PSD and PSB come in with their layers: position, name, opacity, visibility,
  blend mode, clipping, locking, layer masks, groups, solid colour layers, vector masks
  and named alpha channels.
- Exports to the same list, PSD with layers included. An ICC profile found in a file is
  converted to sRGB when the document opens.

### The interface

- Qt 6 workspace with tool options in context, tabbed documents, and panels for colours,
  layers and history, in an **Ink** (dark) and a **Paper** (light) theme.
- Windows and Linux use a frameless window with an integrated title bar; macOS keeps the
  native frame and menu bar.

### Without a window

- `openpixstudio-cli` converts, exports, inspects and runs recorded scripts over a folder,
  and can drive an open window over MCP for AI agents.

### Packages

- Windows: an installation wizard with a Start menu shortcut and `.opx` file association,
  or a `.zip`.
- macOS: `OpenPixStudio.app` inside a `.dmg`.
- Linux: a `.tar.gz` with a `.desktop` shortcut and `instalar.sh`.
