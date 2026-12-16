# Windows, Linux and macOS

OpenPix Studio is a desktop application for all three systems. The C11 engine has always been
portable (only `src/io/px_file.c` and `src/bridge/bridge_gpu.c` have per-system branches); what
differed from one to the next was the shell: scripts, window and package. This document
gathers what each system does, why, and **what was verified where**.

## One conductor, thin wrappers

All the logic to prepare, build, run, check and package lives in
[`tools/openpixstudio.py`](../tools/openpixstudio.py), which runs on the system Python and depends on
nothing (it is the one that creates the virtual environment). Each system's scripts only find
Python and forward the arguments:

| System | Entry points | Wrappers |
| --- | --- | --- |
| Windows | `open-pix-studio.cmd`, `open-pix-studio-cli.cmd`, `build-installer.cmd` | `tools/openpixstudio.ps1` and the `tools/*-ui.ps1` |
| Linux and macOS | `./open-pix-studio.sh`, `./open-pix-studio-cli.sh`, `./build-package.sh` | `tools/openpixstudio.sh` |

In the root, every task has the same pair on both sides — open, command line and build the
package — and all of them call the conductor. The general commands (`setup`, `check`, `bench`,
`paths`) go through `tools/openpixstudio.ps1 <command>` or `tools/openpixstudio.sh <command>`, with no
script of their own in the root. The counterpart of `build-installer.cmd` is
`build-package.sh`: on Windows it produces an installation wizard, elsewhere the native
package, which is how software is installed there.

`tests/test_tooling.py` rejects a wrapper that carries real logic (`cmake`, `ctest`,
`pip install`, PyInstaller) and checks that the conductor and `ui/paths.py` resolve the **same**
external area — a build in one place and the library looked for in another would be a silent
failure.

### Commands

| What | Windows | Linux and macOS |
| --- | --- | --- |
| Prepare | `powershell -ExecutionPolicy Bypass -File tools/setup-ui.ps1` | `tools/openpixstudio.sh setup` |
| Run | `.\open-pix-studio.cmd` | `./open-pix-studio.sh` |
| Command line | `open-pix-studio-cli.cmd --help` | `./open-pix-studio-cli.sh --help` |
| Check everything | `powershell -ExecutionPolicy Bypass -File tools/check.ps1` | `tools/openpixstudio.sh check` |
| Package | `powershell -ExecutionPolicy Bypass -File tools/package-ui.ps1` | `./build-package.sh` |
| Benchmark | `powershell -ExecutionPolicy Bypass -File tools/bench.ps1` | `tools/openpixstudio.sh bench` |
| Installer | `.\build-installer.cmd` | — (the native package is the installation) |
| Generated paths | `. .\tools\workspace-paths.ps1` | `. tools/workspace-paths.sh` |
| Documentation site | `python tools/openpixstudio.py docs` | `tools/openpixstudio.sh docs` |

`python tools/openpixstudio.py --help` lists everything; both sides call the same program.

## The external area

Builds, the Python environment, packages, icons and screenshots live **outside the source
tree**, in one folder per project (`ui/paths.py` and the conductor compute the same key):

| System | Base |
| --- | --- |
| Windows | `%LOCALAPPDATA%/OpenPixStudio/workspaces/<key>` |
| macOS | `~/Library/Caches/OpenPixStudio/workspaces/<key>` |
| Linux | `$XDG_CACHE_HOME` (or `~/.cache`) `/OpenPixStudio/workspaces/<key>` |

`OPENPIXSTUDIO_WORK_DIR` changes the folder. Crash logs and the automation control file follow each
system's own convention (`ui/paths.py`).

## Building the engine

Ninja on every system: it is a single-configuration generator, and the library comes out at
`build/src/bridge/openpixstudio_native.{dll,so,dylib}`, which is where `ui/paths.py` looks for it.
Without Ninja the conductor falls back to the default generator on Linux and macOS (Make, also
single-configuration); on Windows it stops and asks for Ninja, because the Visual Studio
generator would change that path.

- **OpenMP.** MinGW links `libgomp` by name; GCC and Clang on Linux use `FindOpenMP`.
  AppleClang does not ship OpenMP: CMake looks for Homebrew's `libomp`
  (`brew install libomp`) and, without it, the engine runs on a single thread — correct, just
  slower.
- **macOS.** `CMAKE_OSX_DEPLOYMENT_TARGET` starts at 11.0, the same floor as the `Info.plist`.
- **GPU.** `src/bridge/bridge_gpu.c` loads OpenCL at run time and today has only the Windows
  branch; on the other systems the hook returns `false` and the CPU does everything (identical
  result, no acceleration). See "What is missing".

