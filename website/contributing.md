---
description: >-
  Contribute to OpenPix Studio: the repository layout, the boundaries between the C11 engine and the Qt 6 interface, and how to build, test and document it.
---

# Contributing

## Repository layout

```text
src/             C engine, I/O, editor operations and the ABI
ui/              the Qt package: components/, dialogs/, features/ and coordination
assets/          the OpenPix Studio brand, source vector icons and the README images
tests/           native tests and Qt integration tests
tools/           prepare, build, run, package and asset generation
cmake/           build functions
specs/           functional contracts and the roadmap (Portuguese)
docs/            architecture, platforms and dependency notices
website/         the pages of this site
```

## Modular architecture

OpenPix Studio is a modular monolith: a module only depends on the ones below it, and
`tools/check_architecture.py` fails if an include or an import climbs a level.

```text
C:       core <- io <- editor <- bridge
Python:  paths, themes <- brand, style, native, translations <- components
         <- dialogs <- features <- window <- main, installer
```

Pixel processing, composition, painting, transforms and history live in **C**. Qt provides the
widgets, the canvas and native font rendering. Only `ui/native.py` loads the library and knows
the `qx_*` ABI; the bridge validates every input (indices, non-finite numbers, paths) and
always returns valid JSON. Qt is the only frontend.

Details are in `docs/architecture.md`, and what changes from one system to the next —
window, package and what was verified where — is in `docs/platforms.md`.

## Build and test

One command checks everything, the same on all three systems:

=== "Windows"

    ```powershell
    powershell -ExecutionPolicy Bypass -File tools/check.ps1
    ```

=== "Linux and macOS"

    ```sh
    tools/openpixstudio.sh check
    ```

It covers the module boundaries, a build with warnings as errors, the native tests in Release
and in Debug (which checks the history invariants) and the interface tests.

To run the parts separately, load the generated paths first:

=== "Windows"

    ```powershell
    . .\tools\workspace-paths.ps1
    ```

=== "Linux and macOS"

    ```sh
    . tools/workspace-paths.sh
    ```

```powershell
ctest --test-dir $OpenPixStudioBuildDir --output-on-failure
```

```powershell
& $OpenPixStudioPython -B -m unittest discover -s tests -p "test_*.py"
```

A change should verify the cases it affects: pixels, transparency, selection, locking,
undo/redo, and failures that leave no partial edit. Visual changes should be checked in both
themes, in small windows, in dialogs and at other DPI settings — a geometry test is not a
substitute for looking at the image.

## This site

The pages live in `website/` as Markdown: `install.md` is English (the default),
`install.pt.md` Portuguese and `install.es.md` Spanish. Build or preview them with the
conductor:

```sh
python tools/openpixstudio.py docs --serve
```

The build happens outside the source tree, like every other generated file. Pushing to `main`
runs `.github/workflows/docs.yml`, which builds the same way and publishes to GitHub Pages —
so updating the documentation in a commit updates the site.

Keep the pages here in all three languages, and keep English as the source: write it there
first, then carry the change into `*.pt.md` and `*.es.md`.

## Credits

The tool organisation follows current conventions among image editors and the public
architecture of
[PhotoCraft](https://github.com/storytold/photocraft/blob/main/docs/architecture.md). The
themes start from the tonal hierarchy of
[VS Code](https://code.visualstudio.com/api/references/theme-color) as a reference, with their
own design and implementation; the icons are [Lucide](https://lucide.dev) (ISC) with
additional icons drawn on the same grid.

## Licence { #licence }

OpenPix Studio is free and open source software under the [MIT Licence](https://github.com/AlefRP/open-pix-studio/blob/main/LICENSE).
You may use, change and redistribute it, including commercially, as long as the copyright
notice travels with it.

### Third-party notices { #third-party-notices }

The interface uses **Qt 6** through PySide6 under the **LGPLv3**: it is linked dynamically
and you can replace it. The C libraries vendored in `third_party` and the icons keep their
own licences, listed in
[third_party/README.md](https://github.com/AlefRP/open-pix-studio/blob/main/third_party/README.md) and
[docs/qt-notices](https://github.com/AlefRP/open-pix-studio/blob/main/docs/qt-notices/README.md).
