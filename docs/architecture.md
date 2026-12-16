# OpenPix Studio architecture

The main interface is Qt Widgets, organised as Python components. The pixel engine, the
painting tools, composition, transforms and history stay in C11. Qt also provides the native
font renderer used to insert text. Python coordinates events and data; it does not walk pixels
to implement effects.

## Dependencies

The arrows below mean "depends on":

```text
ui/window -> ui/features + ui/components
ui/features + ui/components/canvas -> ui/native -> bridge -> editor -> io -> core

```

The Qt components receive snapshots and emit signals; `Window` connects those intents to the
operations. The core never imports Qt, GLFW or Python.

It is a modular monolith: one process, one build, modules with verified boundaries.
`tools/check_architecture.py` (covered by `tests/test_architecture.py`) rejects any include or
import that climbs a level:

```text
C       core  <-  io  <-  editor  <-  bridge
Python  paths, themes  <-  brand, style, native, translations  <-  components  <-  dialogs
        <-  features  <-  window  <-  main
        (installer: a separate program at main's level; it uses the brand, the style and the
         title bar, never the editor window or the engine)
```

Modules at the same level may use each other; a new module in `ui/` has to declare its level in
`UI_LEVELS`. Only `ui/native.py` loads the library and uses `qx_*` symbols.

