# Improvement plan — engineering opinion of 09/12/2026

A technical opinion on the whole project (C engine, Qt/Python interface, tooling, packaging,
documentation and process) and a prioritised improvement plan. This document is the durable
record of the assessment; what has already been fixed is in
[engineering-review.md](engineering-review.md).

## Method and limits

- A full reading of `src/`, `ui/`, `tools/`, `tests/`, `docs/`, `specs/`, `third_party/` and
  `.github/`, with two independent audits (the C engine, and interface/build/release) and an
  own check of the findings that weigh most.
- Verified by running on this date: the complete `tools/check.ps1` (boundaries, a build with
  `-Werror`, 12 native suites, 118 Python tests at the time) and today's changes (composition
  oracle, region-based compositor, memory budget, ABI contract, CI).
- **Not measured**: performance. The bottlenecks in section P2 are inferred from reading the
  code, not from measurement — which is why the first P2 item is a benchmark bench.
- **Not verified**: PySide6's behaviour for an unhandled exception in a slot; run-time coverage
  of 11 ABI wrappers with no static reference in the tests; the POSIX branch of the memory
  budget (only Windows compiles here); the first CI run on the remote repository.

## Verdict

The project is **architected like a mature product and tested with care**; what is missing is
the last mile — measured performance, run-time observability and release discipline — plus a
handful of boundary gaps that today's audit exposed and that are being fixed.

| Area | Grade | Basis |
| --- | --- | --- |
| Architecture and boundaries | A− | Layers verifiable by a tool (`tools/check_architecture.py`, with a test that proves the detection), an opaque ABI, menus generated from the engine's catalogue, an action registry with a stable key. What is missing is a single source for the ABI signatures. |
| Specifications and provenance | A | Sheets with [P]/[A]/[E] markers, a recorded clean-room process, documentation consistent with the code (verified). |
| Tests and correctness | A− | 137 test functions in C (12 suites), 150 Python methods, a composition oracle, an ABI contract, hostile inputs, an installer with a fake Windows integration. Gaps: 11 ABI wrappers with no direct reference; `edit_ops.c` with 15 of 41 public symbols referenced. |
| Memory and concurrency | A− | Reference counting with copy on write, 69 OpenMP sites inspected with no refcount touched, a validate→mutate→commit pattern with rollback. The invariants are conventions, not enforced; some NULL tests are dead after `px_malloc`. |
| File boundary and safety | B+ | The `.opx` reader hardened against a hostile file, refusal from the header before decoding, atomic writes, a memory budget. Gaps found today: TIFF without a budget, a path whose header cannot be read, a fixed `.tmp` temporary. |
| Interactive performance | C+ | Region-based composition with a halo and a cache per dirty region (delivered today). Five hot spots identified by reading, none measured; brush dab stamping is serial; the canvas copies the whole frame. |
| Observability and resilience | C | No `sys.excepthook` and no crash log; a missing DLL turns into a raw traceback in the packaged application; narrow exception filters bring the automation servers down. |
| Build, CI and reproducibility | B− | CMake with `-Werror`, generated products outside the tree, C third parties pinned by SHA-256, a new CI workflow. Python with no hashes or lockfile, packaging outside CI, no Linux job, the POSIX branch not exercised. |
| Distribution and compliance | C+ | An installer with scopes, elevation, zip-slip handling and 23 tests. Unsigned executables (SmartScreen), no version metadata, licence notices to review. |
| Automation and control | A− | A channel restricted to localhost, a 256-bit token, `hmac.compare_digest`, a client cap, a busy gate, a path sandbox, line/batch/preview limits. What is missing is resilience to an internal defect (see P1-3). |
| Process and versioning | B+ | Granular history, an `AGENTS.md` with executable rules, an honest and dated engineering review. No pull-request review, no `CHANGELOG`, no release tags. |
| Documentation | A− | Consistent with the code, except the roadmap (duplicated sections and contradictory states). |

## Principles to preserve (and what not to do)

Decisions that are right for this product and should be protected from opportunistic
"modernisation":

1. **A modular C11 + Qt Widgets/PySide6 monolith.** A native core with no garbage collector in
   the pixel path; a high-level interface for fast iteration; one process, one build. Do not
   rewrite the core in C++ or Rust, do not split it into processes or services, do not migrate
   to QML.
2. **Executable boundaries.** The layering rule is checked by code and tested; every new module
   declares its level.
