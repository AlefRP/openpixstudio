<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="assets/readme/banner-dark.svg">
  <img src="assets/readme/banner-light.svg" alt="OpenPix Studio — image editor with a C11 engine and a Qt 6 interface" width="100%">
</picture>

**[Features](#features)** · **[Install](#install-and-run)** · **[Architecture](#modular-architecture)** · **[Tests](#build-and-test)** · **[Contracts](specs/README.md)** · **[Documentation](https://openpixstudio.org/)**

[![Build](https://github.com/AlefRP/openpixstudio/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/AlefRP/openpixstudio/actions/workflows/ci.yml)
[![Documentation](https://github.com/AlefRP/openpixstudio/actions/workflows/docs.yml/badge.svg?branch=main)](https://openpixstudio.org/)
[![Latest release](https://img.shields.io/github/v/release/AlefRP/openpixstudio?label=release&color=6246ea)](https://github.com/AlefRP/openpixstudio/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/AlefRP/openpixstudio/total?color=6246ea)](https://github.com/AlefRP/openpixstudio/releases)
[![Platforms](https://img.shields.io/badge/platforms-Windows%20%7C%20macOS%20%7C%20Linux-6246ea)](https://openpixstudio.org/install/)
[![Engine](https://img.shields.io/badge/engine-C11-6246ea)](docs/architecture.md)
[![Interface](https://img.shields.io/badge/interface-Qt%206%20(PySide6)-6246ea)](ui/)
[![License](https://img.shields.io/github/license/AlefRP/openpixstudio?color=6246ea)](LICENSE)

</div>

OpenPix Studio is a desktop image editor: pixel processing lives in a **C11 engine** and the
interface is **Qt 6 (PySide6)**. The workspace brings together tools, contextual options,
tabbed documents, colours, layers and history, in an **Ink** and a **Paper** theme — the
same colour scheme, inverted.

In the code the name is `openpixstudio` (the `openpixstudio_native` library, the CMake targets, the
`OPENPIXSTUDIO_*` variables) and projects use the `.opx` extension; older `.phx` projects still
open and are saved as `.opx`. The brand is an O made of pixels, open at one corner, on a transparent
background (`assets/brand.svg`, with a simplified variant for 16–32 px).

> The full documentation — in **English**, **Portuguese** and **Spanish** — is at
> **<https://openpixstudio.org/>**. The pages live in [`website/`](website/) and are
> published on every push to `main`.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="assets/readme/app-dark.png">
  <img src="assets/readme/app-light.png" alt="The OpenPix Studio window: integrated title bar, toolbox, canvas with a transparency checkerboard and the Studio panel" width="100%">
</picture>

## Features

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="assets/readme/features-dark.svg">
  <img src="assets/readme/features-light.svg" alt="Layers and groups, selections, painting, 81 adjustments and filters, transform, re-editable text, smart objects, history and actions, command line" width="100%">
</picture>

<details>
<summary><b>Everything that already works</b></summary>

<br>

- **Raster layers** — opacity, 27 blend modes, visibility, locking, duplication, reordering,
  merging and offsetting.
- **Groups and adjustment layers** — group, ungroup and move layers between groups;
  non-destructive adjustments with a mask, re-editable, evaluated during composition.
- **Selections** — rectangle, ellipse, lasso, magic wand and the combination operators;
  **Select → Modify** with feather, expand, contract and border.
- **Clone stamp (`S`)** — `Alt`+click sets the source; painting copies from the active layer,
  with alignment, selection, opacity and one history step per stroke.
- **Painting** — brush, pencil, eraser, bucket, gradient and colour picker.
- **Transform (`Ctrl+T`)** — scale, linked proportions, free rotation and offset, plus skew,
  distort and perspective. Transparency and off-canvas pixels are preserved; confirming
  records one reversible edit.
- **Re-editable text (`T`)** — installed fonts, size, bold/italic, colour and alignment. The
  layer keeps the text and can be reopened; to paint over it, Layer → Rasterize.
- **Smart objects** — convert, transform without accumulated loss, replace the contents and
  export the source.
- **Masks** — layer mask (reveal all, hide all or from the selection; invert, fill,
  enable/disable, load as selection, apply and delete), clipping mask, quick mask and painting
  on the mask.
- **81 adjustments and filters** (24 adjustments and 57 filters) with a live preview — curves,
  per-channel levels, exposure, vibrance, colour balance, black and white, photo filter,
  temperature, gradient map, auto tone and contrast, motion blur, median, high pass, diffuse
  glow, oil paint, vignette, twirl, pinch, waves, clouds, minimum/maximum and the blur, noise,
  pixelate, distort, render, stylize and video families. The full list is in contracts
  [06](specs/06-ajustes-e-filtros.md), [15](specs/15-mascara-texto-e-efeitos.md) and
  [22](specs/22-ajustes-e-filtros-leva-4.md).
- **Fill layers** (solid colour, gradient), **guides** that snap to guides, the grid and the
  edges, **alpha channels** (save/load a selection) and selection transforms
  ([contract 17](specs/17-camadas-e-documento.md)).
- **Image** — image and canvas size, crop, rotate, flip and merge visible.
- **Files** — `.opx` projects written atomically (a failure while saving does not destroy the
  previous file; version 2 holds masks and text, 3 groups and adjustments, 4 clipping, fill
  layers, guides and channels, 5 libraries and gradients, 6 adjustments with more than eight
  parameters, 7 layer styles, 8 shape paths and 9 smart objects). Imports PNG, JPEG, BMP, TGA,
  GIF, HDR, TIFF, PCX, WBMP, PNM/PAM/PFM, Pixar, Cineon/DPX and PSD/PSB; exports PNG, JPEG,
  BMP, TGA, TIFF, PSD with layers, PCX, WBMP, PNM/PAM/PFM, HDR, Pixar, Cineon and DPX.
- **Workspace** — history, several documents, zoom, drag and drop, resizable or floating
  panels, an integrated title bar and swatches in grouped strips with "My colours"; the theme
  and the layout are saved between sessions.
- **Actions and batch** — record a sequence of operations and replay it over many files.
- **Command line** — `open-pix-studio-cli.cmd --help` / `./open-pix-studio-cli.sh --help` (or
  `python -m ui.cli`) edits and exports with no window; with `--bridge` it drives the window
  that is already open. Contract in
  [specs/20](specs/20-automacao-e-linha-de-comando.md).

</details>

Not there yet: paragraph text, custom shapes and vector boolean operations, editable
adjustments and text imported from PSD, and 16 bits per channel while editing. The clone stamp
samples the active layer only. Groups and adjustments compose per region with a halo;
non-local effects still recompose the whole layer at each step. See the
[roadmap](specs/10-roadmap.md).

## Install and run

Windows, Linux and macOS. The logic to prepare, build, run and package is the same on all
three (`tools/openpixstudio.py`); each system only has the wrapper that calls Python.

**Windows**

```powershell
powershell -ExecutionPolicy Bypass -File tools/setup-ui.ps1
```

```powershell
.\open-pix-studio.cmd
```

**Linux and macOS**

```sh
tools/openpixstudio.sh setup
```

```sh
./open-pix-studio.sh
```

`open-pix-studio.cmd` and `./open-pix-studio.sh` are the development launcher: they rebuild the engine and
run from the sources, so you never open a stale package after a code change. Every script in
the root comes in a pair — `open-pix-studio-cli.cmd` and `./open-pix-studio-cli.sh` for the command line,
`build-installer.cmd` and `./build-package.sh` to produce what you install. General commands go
through the conductor: `tools/openpixstudio.ps1 <command>` on Windows, `tools/openpixstudio.sh <command>`
elsewhere; `--help` lists them all.

To build from source you need **Python 3.10–3.15**, **CMake 3.20+**, **Ninja** and a **C11**
compiler (MinGW-w64 or MSVC on Windows, GCC or Clang on Linux, Xcode's Clang on macOS — with
`brew install libomp` for OpenMP). The Python and Qt versions are pinned in
`ui/requirements*.txt`; the C libraries are in `third_party`. What changes from one system to
the next — window, package and what was verified where — is in
[docs/platforms.md](docs/platforms.md).

### Build the installer (Windows)

```powershell
.\build-installer.cmd
```

It prepares the environment, builds the engine, packages the application and writes
`dist\OpenPixStudio-Setup-<version>.exe` (`dist/` is ignored by git; the build and the intermediate
package stay in the external area). `-OutputDir <folder>` picks another destination.

The installer writes to `C:\Program Files\OpenPix Studio` for every user (asking for administrator
rights) or to `%LOCALAPPDATA%\Programs\OpenPix Studio` for you alone (no administrator), creates
shortcuts, associates `.opx` and shows up under "Installed apps". Opened again, it offers
**Update** or **Uninstall**. It also accepts `--silent`, `--target <folder>` and `--all-users`;
details in [docs/architecture.md](docs/architecture.md#installer).

### System package

```powershell
powershell -ExecutionPolicy Bypass -File tools/package-ui.ps1
```

```sh
./build-package.sh
```

Each system gets its own format: on **Windows**, `OpenPixStudio.exe` + `_internal` (with Python and
Qt) and a `.zip`; on **Linux**, the same folder with `openpixstudio.desktop`, an icon and
`instalar.sh`, packed as `.tar.gz`; on **macOS**, `OpenPixStudio.app` inside a `.dmg` with a
shortcut to `/Applications`. The executable has to stay next to its `_internal` folder.

The installer above is Windows only — on Linux and macOS installing is the native package
(`instalar.sh` copies to `~/.local`; the `.app` goes to `/Applications`).

> [!NOTE]
> Builds, the Python environment, packages, rasterised icons and screenshots are created under
> `%LOCALAPPDATA%/OpenPixStudio/workspaces/<project-id>` on Windows,
> `~/Library/Caches/OpenPixStudio/...` on macOS and `$XDG_CACHE_HOME/OpenPixStudio/...` on Linux, always
> **outside the source tree** — the exception is the final installer, in `dist/`.
> `OPENPIXSTUDIO_WORK_DIR` picks another external area. `knowledge-base/` is kept as reference
> material, excluded from the code, the tests and the distribution.

## Modular architecture

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="assets/readme/arch-dark.svg">
  <img src="assets/readme/arch-light.svg" alt="core ← io ← editor ← bridge in C; paths and themes ← brand, style, native and translations ← components ← dialogs ← features ← window ← main and installer in Python" width="100%">
</picture>

It is a modular monolith: a module only depends on the ones below it, and
`tools/check_architecture.py` fails if an include or an import climbs a level.

Pixel processing, composition, painting, transforms and history live in **C**. Qt provides the
widgets, the canvas and native font rendering. The interface uses `ui/components` for
presentation and signals, `ui/window.py` for coordination and `ui/features` for the desktop
flows; `ui/themes.py` holds the design colours and measurements, and `ui/style.py` applies
them. The `src/bridge` bridge exposes the native editor without exporting its internal
structures.

Only `ui/native.py` loads the library and knows the `qx_*` ABI. The bridge validates every
input (indices, non-finite numbers, paths) and always returns valid JSON. Qt is the only
frontend: the old C frontend and the dependencies that only it used were removed.

[Detailed architecture](docs/architecture.md) · [Agent instructions](AGENTS.md) ·
[Functional contracts](specs/README.md)

## Build and test

One command checks everything, the same on all three systems:

```powershell
powershell -ExecutionPolicy Bypass -File tools/check.ps1
```

```sh
tools/openpixstudio.sh check
```

It covers the module boundaries, a build with warnings as errors, the native tests in Release
and in Debug (the history invariants) and the interface tests. To run the parts separately (the
helper centralises the paths; you do not have to create a `build` or a `.venv` in the project):

```powershell
. .\tools\workspace-paths.ps1
```

```sh
. tools/workspace-paths.sh   # sets OPENPIXSTUDIO_BUILD_DIR, OPENPIXSTUDIO_PYTHON and friends
```

```powershell
cmake --build $OpenPixStudioBuildDir
```

```powershell
ctest --test-dir $OpenPixStudioBuildDir --output-on-failure
```

```powershell
& $OpenPixStudioPython -B -m unittest discover -s tests -p "test_*.py"
```

The native tests cover the domain and the editor operations, including the clone stamp,
transforms and RGBA insertion. The Qt tests exercise editing flows through the native
boundary. A change should verify the cases it affects: pixels, transparency, selection,
locking, undo/redo and failures that leave no partial edit.

For a screenshot of the interface without taking over the desktop:

```powershell
. .\tools\workspace-paths.ps1; $env:QT_QPA_PLATFORM = 'offscreen'; & $OpenPixStudioPython -B -m ui --capture "$OpenPixStudioArtifactsDir/visual-review/dark.png" --size 1440x900
```

Use `--light` for the Paper theme and `QT_SCALE_FACTOR` for other scales. Visual checks should
include both themes, small windows, dialogs and DPI; a geometry test is not a substitute for
inspecting the image. Results from one machine do not guarantee every resolution, nor the
performance of a commercial editor.

## The documentation site

The pages in [`website/`](website/) are Markdown in three languages — `install.md` is English
(the default), `install.pt.md` Portuguese and `install.es.md` Spanish. Build or preview them
with the conductor:

```sh
python tools/openpixstudio.py docs --serve
```

A push to `main` runs `.github/workflows/docs.yml`, which builds the same way and publishes to
GitHub Pages: updating the documentation in a commit updates the site.

## Sources and dependencies

```text
src/             C engine, I/O, editor operations and the ABI
ui/              the Qt package: components/, dialogs/, features/ and coordination
assets/          the OpenPix Studio brand, source vector icons and the README images
tests/           native tests and Qt integration tests
tools/           prepare, build, run, package and asset generation
cmake/           build functions
specs/           functional contracts and the roadmap (Portuguese)
docs/            architecture, platforms and dependency notices
website/         the pages of the documentation site
docs/research/   research notes, outside version control
```

The tool organisation follows current conventions among image editors and the public
architecture of
[PhotoCraft](https://github.com/storytold/photocraft/blob/main/docs/architecture.md). The
themes start from the tonal hierarchy of
[VS Code](https://code.visualstudio.com/api/references/theme-color) as a reference, with their
own design and implementation; the icons are [Lucide](https://lucide.dev) (ISC) with
additional icons on the same grid. The research notes live in `docs/research/`, outside
version control, and record the functional sources and the reach of the static evidence.

## Licence

OpenPix Studio is free and open source software under the [MIT Licence](LICENSE). The
interface uses Qt 6 through PySide6 under the LGPLv3, linked dynamically and replaceable;
the C libraries and the icons keep their own licences.

[C dependencies and icons](third_party/README.md) ·
[Qt/Python notices](docs/qt-notices/README.md)