| Module | Responsibility and contract |
| --- | --- |
| `src/core` | Rasters, masks, composition, blending, painting and geometry. No UI and no application event history. |
| `src/io` | Reading and writing images and `.opx`; UTF-8 paths. |
| `src/editor` | Sessions, tools and operations with validation and history. |
| `src/bridge` | The opaque C bridge, metadata and presentation buffers. |
| `src/core/px_gpu.*` | Optional acceleration hooks for effects and flat composition; the core knows nothing about OpenCL or Qt. |
| `src/bridge/bridge_gpu.c` | An OpenCL 1.2 accelerator loaded at run time (Gaussian/box blurs and flat composition of 27 modes on the GPU, a buffer cache with a VRAM budget, a CPU fallback), registered by `bridge.c`. |
| `src/editor/editor_settings.c` | The table of tool and preference options: name, type, range and field; `qx_setting`, the state and the catalogue all read from here. |
| `ui/native.py` | The ABI type declarations, the calls and the buffer lifetimes. |
| `ui/window.py` | The coordinator of sessions, desktop dialogs and the life cycle. |
| `ui/components/actions.py` | The shared registry of actions, shortcuts and enablement; extension by stable key for desktop actions. |
| `ui/components/workspace.py` | Document tabs and the start screen (Start, Recent, Quick sizes, Shortcuts). |
| `ui/components/toolbox.py` | The toolbox in groups with a submenu (the little arrow), foreground/background colours; one or two columns. |
| `ui/components/command_palette.py` | The command palette: search without accents over the menu actions; the `command_palette.py` feature wires it to the title bar and to Ctrl+Shift+P. |
| `ui/components/tool_options.py` | The contextual parameters of each tool; type and range come from the engine's catalogue. |
| `ui/components/studio.py` | Colours, layers and history, emitting editing intents. |
| `ui/components/status.py` | Document information and engine messages. |
| `ui/dialogs` | Document and effect dialogs with confirm/cancel. |
| `ui/dialogs/document.py` | New document: categories and presets, px/cm/mm/in units through the resolution, orientation and background; it only returns the choice (`spec()`), and the coordinator calls `qx_new_document`. |
| `ui/dialogs/export.py` | Export: preview, PNG/JPG/TIFF/BMP/TGA, quality, transparency, size with resampling and an estimated size (`qx_export_estimate`, ~256 thousand px extrapolated by area). |
| `ui/dialogs/effects.py` | A single effect dialog driven by the catalogue; Curves with presets, channels, Auto, Input/Output and Preview (`qx_effect_preview`); the preview in 30 ms slices (`qx_effect_step`). |
| `ui/dialogs/preferences.py`, `ui/features/preferences.py` | Preferences (Ctrl+K): dark/light/system theme, accent colour (`themes.use_accent`), snapping, JPEG quality and recents, stored in QSettings. |
| `src/io/px_image.c` | `PxExportOptions`: encodes in memory (`px_image_encode`), writes atomically and estimates the size; `px_tiff_encode` feeds the TIFF path. |
| `ui/features` | Desktop flows for text and transforms, without duplicating the native algorithm. |
| `ui/components/canvas.py`, `ui/components/canvas_gl.py` | The canvas with QPainter/QImage, rulers and overlays; the QOpenGLWidget variant uses the GPU when there is a context and falls back to the software QWidget (`OPENPIXSTUDIO_CANVAS=software` turns it off); images over 4096 px on a side are drawn in 4096 px tiles on the GPU; input and canvas coordinates. |
| `ui/themes.py`, `ui/style.py` | Graphite/white tokens and their consistent application to widgets and the canvas. |
| `ui/paths.py`, `tools/workspace-paths.ps1` | Consistent resolution of the external work area. |
| `ui/translations.py` | The pt-BR translation of Qt's own strings (standard buttons, file and colour dialogs). |
| `ui/installer` | The installer and uninstaller (all users or just you): `system.py` (files, shortcuts, registry, elevation) and `wizard.py` (a window in the application's style). |
| `tools/check.ps1` | The complete check: boundaries, a build with `-Werror`, native and Qt tests. |

## A single frontend

Qt is OpenPix Studio's frontend. The old C application, its widgets, its platform layer,
GLFW/Nuklear and the atlas generator were removed; none of them was loaded by Qt.
`src/editor` keeps the shared operations and tools, consumed through the ABI. Desktop
persistence uses QSettings; the INI serialiser that only the old frontend used was removed.
Command IDs and the ABI were preserved. With the rename to OpenPix Studio the project moved to
`.opx` (`APX1`), still reading `.phx`/`PHX1`, and the preferences moved to `OpenPixStudio/OpenPixStudio`,
copied once from the old `PhotoX/Studio` key.

`ui` is a Python package, started with `python -m ui`. Imports use `ui.*`, without injecting
generic modules into the application's path. The organisation:

- `ui/main.py` initialises Qt, the engine and the arguments; `ui/window.py` coordinates the
  flows.
- `ui/components` holds widgets, the canvas, colours, curves and parameter controls.
- `ui/dialogs` holds creation/resizing and effect confirm/cancel.
- `ui/features` registers desktop flows such as text and layer operations.
- `ui/native.py` concentrates the ABI and the buffer copies; `ui/paths.py` resolves resources.
- `ui/brand.py`, `ui/themes.py` and `ui/style.py` define the identity and the appearance.

## State, buffers and history

- RGBA8, non-premultiplied alpha, top-left origin. The transform's interpolation premultiplies
  temporarily to avoid halos in transparency.
- Rasters and masks are reference counted; snapshots share data until an edit asks for an
  exclusive copy. Shape paths, text data and smart objects (the source plus the corners) are
  immutable and shared as well; whoever changes the layer's geometry swaps the reference
  (`px_doc_*` carries the path and the corners along).
- The UI thread owns the editor. The counters are not atomic; OpenMP tasks process independent
  pixels without changing references or widgets.
- Operations validate dimensions, arguments, offsets and state before publishing the change. A
  failed transform or insert leaves no partial change.
- A stamp gesture or a confirmed transform enters the history once. An identity must not create
  a state with no change. Cancelling a preview restores the origin, not a sequence of resampled
  results.
- `Session.version` invalidates the presented image; `Session.dirty` limits recomposition in C.
  Whoever changes pixels says where (`session_invalidate`) or invalidates everything; an empty
  area means nothing visible changed. The selection cache uses the session and the history
  serial.
- The composition, thumbnail and outline pointers belong to the engine. The UI copies temporary
  buffers before any other call that might reuse them. The canvas keeps its own copy and asks
  `qx_pixels_since`: each recomposition is a numbered frame with the area that was redone, and
  it copies only the union of the areas since the last frame it copied (everything if it is
  another document, another size or a frame too far back).
- Composition with structure (`src/core/px_composite.c`): when the halo is local, it composes
  in 512 × 512 px tiles (each tile reads its own area plus the halo); the result matches the
  full composition and the temporary memory stays bounded. Non-local adjustments keep the whole
  document. Flat documents go line by line, with a per-line accumulator.
- Flat composition on the GPU (`src/bridge/bridge_gpu.c`): regions of at least 2,000,000 px in
  documents with no structure use OpenCL (all 27 modes, masks, Dissolve and offsets; parity
  within 1 level of the CPU); outside that, or with no GPU, the CPU.
- Effect preview (`src/editor/preview.c`): effects with a finite reach (`px_effect_reach` >= 0)
  recompute only layer ∩ selection, in 512 px tiles read with the reach as slack. With
  `qx_effect_step(ms)` each change computes up to that much time, the tiles in view first, and
  the UI asks for the rest between events; confirming finishes everything. Each tile reads only
  the original, so the result depends on neither the view nor the timing (all at once or in
  slices, byte for byte the same); compared with a single pass over the whole layer it differs
  by up to 2 levels in semi-transparent pixels of blurs (rounding of the running sum).
  Non-local effects stay on the whole layer.
- Transform preview (`EditPreviewFrame`, `src/editor/edit_transform.c`): the bridge keeps the
  frame between images; the first composes the whole document, the following ones only the
  union of where the frame differed from the document with where it now differs (the layer's
  rectangle ∪ the destination, plus the halo). `qx_transform_preview_area` says what was
  redone, and `ui/features/transform.py` copies only that. Changing the document or the layer,
  or the geometry becoming invalid, restarts the frame.

## Extending features

A new operation starts in the module that knows its data. The algorithm belongs to the core;
validating the open state and the history belong to the editor. A small ABI function hands that
behaviour to the UI. The C signature and the `ctypes` one change together.

Gesture tools implement `ToolOps`; the clone stamp reuses the brush engine's spacing and
coverage. Desktop actions register a menu, a shortcut, a callback and a predicate with
`Window.add_action`, without adding another branch to the dispatcher. Existing tool and command
numbers must not change silently.

Adjustments and filters are registered in the core (`src/core/fx/`, `PxEffectInfo`): each one
describes its parameters, and the interface builds menus and dialogs from the catalogue
(`qx_catalog`). Adding a filter does not require touching Qt.

Tool options follow the same path: `src/editor/editor_settings.c` describes each one (name,
type, range and the field the value lives in). `qx_setting` writes through that table, the JSON
state reads through it and `qx_catalog` publishes it under `settings`; the options bar reads
the type and range from the catalogue and decides only the label, the scale, the order and
which tools show what. The ones that depend on the active tool (tolerance, contiguous, all
layers, fill opacity and sampling) still share the values of the wand, the bucket and the
colour picker.

Text is drawn by Qt; the engine keeps the pixels and the source JSON on the layer
(`PxLayer.source`), which allows reopening and editing it. Generated layers refuse painting and
effects until they are rasterised. Layer masks (`PxLayer.mask`) follow the raster through every
geometric operation. Both persist in `.opx` version 2
([contract 15](../specs/15-mascara-texto-e-efeitos.md)).

Groups and adjustment layers belong to the model (`PxLayer.kind`, `parent_id`, `adjustment`)
and to the compositor; `px_doc_validate_structure` rejects cycles, parents that are not groups
and repeated identifiers. They persist in `.opx` version 3
([contract 09](../specs/09-formatos-de-arquivo.md)). In a document with structure the dirty
area grows by the composition's halo (`px_composite_halo`: the sum of the reaches of the
spatial adjustments and the styles), the same slack that region-based composition reads; with a
non-local adjustment (equalise, vignette, offsets) the whole document is recomposed.

