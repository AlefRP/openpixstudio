# Install

Alpha Pix runs on **Windows**, **Linux** and **macOS**. The logic to prepare, build, run and
package is the same on all three (`tools/alphapix.py`); each system only has the wrapper that
finds Python and forwards the arguments.

## Packages

Each system gets its own format:

| System | What you get |
| --- | --- |
| Windows | `AlphaPix.exe` plus an `_internal` folder (Python and Qt), and a `.zip`. There is also an installer: `AlphaPix-Setup-<version>.exe` |
| Linux | The same folder with `alphapix.desktop`, an icon and `instalar.sh`, packed as `.tar.gz` |
| macOS | `AlphaPix.app` inside a `.dmg` with a shortcut to `/Applications` |

The executable has to stay next to its `_internal` folder.

### The Windows installer

The installer writes to `C:\Program Files\Alpha Pix` for every user (it asks for
administrator rights) or to `%LOCALAPPDATA%\Programs\Alpha Pix` for you alone (no
administrator). It creates shortcuts, associates `.apx` and shows up under *Installed apps*.
Opened again, it offers **Update** or **Uninstall**. It also accepts `--silent`,
`--target <folder>` and `--all-users`.

On Linux and macOS there is no wizard: installing is the native package (`instalar.sh` copies
to `~/.local`; the `.app` goes to `/Applications`).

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
    .\alpha-pix.cmd
    ```

=== "Linux and macOS"

    ```sh
    tools/alphapix.sh setup
    ```

    ```sh
    ./alpha-pix.sh
    ```

`alpha-pix.cmd` and `./alpha-pix.sh` are the development launcher: they rebuild the engine and
run from the sources, so you never open a stale package after a code change. Every script in
the repository root comes in a pair — `alpha-pix-cli.cmd` and `./alpha-pix-cli.sh` for the
command line, `build-installer.cmd` and `./build-package.sh` for what you install. General
commands go through the conductor: `tools/alphapix.ps1 <command>` on Windows,
`tools/alphapix.sh <command>` elsewhere; `--help` lists them all.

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
`dist\AlphaPix-Setup-<version>.exe`.

!!! note "Where generated files go"

    Builds, the Python environment, packages, rasterised icons and screenshots are created
    under `%LOCALAPPDATA%/AlphaPix/workspaces/<project-id>` on Windows,
    `~/Library/Caches/AlphaPix/...` on macOS and `$XDG_CACHE_HOME/AlphaPix/...` on Linux —
    always **outside the source tree**. The only exception is the final installer, in
    `dist/`. `ALPHAPIX_WORK_DIR` picks another external area.