3. **An opaque ABI and a written contract.** Returned pointers belong to the engine and are
   valid until the next call; the UI copies before reusing them.
4. **The engine's catalogue as the source of menus and dialogs.** A new effect in C shows up in
   the interface without touching Qt. Tool options follow the same path:
   `src/editor/editor_settings.c` is the single table that the bridge, the state and the
   options bar read.
5. **One gesture, one history step.** Cancelling restores the origin.
6. **Specification before code, with provenance.** No third-party pseudocode; every rule marked
   as public, as our own decision, or as an observed fact.
7. **Ownership on the UI thread; OpenMP only over independent pixels.** Non-atomic counters are
   a decision, not an oversight.

Design rules that today's audit showed to be worth it:

- **An invariant by convention becomes a verifiable invariant.** Exclusivity for copy on write
  and the immutability of history states depend on the caller; a test that mutates, undoes and
  compares the snapshot's bytes is worth more than any comment.
- **Every policy asserted in a comment needs a test that fails when it is violated.** The
  memory budget was documented in `px_base.h` and checked at three entry points, but not in
  TIFF: what was missing was a table test walking every entry point.
- **An unreachable error path is a lie.** `if (!p)` right after `px_malloc` (which aborts)
  never fires; the message next to it misleads the reader.
- **A boundary is a table.** Enumerating the entry points and demanding the same behaviour from
  each is what turns "custom" into a guarantee.
- **Measure before optimising.** Today's five hot spots are a hypothesis.
- **Grow the interface by registry, not by branch.** A flow that needs more than a dialog and a
  call leaves `Window.run` and becomes a module in `ui/features/`.

## Prioritised plan

Effort: **S** (up to 2 h), **M** (half a day), **L** (1–3 days). Each item becomes a commit of
its own with the test that proves it.

### P0 — boundary gaps found today (resolved on 09/12/2026)

| ID | Item | Evidence | Proposal | Effort |
| --- | --- | --- | --- | --- |
| P0-1 | TIFF loads without checking the budget; the NULL test after `px_malloc` is unreachable | `src/io/px_tiff.c:422-428`; the policy in `src/core/px_base.h:96` | Check `px_budget_allows(strip + rgba)` before allocating and fail with a clean error | S |
| P0-2 | A format whose header `stbi_info` cannot read passes the budget check with `w=h=0` and allocates without a bound | `src/io/px_image.c:16-36` | Check the budget after `stbi_load` as well, before creating the raster | S |
| P0-3 | A fixed `<path>.tmp` temporary in the atomic write: two concurrent saves collide and a user's `.tmp` is overwritten | `src/io/px_file.c:75-85` | A unique name per process and call (`<path>-<pid>-<n>.tmp`), keeping the suffix and the `.gitignore` entry | S |
| P0-4 | The policy has no table test | `px_opx.c`, `px_image.c`, `px_tiff.c`, `px_file.c` | A test that walks every file entry point with `px_memory_budget_set(1)` and demands a clean refusal | M |

Delivered beyond those items: `px_zlib_inflate` with an expected size now uses a fixed buffer
(a stream that decompresses beyond what was expected fails instead of allocating without a
bound — a defence against a compression bomb), `px_png_decode` checks the decode and the copy,
`px_read_file` checks the budget before loading the whole file, and `STBI_MAX_DIMENSIONS` was
set equal to `PX_MAX_DIM`, so decoding refuses at the source any format whose header
`stbi_info` cannot read. The unreachable NULL test in `px_tiff.c` was removed (P3-3 partly
resolved).

### P1 — high value, low risk