## Colour depth (decision of 17/11/2026)

The engine may come to have 16 bits per channel. Up to batch 6 the pixels stay non-premultiplied
RGBA8, but every new parameter that describes a colour or a measurement is a `float` 0..1 in the
engine and `f32` in the file (fill specifications, guide positions), so that no new format
version is needed when the rasters gain depth. New code that walks pixels should concentrate
the 8-bit ↔ float conversion in `px_unit`/`px_byte`, where the change of depth will happen.
Selections and masks stay 8-bit under this decision.

## Batch 2: clipping, fills, guides, channels and four corners

- Core: `PxLayer.clipped` and `px_doc_clip_base` (clipping), `PxLayerKind` `PX_LAYER_FILL` with
  `PxFillSpec` (`px_fill.h`), guides and channels in `PxDocument`, a homography in
  `px_transform.c` (`px_raster_warp`/`px_mask_warp`) and strokes on a mask through the same
  brush engine (`px_stroke_begin_mask`).
- Editor: `edit_compose.*` (clipping, fills), `edit_document.*` (guides, channels, quick mask,
  brush target), `edit_transform.*` (four corners, transform selection), snapping in
  `tool_snap_delta` (the tool registry). The session keeps `quick_mask` and `paint_target`,
  which do not enter the history.
- Bridge: `bridge_document.c` (ABI 4). The quick mask's ink is applied in `qx_pixels`, only to
  the presented image.
