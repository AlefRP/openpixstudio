# OpenPix Studio — the brand and the removal of the old frontend

Review of 13/11/2026. The display name is OpenPix Studio. On 16/11/2026 the code adopted `openpixstudio`
as well (it was `photox`); `.phx` and the PhotoX/Studio QSettings keys are still read so that
older setups migrate.

## Changes

- The red alpha redrawn in SVG from the reference provided, with a transparent background and
  centre; a 16–32 px variant and the PNG/ICO files generated outside the tree.
- Control selection in translucent red in both themes, kept on hover.
- Qt as the only frontend; `src/gui`, `src/app`, `src/platform`, GLFW, Nuklear, the C atlas,
  its generator and the SVG copies used only by it were removed.
- The INI serialiser that only the old application used was removed; QSettings stays.
- `px_adjust.c` and `px_filter.c` were removed: they no longer belonged to the CMake build,
  used the old effect structure and had been replaced by `src/core/fx`.
- Functions with no consumers and the cursor/grouping metadata exclusive to the old frontend
  were removed. Tool and command IDs and the qx ABI version 2 were kept.
- The `[` and `]` shortcuts were moved into the keyboard path Qt uses before the old character
  callback was removed; a test covers size, modal locking and history.
- `ui` became a package with qualified imports; canvas, colours, curves and controls in
  `components`, dialogs in `dialogs`, flows in `features`.
- Thumbnails use the buffer copy centralised in `ui/native.py`.

## Evidence

- CMake, imports, symbol references and consumers were checked before each removal. The 61 C
  files left in `src` all belong to the build.
- A Release build with OPENPIXSTUDIO_WERROR=ON; six CTest suites passed.
- Ten Qt/native integration tests passed: painting, undo/redo, layers, UTF-8 projects,
  effects, masks, selection, text, layout and brush shortcuts.
- Ruff F with no errors. Qt callbacks and the arguments they receive from signals were not
  removed merely for looking unused to static analysis.
- Screenshots of the Qt widgets in the graphite and white themes, at 640×480, 800×500 and
  1440×900, at 100%, 150% and 200% scale: the start screen, a document, document creation and
  curves.
- A real click through QTest confirmed the tool switch, the layer lock and the red of the
  selection under hover. The logo's alpha channel was checked at 16, 20, 24, 32, 64 and
  128 px.
- The OpenPixStudio.exe package was generated and started outside the project folder, exiting 0;
  the module launcher also produced its screenshot successfully.

Screenshots, the package and the backups live in the external area resolved by
`tools/workspace-paths.ps1`: `artifacts/visual-review`, `desktop/OpenPixStudio`,
`artifacts/before-open-pix-studio` and `artifacts/retired-legacy`. The modules that were taken out
are archived outside the source tree. `knowledge-base` was not touched.

The visual check used Qt's offscreen backend on Windows; it is not a universal validation
across monitors or operating systems. The reference analysis does not promise to find every
possible piece of dead code. The current map is in [architecture.md](architecture.md).