| ID | Item | Evidence | Proposal | Effort |
| --- | --- | --- | --- | --- |
| P1-1 | `Engine.call` accepts a name not bound in `_SIGNATURES`: ctypes converts with the default (`float` becomes `double`) and silently corrupts the call | `ui/native.py:313-317` | Require a bound name; a clear error on the Python side *(resolved by 10/12/2026: `Engine.call` refuses a name with no signature with `AttributeError`, and also a call after `close()`.)* | S |
| P1-2 | A failure to load the DLL turns into a raw traceback; the packaged application shows nothing | `ui/main.py:42`, `ui/native.py:293-303` | A friendly message and a `sys.excepthook` that logs to a file in the data folder *(resolved by 10/12/2026: `ui/crashlog.py` replaces `sys.excepthook`/`threading.excepthook`, writes to `paths.log_dir()` with a cap per file and per day, and warns the interface once per interval; `tests/test_crashlog.py`.)* | M |
| P1-3 | An internal defect (`TypeError`, `KeyError`, `AttributeError`) shuts the automation server down mid-conversation | `ui/automation/protocol.py:132-134,289-294`, `ui/features/control.py:159-205` | Catch `Exception` at the protocol boundary, log it and answer with an error, keeping the server up *(resolved by 10/12/2026: `serve` answers with an error, `mcp` answers `isError`/-32603, the detail goes to the log and the connection carries on; `tests/test_server_resilience.py`.)* | M |
| P1-4 | Copy on write and history immutability rest on convention | `src/core/px_raster.h:26-35`, `src/editor/session.c:65-82` | An immutability test (mutate, undo, compare the snapshot's bytes) and an assertion in debug builds *(resolved by 10/12/2026: `tests/test_history_integrity.c` walks tools, effects and commands and checks by fingerprint that stored states do not change and that undo/redo are exact.)* | M |
| P1-5 | The shape of the state JSON is not tested; the byte-for-byte comparison was done once, by hand | `src/bridge/bridge_state.c` | A golden test of the state (document, layers, selection, group, preview, zoom) that fails if a field changes name or type *(resolved by 10/12/2026: `tests/test_state_shape.py` compares the path and type of every field of `qx_state`/`qx_catalog` with `tests/golden/state-shape.txt`.)* | M |
| P1-6 | Python dependencies pinned by version, with no hash or lockfile; in contrast with the C side pinned by SHA-256 | `ui/requirements.txt`, `tools/setup-ui.ps1:12`, `third_party/README.md:16-24` | A lockfile with hashes (`--require-hashes`) and a pip cache in CI *(resolved by 10/12/2026: `tools/lock_requirements.py` generates the requirements with SHA-256; `setup-ui.ps1` and `package-ui.ps1` install with `--require-hashes`; `tests/test_requirements_lock.py`.)* | M |
| P1-7 | The roadmap has two "Version 0.4" sections and contradictory states (items ⬜ in 0.5 and ✅ in 0.9) | `specs/10-roadmap.md:42,110,61-62,104-107` | Consolidate the sections and reconcile the states *(resolved: one section per version, with leftovers only on the original line.)* | S |

### P2 — performance (measure first)

| ID | Item | Evidence | Proposal | Effort |
| --- | --- | --- | --- | --- |
| P2-0 | No performance numbers at all | — | An isolated benchmark bench (no Qt) for the five points below, with synthetic documents at 2k, 4k and 8k | *(resolved on 10/12/2026: `tests/bench_engine.c` + `tools/bench.ps1`, JSON in `artifacts/bench/`. Medians of 5 repetitions on this machine, 2k / 4k / 8k: a Gaussian blur preview per control step 56 / 275 / 1146 ms (the effect over the whole layer = 87–90 %); a transform preview 26 / 97 / 397 ms per frame; copying the whole frame 0.7 / 3.1 / 15 ms against 0.2 ms to recompose one stamp; quick selection 1.1 / 1.3 / 2.2 ms per movement; `qx_state` 0.06–2.9 ms; a brush stroke 0.1 / 0.25 / 0.7 ms per movement. The order the numbers call for: P2-1, P2-2, P2-6; P2-3, P2-4 and P2-5 are not bottlenecks today.)* M |
| P2-1 | An effect preview reapplies the effect to the whole layer on every parameter change and invalidates everything | `src/editor/preview.c:25-37,57-63` | Apply only to the box the preview needs and limit the invalidation; or apply to a thumbnail while the control is dragged *(resolved on 11/12/2026, 0.22: effects with a finite reach in 512 px tiles, only layer ∩ selection, each tile dirtying only its own area; 30 ms slices with the view first (`qx_effect_step`); without slices the tiles run in parallel with each other. Gaussian blur, 2k / 4k / 8k: first image 37 / 35 / 35 ms (previously 56 / 275 / 1146 per step); all at once 35 / 118 / 472 ms. The result matches the whole-layer one, except for up to 2 levels of rounding in semi-transparent pixels of blurs; the same in slices or all at once — `tests/test_preview_tiles.c`.)* | L |
| P2-2 | A transform preview snapshots the whole document and composes everything on every frame | `src/editor/edit_transform.c:69-80,164-175` | Compose only the bounds of the transformed layer *(resolved on 11/12/2026, 0.22: a reused frame (`EditPreviewFrame`), each frame redoing only layer ∪ destination ∪ previous frame, plus the halo; `qx_transform_preview_area`, and the interface copies only that. An object of 1/8 of the side: 1.2 / 3.0 / 9.3 ms per frame against 9.5 / 31 / 124 composing everything. A layer the size of the document: no gain (373 ms at 8k), the cost is resampling the whole layer — that is left to a screen-resolution preview.)* | L |
| P2-3 | Quick selection grows seeds over the whole document on every pointer movement | `src/editor/tools/tool_quick_select.c:35-55`, `src/core/px_select.c:171` | Restrict it to the pointer's neighbourhood, or limit the rate | M |
| P2-4 | `qx_state` rebuilds the complete JSON on every query; automation that queries often spends CPU and allocation | `src/bridge/bridge_state.c:374-410` | A cache per session version, or a partial state | M |
| P2-5 | Brush dab stamping is serial (no OpenMP in `px_paint.c`) | `src/core/px_paint.c:662-708` | Parallelise per dab or per line within the dab, with disjoint writes and without touching the refcount | L |
| P2-6 | The canvas copies the whole frame on every version, even though the engine recomposes only the dirty region | `ui/components/canvas.py:52-65`; `src/bridge/bridge.c:418-442` | Expose the dirty area in the ABI and copy only that (the plan is recorded in `engineering-review.md`) *(resolved on 11/12/2026, 0.22: `qx_pixels_since` numbers the recompositions and the canvas copies only the union of the areas since the last copy (previously 16 ms per frame at 8k). As a bonus: with groups or adjustments the dirty area now grows only by the halo (`px_composite_halo`) instead of becoming the whole document, and an empty area (releasing a stroke, moving with no stamp) no longer recomposes the document.)* | M |

### P3 — structure, maintenance and release

| ID | Item | Evidence | Proposal | Effort |
| --- | --- | --- | --- | --- |
| P3-1 | `ui/automation/session.py`, at ~1,200 physical lines, is the biggest collision point for changes | physical count | Split it by command family, keeping the registry of stable ids. *(resolved on 09/12/2026: the catalogue moved to `ui/automation/commands/`, one module per family; `session.py` was left with 405 lines and the 144 commands were checked to be identical before and after.)* | M |
| P3-2 | Compacted style in `src/editor/preview.c` and `tests/test_structure.c`; repeated magic numbers (the zoom epsilon, the overlay radius, `CLOSE_DISTANCE`); `SeedStack` and Sobel duplicated | `src/editor/preview.c:14-15,28-30,70-73,94-113`, `src/editor/view.c:25,31`, `src/core/px_fill.c:17-22`, `src/core/px_select.c:44-49` | Reformat in a commit of its own; name the constants; consider a shared helper | S |
| P3-3 | Dead NULL tests after `px_malloc` | `src/editor/edit_selection.c:175-178`, `src/io/px_tiff.c:423-428` | Remove them, or comment them as defensive | S |
| P3-4 | 11 ABI wrappers with no direct reference in the tests; `edit_ops.c` with 15 of 41 public symbols referenced | `ui/native.py` (the signature table) × `tests/` | Contract tests for the wrappers and for the `edit_ops` operations | M |
| P3-5 | Unsigned executables with no version metadata; licence notices to review; no Linux job in CI | `tools/openpixstudio.spec`, `docs/architecture.md:265-266`, `.github/workflows/ci.yml` | Code signing, a version in the EXEs, an LGPL/PySide6 compliance review, a Linux job for the POSIX branch | L |
| P3-6 | No `CHANGELOG`, no release tags, no pull-request review and no branch protection | — | Adopt all three; releases with a tag and notes | S |

## Suggested cadence

1. **Today**: P0 (in progress), each item with a test.
2. **The next two weeks**: P1 in order of increasing risk (P1-1, P1-7, P1-4, P1-5, P1-2, P1-3,
   P1-6).
3. **After that**: P2-0, and only then the performance items that the bench shows to be worth
   it.
4. **Opportunistic**: P3, one item at a time, always in a commit of its own.

Definition of done: the item has a test that fails without the change, `tools/check.ps1` is
green, and a line in this table or in `engineering-review.md` records what was done.