- Interface: `ui/features/layers_compose.py`, `guides.py` (gestures on the rulers through the
  canvas, which now accepts extra interactions in `Canvas.interactions`), `channels.py`,
  `file_extras.py` and the modes in `transform.py`.

## Batch 3: tip, pressure and retouching

- Core: the brush engine (`px_paint`) gained an elliptical tip, pressure interpolated per dab,
  smoothing (`px_stroke_set_lag`/`px_stroke_catch_up`) and the retouching modes (dodge, burn,
  sponge, blur, sharpen, smudge and the healing mark). `px_heal` does the recomposition with
  harmonic borders, the automatic search for a sample and the correction of the selection. No
  new parallel rasters: each stroke still has one retained base and one exclusive copy of the
  layer.
- Editor: `tool_paint.c` (retouching, with a no-op that returns the layer untouched),
  `tool_heal.c` (spots and the healing brush, with the source as in the clone stamp),
  `tool_patch.c` (patch). `Editor.pointer_pressure` follows every pointer event.
- Bridge: ABI 6 with `qx_pointer_pressure`; tip and retouching options in `qx_setting` and in
  the state. Interface: the options bar with the **Tip** popup panel and tablet pressure on the
  canvas ([contract 18](../specs/18-pincel-e-retoque.md)).

## Batch 3b: brushes, smart selection, libraries and supporting files

- Core: new modes of the same `px_paint` (history, background eraser, colour replacement,
  pattern, symmetry and the sampled tip `PxBrush.tip`), `px_livewire` (edges and a minimum-cost
  path), `px_redeye`, `px_select_grow_seeds` (quick selection), `px_erase_mask` (magic eraser)
  and `PxGradient`/`PxFillSpec.pattern` in `px_fill`. The fill specification retains the
  pattern (`px_fill_spec_copy`/`clear`): the layer stays valid if the library changes.
- IO: `px_library` (PNGs of tips and patterns), `px_swatch` (`.aco`/`.ase`) and `.opx`
  version 5.
- Editor: the `tool_{magnetic_lasso,quick_select,red_eye,magic_eraser}.c` tools in the
  registry, an optional `hover` hook in `ToolOps` (the lasso's live path), tip and pattern
  libraries in `Editor` (`editor_library.c`), the history brush's source by state serial
  (`Session.history_source`) and silent copies for recovery (`editor_save_recovery`).
- Bridge: ABI 7 (`bridge_library.c`, `qx_gradient_stops`, `qx_fill_pattern`, 95 floats in
  `qx_fill_layer`, `qx_swatches_*`, `qx_save_recovery`/`qx_open_recovery`).
- Interface: `ui/components/gradient_editor.py` (it only edits the list of stops),
  `ui/dialogs/gradient.py`, and the `ui/features/{libraries,gradients,brush_presets,
  swatch_files,recovery}.py` flows. The user's files live in the data folder (`biblioteca/`,
  `recuperacao/`); windows with no restoration (tests, screenshots) neither read nor write
  anything ([contract 19](../specs/19-pinceis-selecao-e-bibliotecas.md)).

