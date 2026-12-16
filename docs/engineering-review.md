# Engineering review — 16/11/2026

A review of the whole project after the rename to OpenPix Studio: reading the boundaries (file
format, C bridge, `ui/native.py`, the Qt coordinator), static analysis and tests written to
reproduce each defect before the fix.

## Method and evidence

- GCC 13.2 with `-Wall -Wextra -Wshadow -Wformat=2 -Wnull-dereference` over all of `src/`: no
  warnings. `-Wconversion`/`-Wdouble-promotion`: only int→float conversions of coordinates,
  reviewed and harmless. `gcc -fanalyzer` on the boundary modules: no findings.
- pyflakes on `ui/`, `tests/` and `tools/`: no undefined names.
- The bridge's state and catalogue JSON was compared byte for byte, before and after the
  rewrite, over a script of 11 states (document, layers, selection, group, effect preview,
  zoom): identical.
- `tools/check.ps1`: boundaries, a build with `-Werror`, 6 CTest suites and 31 Python tests.

No sanitizers were used (MinGW's GCC offers neither ASan nor UBSan) and there was no continuous
fuzzing of the `.opx` reader; the truncation and hostile-value tests cover the known cases, not
every possible one.

## Defects fixed

| Defect | How it showed | Fix | Test |
| --- | --- | --- | --- |
| State JSON with bytes that are not UTF-8 | An invalid layer name (a corrupted project) made `Engine.state()` raise: the window stopped updating | `quoted()` validates UTF-8 and replaces invalid bytes with U+FFFD | `test_native_boundary.py` |
| `nan`/`inf` in the JSON and in stored values | A NaN coming from the ABI went through `px_clampf`, was written as an opacity and made the saved project unreadable | Clamps return the lower bound for NaN; the bridge ignores non-finite numbers; `number()` never emits `nan` | `test_core.c`, `test_native_boundary.py` |
| Writing the project straight to its destination | A full disk or a failure midway destroyed the previous file | `px_write_file_atomic`: a temporary file plus a swap in one operation | `test_io.c`, `test_native_boundary.py` |
| Layer position unbounded in the file and when moving | `x + width` could overflow `int` during composition; the bound only existed on insert and transform | `PX_LAYER_OFFSET_LIMIT` in the core; reading, moving, dragging and canvas resizing use `px_layer_offset_clamp` | `test_core.c`, `test_io.c` |
| Dimensions checked after decoding | A huge PNG was allocated whole before being refused | `stbi_info*` checks the header before allocating | `test_io.c` |
| A path longer than `Session.path` | It was silently truncated: "Save" would write to another file | Open, save and export refuse with a message | `test_editor.c`, `test_native_boundary.py` |
| Text buffer with no size in the ABI | A buffer smaller than width × height × 4 would be read past its end | `Engine.put_text_layer` checks the size | `test_native_boundary.py` |
| Unreadable text layer source | Invalid JSON in the file broke "edit text" | `layer_source` returns `None` | `test_native_boundary.py` |
| `setup-ui.ps1` with another virtual environment active | `python -m venv` failed with access denied | It uses the base interpreter (`sys._base_executable`) | a real run |

## Structure

- The save/export logic moved out of the bridge (`qx_save`) into the editor
  (`editor_save_path`, `editor_export_path`): the bridge only adapts calls.
- `bridge.c` and `bridge_state.c` were rewritten as small, formatted functions, with a single
  export macro and the ABI version in one place.
- `tools/check_architecture.py` now also checks the Python layers and `ui/native.py`'s
  exclusive hold on the library; `tests/test_architecture.py` proves that each rule detects the
  violation it is meant to catch.
- Three methods with no callers were removed from `ui/window.py` (`select_layer`,
  `visibility_changed`, `rename_layer`), replaced by `StudioDock`'s signals.
- `px_document.c` had every line duplicated by a line-ending conversion (1107 lines for 598
  real ones); 60 files mixed CRLF and LF. Everything was normalised to LF, as `.editorconfig`
  already asked, and pinned in `.gitattributes`.
- The README, the architecture document, contract 09 and the roadmap described groups,
  adjustment layers and `.opx` version 3 as non-existent; they were brought in line with the
  code and the tests.

## Recommended follow-ups

1. **Version control.** The project is not a git repository: there is no history, no review by
   diff and no way to undo a bad change. It is the most important item.
   *(updated 09/12/2026: there is a git repository with granular history and a CI workflow in
   `.github/workflows/ci.yml` calling `tools/check.ps1`; validating CI on the first push to a
   remote repository is still pending.)*
2. **C formatting.** There is no `clang-format` installed; parts of `px_document.c` (the
   hierarchy), `px_composite.c` and `px_opx.c` (version 3) are still compacted, outside the
   project's `.clang-format`. Reformatting is mechanical, but it should be a commit of its own.
   *(updated 09/12/2026: `px_document.c` and `px_opx.c` were reformatted in a commit of their
   own; `px_composite.c` was rewritten along with region-based composition.)*
3. **Composition with groups.** `px_composite_region` recomposed the whole document whenever
   there were groups or adjustments, even to sample one pixel (colour picker, magic wand). On
   large documents that weighed on every brush movement.
   *(resolved on 09/12/2026: the compositor's recursion became parameterised by the region,
   with a halo equal to the sum of the reaches of the spatial adjustments (`px_effect_reach`);
   non-local or anchored adjustments fall back to the full path, which preserves the old
   semantics. The contract "region == a crop of the full composition" is pinned by the oracle
   in `tests/test_composition.c`, with mutation testing to prove it is sensitive.)*
4. **Copying the frame in the canvas.** `Canvas.sync` copied the whole composed image on every
   version, even though the engine only recomposes the region that changed. Avoiding the copy
   requires keeping the buffer lifetime contract described in `architecture.md`.
   *(specified on 09/12/2026, waiting on the files: `qx_pixels` already computes the dirty
   rectangle internally (`session_take_dirty(s, &area, &all)`); the plan was to expose that
   area in the ABI (e.g. a `"recompose"` field in the state, or a return alongside
   `qx_pixels`, with an ABI version) and make `Canvas.sync` copy only the changed
   lines/rectangle into the persistent `QImage`, still copying before any other `qx_*` call.
   Files involved: `src/bridge/bridge_state.c`, `ui/native.py`, `ui/components/canvas.py`.)*
   *(resolved on 11/12/2026, ABI 11: `qx_pixels_since(&frame, rect)` numbers each recomposition
   and returns the union of the areas redone since the frame the canvas copied (everything if
   it is another document, another size or more than 16 frames back); `Canvas.sync` paints only
   that rectangle into its own copy. The copy still exists — the buffer lifetime contract did
   not change.)*
5. **Out of memory.** `px_malloc` terminates the process. Transform and insert already return
   an error; opening a very large project could still abort instead of refusing.
   *(resolved on 09/12/2026 at the boundary: `px_memory_budget`/`px_budget_allows`
   (`src/io/px_file.c`) check the budget — 3/4 of physical RAM, with a floor of 256 MiB —
   before allocating rasters and masks while reading an `.opx`, before decoding an image and
   before encoding an export; anything over it fails down the "invalid file" path, with no
   half-built document. `px_malloc` still aborts on purpose, now with the policy documented in
   `px_base.h`. The POSIX branch of the budget has not been exercised yet — only Windows
   compiles here.)*
6. **`.venv-ui/` in the root.** It is an old environment inside the source tree, against the
   rule of keeping generated products in the external area; it can be deleted.
