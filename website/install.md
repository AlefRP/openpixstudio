---
description: >-
  Download OpenPix Studio for Windows, macOS or Linux: the installation wizard, the disk image, the native package, and how to build it from source.
---

# Install

OpenPix Studio runs on **Windows**, **Linux** and **macOS**. The logic to prepare, build, run and
package is the same on all three (`tools/openpixstudio.py`); each system only has the wrapper that
finds Python and forwards the arguments.

## Download

The latest release is on GitHub. Pick the build for your system:

<div class="op-install-downloads">
  <a class="op-install-download" data-release-download="windows" href="https://github.com/AlefRP/openpixstudio/releases/latest">
    <span class="op-install-download__badge">Recommended for you</span>
    <span class="op-install-download__os">Windows</span>
    <span class="op-install-download__file">Installer · .exe</span>
  </a>
  <a class="op-install-download" data-release-download="macos" href="https://github.com/AlefRP/openpixstudio/releases/latest">
    <span class="op-install-download__badge">Recommended for you</span>
    <span class="op-install-download__os">macOS</span>
    <span class="op-install-download__file">Disk image · .dmg</span>
  </a>
  <a class="op-install-download" data-release-download="linux" href="https://github.com/AlefRP/openpixstudio/releases/latest">
    <span class="op-install-download__badge">Recommended for you</span>
    <span class="op-install-download__os">Linux</span>
    <span class="op-install-download__file">Package · .tar.gz</span>
  </a>
</div>

The buttons take you straight to the matching file in the latest release. If no release is
available yet, they open the GitHub releases page. The [packages section](#packages) below
explains what each file contains.

## Packages

Every system gets its own format, built from the same sources.

!!! warning "Keep the executable next to its `_internal` folder"

    That folder holds Python and Qt. Move one without the other and the application will not
    start.

| System | What you get | File |
| --- | --- | --- |
| Windows | Installation wizard | `OpenPixStudio-Setup-<version>.exe` |
| Windows | `OpenPixStudio.exe` and `_internal`, portable | `.zip` |
| macOS | The application in a disk image | `.dmg` |
| Linux | Executable, `_internal` and an install script | `.tar.gz` |

### Windows { #windows }

The installer writes to `C:\Program Files\OpenPix Studio` for every user (it asks for
administrator rights) or to `%LOCALAPPDATA%\Programs\OpenPix Studio` for you alone (no
administrator). It creates shortcuts, associates `.opx` and shows up under *Installed apps*.
Opened again, it offers **Update** or **Uninstall**. It also accepts `--silent`,
`--target <folder>` and `--all-users`.

### macOS { #macos }

`OpenPixStudio.app` inside a `.dmg` with a shortcut to `/Applications`. There is no wizard:
dragging the application to Applications is the installation.

### Linux { #linux }

The same folder with `openpixstudio.desktop`, an icon and `instalar.sh`, packed as `.tar.gz`.
There is no wizard either: `instalar.sh` copies everything to `~/.local`.

## From source

You need **Python 3.10–3.15**, **CMake 3.20+**, **Ninja** and a **C11** compiler (MinGW-w64 or
MSVC on Windows, GCC or Clang on Linux, Xcode's Clang on macOS — with `brew install libomp`
for OpenMP). The Python and Qt versions are pinned in `ui/requirements*.txt`; the C libraries
are vendored in `third_party`.

=== "Windows"

    ```powershell
    powershell -ExecutionPolicy Bypass -File tools/setup-ui.ps1
    ```

    ```powershell
    .\open-pix-studio.cmd
    ```

=== "Linux and macOS"

    ```sh
    tools/openpixstudio.sh setup
    ```

    ```sh
    ./open-pix-studio.sh
    ```

`open-pix-studio.cmd` and `./open-pix-studio.sh` are the development launcher: they rebuild the engine and
run from the sources, so you never open a stale package after a code change. Every script in
the repository root comes in a pair — `open-pix-studio-cli.cmd` and `./open-pix-studio-cli.sh` for the
command line, `build-installer.cmd` and `./build-package.sh` for what you install. General
commands go through the conductor: `tools/openpixstudio.ps1 <command>` on Windows,
`tools/openpixstudio.sh <command>` elsewhere; `--help` lists them all.

### Build the packages yourself

=== "Windows"

    ```powershell
    powershell -ExecutionPolicy Bypass -File tools/package-ui.ps1
    ```

=== "Linux and macOS"

    ```sh
    ./build-package.sh
    ```

The Windows installer is built with `.\build-installer.cmd`, which writes
`dist\OpenPixStudio-Setup-<version>.exe`.

!!! note "Where generated files go"

    Builds, the Python environment, packages, rasterised icons and screenshots are created
    under `%LOCALAPPDATA%/OpenPixStudio/workspaces/<project-id>` on Windows,
    `~/Library/Caches/OpenPixStudio/...` on macOS and `$XDG_CACHE_HOME/OpenPixStudio/...` on Linux —
    always **outside the source tree**. The only exception is the final installer, in
    `dist/`. `OPENPIXSTUDIO_WORK_DIR` picks another external area.