## Automation and the command line

- `ui/automation/` (level 2, next to the components): `schema.py` validates parameters,
  `session.py` is the session over a windowless `Engine`, `commands/` the catalogue by family
  (each module has `build(session)`), `protocol.py` the `serve` (JSON per line) and `mcp`
  (JSON-RPC over stdio) transports, and `cli.py` the subcommands. `ui/cli.py` (level 6, like
  `ui/main.py`) is the entry point: `python -m ui.cli`, `open-pix-studio-cli.cmd` /
  `./open-pix-studio-cli.sh` from the sources and `openpixstudio-cli.exe` in the package, generated by the
  same `tools/openpixstudio.spec` as `OpenPixStudio.exe` (two entry points, one `_internal` folder).
- Automation only translates requests into ABI calls; pixels stay in C. For AI flows the engine
  offers `qx_place` (file → layer), `qx_insert_rgba` (memory → layer), `qx_selection_mask` and
  `qx_selection_set` (selection ↔ mask); ABI 9 with `qx_layers` and `qx_view`
  ([contract 21](../specs/21-varias-camadas-e-paineis.md)).
- `serve` and `mcp` take requests from another process: reading and writing only in the folders
  given at start-up, a request of up to 1 MiB, a batch of up to 256 steps, a preview of up to
  2048 px; nothing but the responses goes to standard output
  ([contract 20](../specs/20-automacao-e-linha-de-comando.md)).
- With a window open: `ui/features/control.py` (level 4) is a `QTcpServer` on 127.0.0.1, off by
  default, with a password in a file in the user's folder (`paths.control_file()`); each
  request runs on the interface thread over the window's `Engine`, through an
  `AutomationSession(live=True)` that touches neither the view nor the user's snapping.
  `ui/automation/bridge.py` is the client used by `openpixstudio-cli --bridge`; the protocol is
  `serve`'s (`protocol.respond`).

## Boundaries that do not trust their input

- **The project file**: sizes, dimensions (from the PNG header, before allocating), adjustment
  parameters and the hierarchy are all checked; layer positions are brought into
  `PX_LAYER_OFFSET_LIMIT`, the same bound as move/transform/insert. An invalid file fails
  whole, with no half-built document.
- **Writing**: the project goes to `<file>.tmp` and replaces the destination in a single
  operation (`px_write_file_atomic`); a failure midway preserves the previous file.
- **The `qx_*` ABI**: out-of-range indices, null pointers and non-finite numbers are ignored;
  paths that do not fit in `Session.path` are refused with a message. `px_clampf`/`px_clamp01`
  return the lower bound for NaN.
- **The state JSON**: always valid UTF-8 (invalid bytes become U+FFFD) and free of `nan`/`inf`;
  a strange name in a file does not stop the interface from updating.
- **Python**: `Engine.put_text_layer` checks the buffer's size before the call (the ABI does not
  receive the size); an unreadable `layer_source` is treated as an ordinary layer.

On Windows and Linux the window does not use the system frame: `ui/components/title_bar.py`
gathers the brand, the menus, the document name and the window buttons into one strip, and
delegates moving and resizing to the system (`startSystemMove`/`startSystemResize`). On
Windows 11 the system draws the rounded corners and the border; on Windows 10 the window draws
1 px.

## Installer

`open-pix-studio.cmd` (`./open-pix-studio.sh` on Linux and macOS) is the development launcher: it rebuilds
the engine and runs from the sources, so you never open a stale package. The end user gets
`OpenPixStudio-Setup-<version>.exe`, generated in `dist/` (ignored by git) by
`build-installer.cmd` → `tools/package-installer.ps1`: the package from `package-ui.ps1` becomes
`payload.zip` (in the external area) and goes inside a single PyInstaller executable whose
window is `ui/installer/wizard.py` (the title bar, the tokens and the application's
graphite/white theme; it follows the Windows theme and can be toggled).