## The window

| System | Frame | Menus | Window buttons |
| --- | --- | --- | --- |
| Windows | frameless; the integrated bar takes its place | in the integrated bar | drawn by us (`CaptionButton`) |
| Linux | frameless; the same bar | in the integrated bar | drawn by us |
| macOS | **native frame** | the system's global menu bar | the system's traffic lights |

The macOS decision is deliberate. There the controls sit on the left, drawn by the system, and
the menus belong to the global bar — an integrated bar would have to give up the space for the
traffic lights and would still leave the menu bar empty. `ui/window.py`
(`_install_title_bar`) chooses by `sys.platform`: off macOS the window gets
`FramelessWindowHint`, the `TitleBar` and the `FramelessResizer`; on macOS none of that is
created and the `QMenuBar` goes to `setMenuBar`, where Qt hands it to the system bar.

Moving and resizing use `QWindow.startSystemMove`/`startSystemResize`, so snapping, animation
and the compositor's behaviour are the system's own — on Linux that holds under both X11 and
Wayland. The finishing touches that go through the Windows API (rounded corners, the border
colour and the title bar colour of dialogs, in `ui/components/title_bar.py`) return `False`
off Windows and disappear with no side effect.

The base font changes too: Segoe UI 9 on Windows, the system font at 13 on macOS, and on Linux
whatever fontconfig chooses — pinning a family there would override the user's theme.

## Packages

`package` produces, in the external area, the native package of the system it runs on:

| System | Output |
| --- | --- |
| Windows | `desktop/OpenPixStudio/` (`OpenPixStudio.exe` + `openpixstudio-cli.exe` + `_internal`) and `artifacts/OpenPixStudio-<version>-windows-<arch>.zip` |
| Linux | `desktop/OpenPixStudio/` with `openpixstudio.desktop`, an icon and `instalar.sh`, and `artifacts/OpenPixStudio-<version>-linux-<arch>.tar.gz` |
| macOS | `desktop/OpenPixStudio.app` and `artifacts/OpenPixStudio-<version>-macos-<arch>.dmg` (with a shortcut to `/Applications`) |

The `.app` carries an `Info.plist` with the display name, the version, Retina support and the
file types it opens (`.opx`/`.phx` as the owner, images as an alternative). Linux's
`instalar.sh` copies to `~/.local` and registers the shortcut — no root, nothing outside the
user's folder.

The **installation wizard is still Windows only**: `ui/installer/` touches the registry, the
Start menu and the `.opx` association, which have no equivalent on the other systems. Linux and
macOS use their own native package, which is how software is installed there.

`tools/gen_app_icon.py` rasterises the vector brand into `.ico` (Windows), `.icns` (macOS,
written here, with no need for Apple's tools) and PNG (Linux and previews).

## Continuous integration

[`.github/workflows/ci.yml`](../.github/workflows/ci.yml) runs `check` and `package` on a
`windows-latest` / `ubuntu-latest` / `macos-latest` matrix and publishes the three packages as
artefacts. [`.github/workflows/docs.yml`](../.github/workflows/docs.yml) builds the
documentation site and publishes it to GitHub Pages.

## What was verified, and where

Honesty before promises: the development machine is Windows.

| | Windows | Linux | macOS |
| --- | --- | --- | --- |
| Engine build (warnings as errors) | yes, MinGW | yes, GCC 13.3 (Ubuntu 24.04) | not verified |
| 26 native tests (Release and Debug) | yes | yes | not verified |
| 206 Qt and Python/C boundary tests | yes | yes | not verified |
| Package | yes | yes (`.tar.gz`, 65 MB) | not verified |
| The packaged application opening and editing | yes | yes (the window and `openpixstudio-cli` editing and exporting) | not verified |

Linux was verified on Ubuntu 24.04 (WSL 2), with the window opened through the `xcb` plugin.
**Nothing on macOS has been run**: what exists is the build, window and package path written
for it, and the CI matrix that covers it. Until the repository has a remote on GitHub, CI does
not run, and the macOS column stays without evidence.

## What is missing

- Actually running CI (it needs a remote) and checking the macOS column.
- Pure Wayland: the check was on X11 (`xcb`). The path is the same, the compositor is not.
- OpenCL on Linux and macOS: `bridge_gpu.c` has only the Windows branch
  (`LoadLibraryA`/`GetProcAddress`/`SRWLOCK`); the POSIX equivalent is `dlopen`/`dlsym` and a
  mutex, with the same structure.
- Signing and notarising the `.app`, and an AppImage or a `.deb`/`.rpm` package if OpenPix Studio is
  distributed through each system's stores.
