---
hide:
  - toc
description: >-
  Free and open source desktop image editor for Windows, macOS and Linux: layers, masks, 81 adjustments and filters, PSD files and a command line.
seo_title: OpenPix Studio — free and open source image editor for Windows, macOS and Linux
---

<div class="op-hero" markdown>
<span class="op-hero__chip"><span class="op-hero__rgb" aria-hidden="true"><i></i><i></i><i></i></span>Open source desktop image editor</span>

# Every pixel, <em>in the open.</em>

<p class="op-hero__lead">An image editor with its own C11 engine and a Qt 6 interface: layers, masks, 81 adjustments and filters, and a command line for everything else.</p>

<div class="op-download" data-op-download>
<a class="md-button md-button--primary op-download__button" href="install/#windows" data-os="windows"><svg viewBox="0 0 16 16" width="16" height="16" aria-hidden="true"><path fill="currentColor" d="M1 2.5 7 1.7v5.8H1zM8 1.6 15 .7v6.8H8zM1 8.5h6v5.8l-6-.8zM8 8.5h7v6.8l-7-.9z"/></svg><span><strong>Download for Windows</strong><span class="op-download__file">Installer · .exe</span></span></a>
<a class="md-button md-button--primary op-download__button" href="install/#macos" data-os="macos"><svg viewBox="0 0 24 24" width="16" height="16" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M9 6a3 3 0 1 0-3 3h12a3 3 0 1 0-3-3v12a3 3 0 1 0 3-3H6a3 3 0 1 0 3 3z"/></svg><span><strong>Download for macOS</strong><span class="op-download__file">Disk image · .dmg</span></span></a>
<a class="md-button md-button--primary op-download__button" href="install/#linux" data-os="linux"><svg viewBox="0 0 24 24" width="16" height="16" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="m4 17 6-6-6-6"/><path d="M12 19h8"/></svg><span><strong>Download for Linux</strong><span class="op-download__file">Package · .tar.gz</span></span></a>
<a class="md-button op-download__guide" href="user-guide/">Read the guide</a>
</div>

<p class="op-download__all">Available for Windows, macOS and Linux: <a href="#download">all downloads</a></p>

</div>

OpenPix Studio is a desktop image editor. Pixel processing lives in a **C11 engine**; the
interface is **Qt 6 (PySide6)**. The workspace brings together tools, contextual options,
tabbed documents, colours, layers and history, in an **Ink** and a **Paper** theme — the
same colour scheme, inverted.

![The OpenPix Studio window: integrated title bar, toolbox, canvas with a transparency
checkerboard and the Studio panel](img/app-dark.png#only-dark)
![The OpenPix Studio window: integrated title bar, toolbox, canvas with a transparency
checkerboard and the Studio panel](img/app-light.png#only-light)

In the code the name is `openpixstudio` (the `openpixstudio_native` library, the CMake targets, the
`OPENPIXSTUDIO_*` variables) and projects use the `.opx` extension. Older `.phx` projects still
open and are saved as `.opx`.

## Get OpenPix Studio { #download }

<p class="op-download__lead">The page picks your system for you. Every package is built from the same sources.</p>

<div class="op-cards">
<a class="op-card" href="install/#windows" data-os="windows">
<span class="op-card__badge">Your system</span>
<span class="op-card__icon"><svg viewBox="0 0 16 16" width="16" height="16" aria-hidden="true"><path fill="currentColor" d="M1 2.5 7 1.7v5.8H1zM8 1.6 15 .7v6.8H8zM1 8.5h6v5.8l-6-.8zM8 8.5h7v6.8l-7-.9z"/></svg></span>
<span class="op-card__name">Windows</span>
<span class="op-card__text">An installation wizard, with a Start menu shortcut and file associations.</span>
<span class="op-card__file">OpenPixStudio-Setup.exe</span>
</a>
<a class="op-card" href="install/#macos" data-os="macos">
<span class="op-card__badge">Your system</span>
<span class="op-card__icon"><svg viewBox="0 0 24 24" width="16" height="16" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M9 6a3 3 0 1 0-3 3h12a3 3 0 1 0-3-3v12a3 3 0 1 0 3-3H6a3 3 0 1 0 3 3z"/></svg></span>
<span class="op-card__name">macOS</span>
<span class="op-card__text">OpenPixStudio.app inside a disk image: drag it to Applications.</span>
<span class="op-card__file">OpenPixStudio.dmg</span>
</a>
<a class="op-card" href="install/#linux" data-os="linux">
<span class="op-card__badge">Your system</span>
<span class="op-card__icon"><svg viewBox="0 0 24 24" width="16" height="16" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="m4 17 6-6-6-6"/><path d="M12 19h8"/></svg></span>
<span class="op-card__name">Linux</span>
<span class="op-card__text">A native package with a .desktop shortcut for your menu.</span>
<span class="op-card__file">OpenPixStudio.tar.gz</span>
</a>
</div>

<p class="op-download__note">Prefer to build it yourself? <a href="install/#from-source">Build from source</a> with <code>./build-package.sh</code> or <code>build-installer.cmd</code>.</p>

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