- Two scopes, chosen in the window. **All users** (the default): `%ProgramFiles%\OpenPix Studio`,
  common shortcuts (`%ProgramData%` and the public Desktop) and registry entries in `HKLM`; it
  requires an administrator. **Just for me**: `%LOCALAPPDATA%\Programs\OpenPix Studio` and `HKCU`,
  with no administrator. In both: the Start menu, the desktop, the `.opx` association (ProgID
  `OpenPixStudio.Projeto`) and an entry under "Installed apps" (`...\Uninstall\OpenPixStudio`), all
  optional.
- The executable runs without elevation (`asInvoker`). When the choice requires an
  administrator, the window reopens the installer through UAC (`ShellExecute "runas"`) with the
  same choices and `--auto`; the elevated copy starts straight at the progress page and never
  asks for elevation again. If UAC is refused, the window stays and explains. "Open OpenPix Studio
  now" in an elevated copy opens the application through Explorer, so it does not inherit the
  administrator.
- On opening, the installer looks for an existing installation (the `HKLM`/`HKCU` registry and
  the default folders): it offers **Update** and **Uninstall…**, and the scope becomes the one
  of the installation it found.
- `openpixstudio-install.json` lists what was installed and the scope. Updating removes only the
  files the new version does not bring; uninstalling removes only the listed ones, the
  shortcuts and the keys belonging to the recorded scope (the association is undone only if it
  still points at OpenPix Studio). The user's files stay.
- The package's entries are checked against paths outside the folder (zip-slip). The
  uninstaller is a copy of the installer; since it cannot delete its own executable, on process
  exit it schedules a `cmd.exe` that tries to delete it every second (for up to 60 s) and
  removes the folder if it ends up empty.
- Command line: `--silent`, `--target`, `--all-users`/`--just-me`, `--uninstall`, `--auto`,
  `--no-start-menu`, `--no-desktop`, `--no-association`, `--no-system`,
  `--remove-preferences`. Silent without `--all-users` installs for the user only; with it, it
  needs an elevated prompt. The executable is not signed: SmartScreen warns on the first run
  until there is a code-signing certificate.
- The script marks the generated `.exe` with Medium integrity
  (`icacls /setintegritylevel medium`). If the project folder carries an inheritable Low
  integrity label (agent-tool sandboxes do this), the `.exe` would inherit the label, run at low
  integrity and PyInstaller would fail with "Could not create temporary directory!".

## Sources and generated products

The project tree keeps sources, vector assets, tests, tools, specifications and licences. The
Python environment, the build, the desktop package, the generated ICO/PNG files and the
screenshots live in the external per-workspace area under
`%LOCALAPPDATA%/OpenPixStudio/workspaces/`. `OPENPIXSTUDIO_WORK_DIR` allows setting another work area for
isolated tests and builds. Outside the package, each process loads its own copy of
`openpixstudio_native.dll` in `runtime/` (`ui/native.py`): an open window or a stopped test does not
prevent rebuilding the engine. The copies of finished processes are deleted on the next start.

`knowledge-base` is kept as research material and is not a dependency for importing, building,
running or testing. It is not copied into the package.

## References and limits

The separation of document/operations/engine/UI is compatible with the public architecture of
[PhotoCraft](https://github.com/storytold/photocraft/blob/main/docs/architecture.md). The
visual decisions follow current workspace conventions among image editors and the tonal
hierarchy of VS Code's
[Dark Modern](https://github.com/microsoft/vscode/blob/main/extensions/theme-defaults/themes/dark_modern.json)
and
[Light Modern](https://github.com/microsoft/vscode/blob/main/extensions/theme-defaults/themes/light_modern.json)
themes, with its own brand, tokens and implementation.

The research notes in `docs/research/` (outside version control) record the static-analysis
evidence, the public sources and the functional scope. Inspecting PE resources proves neither
the behaviour of a command nor equivalence with a commercial product. There is no promise of
full parity or of a comparative performance benchmark.
