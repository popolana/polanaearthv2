GATE 03 - DEM truth pipeline

GOAL
Build the DEM truth pipeline inside src/data_layer: the C3 precedence
ladder (live-first, nodata fall-through, raw sparse finest-first,
frozen overlays, base atlas), the explicit per-sample coverage bit,
immutable shared snapshot handles, and the single fetch-worker seam
with an injected fake fetcher (NO real network code yet beyond the
seam - the real WinHTTP worker is Gate 11). Pure headless code: NO
GPU, NO windowing, NO network, NO third-party dependency of any kind.
Prove the ladder over synthetic multi-source columns (INV-06: single
source per sample, no max(), no inter-zoom feather), prove loud
degrade over coverage holes (INV-07: never fabricate ground), and
prove the fetch-worker backpressure contracts and snapshot
immutability.

READ FIRST (in this order)
1. docs/ARCHITECTURE.md - section 1.2 (data_layer boundaries: owns
   ALL disk state, publishes immutable shared snapshots - tiles
   shared, never copied), C3 (the pinned four-level precedence order,
   missing-parent backfill bounded z-1..8 per activated column
   deduped against the resident set, 2048-file LRU disk cap), Q3 (the
   inherited v1 streaming contracts kept verbatim: 5x5 request
   window, cache-first, 45 s per-tile failure cooldown, request
   queue 64 with drops counted, completion queue 64 with
   backpressure and never drop-oldest, 250 ms merge/invalidate
   flush window, decode budget 3 tiles/frame, ONE background fetch
   worker serving pre-fetch and live mode, bench never starts the
   worker), Q5 (threading model context), and the C6 INV-06 /
   INV-07 / INV-15 rows.
2. docs/DATA_FORMATS.md - section 2 (.plc1 layout; the payload
   checksum; the never-hardcode-dimensions rule), section 4
   (Terrarium decode formula; nodata sentinel -32768.0 m is the
   encoding floor and never aliases a real sample; row 0 = north in
   decoded layers), section 7 (the three Gate 02 resolutions; the
   on-disk evidence pinned there is the current truth).
3. docs/PLAN.md - Gate 03 entry: exact file list and acceptance
   ctest names.
4. Gate 01/02 code you build on (read-only reference):
   src/data_layer/plc1.{hpp,cpp} (the tile codec),
   src/data_layer/atomic_file.{hpp,cpp} (the one write path),
   src/data_layer/cache_caps.{hpp,cpp} (AccessIndex, protected
   classes, file-only scan), src/core_geo/version.hpp (single-source
   version constants).

STRICT RULES
1. Do NOT modify anything under v2_handoff/ or .loop/.
2. Pure ASCII only in every file you create or edit (bytes 0x09, 0x0A,
   0x0D, and 0x20-0x7E only). No BOM, no smart quotes, no em dashes,
   no emojis.
3. Do NOT run git commit, git push, git tag, or gh release commands.
   The external PowerShell runner owns all git and GitHub Release
   publishing.
4. NO GPU code, NO window/UI code, NO network code, NO third-party
   libraries. The fetch seam accepts an INJECTED fetcher (the tests
   inject a fake); the real WinHTTP worker is Gate 11 and this gate
   must not contain HTTP code. Error signalling is bool +
   status/out-parameters; corrupt or unparseable inputs are rejected
   with an error code, never silently accepted, never thrown across
   module boundaries.
5. data/ is READ-ONLY for this gate. Tests that touch real assets
   read them in place; writers only ever write into a scratch
   location the test owns (never into data/). The v1 repo at
   C:\Games\AI\polanaearth is read-only reference material.
6. CMake: keep the Gate 01/02 baseline - multi-config generator
   (Visual Studio), -A x64, C++20, /W4 /permissive- /WX on every
   target (zero warnings is a build error), ctest enabled. Never use
   per-target --clean-first. No install rules, no external deps, no
   fetch-content.
7. Threads: only the dem_fetch worker seam and its tests may use
   std::thread. Every thread is joined before exit and every binary
   exits 0; every fetch test must be deterministic (drive the worker
   explicitly or bound its schedule so repeated runs yield identical
   results). No other gate code spawns threads.
8. Never invent unverified numbers. The inherited streaming
   contracts (5x5 window, queue 64 / completion 64, 45 s cooldown,
   250 ms merge pump, 3 tiles/frame decode budget, backfill bound
   z-1..8) are PINNED constants quoted from ARCHITECTURE.md Q3/C3;
   name them as constants with a comment citing their source, and do
   not re-derive or "correct" them. Any NEW constant you introduce
   must be named and commented as a design constant.
9. The ladder rule (INV-06): every sample resolves to EXACTLY ONE
   source in the C3 order - live (highest covering zoom wins,
   per-tile nodata falls through), then raw sparse finest-first
   (meters-per-pixel order, z-descending), then frozen .plc1 overlay
   dirs, then base atlas last. NEVER max() across sources, NEVER
   inter-zoom feathering. The C3 frozen-overlay edge feather blend
   fraction (default 0.05, clamp 0-0.25) is an overlay blending
   parameter distinct from inter-zoom feathering; represent it per
   C3 if your frozen-overlay layer exposes blending, and never let
   it blur the single-source selection test.
10. The coverage rule (INV-07): uncovered columns carry an explicit
    per-sample coverage bit and degrade LOUDLY (counted, logged or
    surfaced through status); ground is NEVER fabricated - no
    synthesized parents, no zero-filled holes presented as data.

DELIVERABLES

1. CMakeLists.txt (extend the root file)
   - Add src/data_layer/{dem_stack,dem_live,dem_sparse,dem_fetch}.
     {hpp,cpp} to the data_layer static library (same library, same
     flags; keep linking core_geo where needed).
   - Test executables per the PLAN.md Gate 03 file list:
     tests/test_dem_precedence.cpp, tests/test_dem_fetch.cpp,
     tests/test_dem_snapshots.cpp.
   - ctest registrations EXACTLY as pinned in docs/PLAN.md Gate 03:
     dem_precedence.ladder, dem_precedence.holes, dem_fetch.fake,
     dem_fetch.parent_backfill, dem_snapshots.immutable. Do not
     invent other names.
   - All twelve existing ctest entries keep passing unchanged (the
     five Gate 01 names and the seven Gate 02 names); repo_ascii_scan
     must stay green over every new file this gate adds.

2. src/data_layer/ (namespace polanaearth::data)
   - dem_stack: the precedence-ladder resolver over named source
     columns. Single-source selection per C3 order (rule 9 above);
     per-tile nodata (the -32768.0 m sentinel) falls through to the
     next source; explicit per-sample coverage bit on every resolved
     column; loud-degrade accounting for holes (INV-07). Pure: no
     I/O, no threads - the ladder consumes snapshot handles handed in
     by callers.
   - dem_live: the live tile set seam - decoded Terrarium columns
     (row 0 = north per DATA_FORMATS.md section 4), highest covering
     zoom wins, per-tile nodata fall-through. Gate 03 builds the
     set/snapshot contract only; Gate 11 wires live fetch and the
     AGL zoom hysteresis table (Q3) - do not build the hysteresis
     table here.
   - dem_sparse: the raw sparse set - data/raw/terrarium PNGs,
     interleaved finest-first (meters-per-pixel order, z-descending)
     among frozen overlay layers per C3. Strict name form
     z{z}_x{x}_y{y}.png (DATA_FORMATS.md section 4); wrong-size or
     corrupt PNGs are non-fatal counted holes, never fabricated.
   - dem_fetch: the single fetch-worker seam with an INJECTED
     fetcher interface (fake in tests; real WinHTTP is Gate 11).
     Contracts to encode as named constants (rule 8): request queue
     64 with drops counted, completion queue 64 with backpressure
     and never drop-oldest, 45 s per-tile failure cooldown, ONE
     worker serving pre-fetch and live, bench/headless paths never
     start the worker (INV-15 - expose a start/stop seam the bench
     path cannot reach, and prove inertness in the test). Parent
     chain backfill (C3): activating a tile at zoom z requests its
     covering tiles down the zoom chain, bounded z-1..8 per
     activated column, deduped against the resident set; uncovered
     results degrade through coverage bits, never synthesis.
   - Immutable snapshot handles (ARCHITECTURE.md section 1.2):
     tiles are SHARED, never copied, across the snapshot interface;
     a published snapshot is immutable for the lifetime of a build/
     burst (dem_snapshots.immutable proves one snapshot per
     build/burst); snapshot handles are the only cross-thread read
     currency (workers never touch mutable state).
   - All writes that land on disk go through the Gate 02 atomic
     writer (atomic_file); the Gate 02 cache_caps primitives
     (AccessIndex, protected classes, file-only scan) are the LRU
     building blocks - reuse them, do not fork a second policy.

3. tests/ (three self-checking mains, each exits 0 on pass; a
   no-argument or suite-argument run of each binary executes its own
   registered suites; same tiny check-framework pattern as the Gate
   02 tests; locate data/ relative to the repo root via --repo-root;
   a MISSING golden asset FAILS with a clear diagnostic - goldens
   never silently pass or skip; never write into data/)
   - test_dem_precedence.cpp -> dem_precedence.ladder +
     dem_precedence.holes. Ladder: build synthetic multi-source columns
     (live, raw sparse at several zooms, frozen overlay, base
     atlas) over a small grid; assert per-sample single-source
     selection in exact C3 order (INV-06: no max(), no inter-zoom
     feather, highest covering zoom first, nodata fall-through to
     the next source). Holes: inject coverage holes and
     corrupt/nodata inputs; assert loud degrade (counted holes,
     coverage bit set) and NEVER fabricated ground (INV-07).
   - test_dem_fetch.cpp -> dem_fetch.fake + dem_fetch.parent_backfill.
     fake: single worker with an injected fake fetcher; assert
     queue-64 drop counting, completion-64 backpressure (never
     drop-oldest), 45 s per-tile failure cooldown, and INV-15
     bench-inertness (the bench/headless path never starts the
     worker - asserted through the seam's state, deterministically).
     parent_backfill: activating a tile at zoom z enqueues the
     covering chain bounded z-1..8 per activated column, deduped
     against the resident set (C3); uncovered results surface
     through coverage bits, never synthesis.
   - test_dem_snapshots.cpp -> dem_snapshots.immutable. One
     snapshot per build/burst: repeated builds over the same inputs
     see the SAME immutable snapshot handle (tiles shared, never
     copied); a new burst publishes a new snapshot; mutation of a
     published snapshot is impossible by construction (const
     handles) and asserted field-wise (INV-13 discipline: compare
     fields, never memcmp padding).
   - All suites run green in Debug AND Release; results must not
     depend on the configuration.

4. No [VERIFY-IN-*] items are registered for Gate 03. If on-disk
   evidence contradicts docs/DATA_FORMATS.md or docs/ARCHITECTURE.md
   text you rely on, the on-disk evidence wins: fix the doc and note
   the correction in docs/PROGRESS.md.

5. docs/PROGRESS.md - append a concise Gate 03 entry: what was
   built, any deviations from this prompt, test results (both
   configs, check counts).

6. state.json - update before exiting:
   - schema_version: 1, status: "CONTINUE" (no human checkpoint
     defined for Gate 03), current_step_id: "gate03_dem_truth_pipeline",
     current_step_title: "Gate 03: DEM truth pipeline", release_tag:
     "v0.3.0-gate03", release_title: "Gate 03: DEM truth pipeline",
     is_prerelease: true, needs_human_checkpoint: false,
     human_checkpoint_id: "", human_checkpoint_notes: "",
     next_step_id: "gate04_world_rules", next_step_title:
     "Gate 04: world_rules", next_prompt_file: "docs/next_step.md",
     summary_file: "docs/PROGRESS.md".
   - Write the Gate 04 prompt (overwrite docs/next_step.md) per the
     Gate 04 entry in docs/PLAN.md, self-contained, with the same
     rule/contract structure as this file.

ACCEPTANCE (all must pass before you report done)
- cmake -S . -B build -A x64 && cmake --build build --config Debug
  && cmake --build build --config Release: zero warnings (/WX), zero
  errors.
- ctest --test-dir build -C Debug and -C Release: the five Gate 03
  names (dem_precedence.ladder, dem_precedence.holes,
  dem_fetch.fake, dem_fetch.parent_backfill,
  dem_snapshots.immutable) AND the seven Gate 02 names AND the five
  Gate 01 names all pass (17 tests per config, 34 total); every test
  binary exits 0.
- data/ assets untouched (read-only gate); no v1 repo file modified.
- All new files pure ASCII, no BOM.

RUNNER CONTRACT (MANDATORY)
- Expected current_step_id in state.json: gate03_dem_truth_pipeline.
- Do NOT run git commit, git push, git tag, or gh release commands.
  The PowerShell runner verifies ASCII/BOM, builds Debug+Release,
  runs ctest Debug+Release, executes an independent read-only audit,
  commits, tags, pushes, and publishes GitHub Release bundles.
- Keep all tracked files strictly pure ASCII (no BOM, no emojis).
- Never modify files inside v2_handoff/ or .loop/. Never modify the
  v1 repo (C:\Games\AI\polanaearth) - read-only reference only.
- This step produces no visual captures (headless Tier A gate); do
  not create runs/gate03_dem_truth_pipeline/release_shots/ or any
  image files.
- Before exiting, update docs/PROGRESS.md, write the prompt for the
  next gate into docs/next_step.md (Gate 04, per PLAN.md), and update
  state.json with a UNIQUE release_tag and status (CONTINUE,
  HUMAN_CHECKPOINT, COMPLETE, or BLOCKED).

---
RUNNER CONTRACT (MANDATORY)
- Expected current_step_id in state.json: gate03_dem_truth_pipeline
- Do NOT run git commit, git push, git tag, or gh release commands.
  The PowerShell runner verifies ASCII/BOM, builds Debug+Release,
  runs ctest Debug+Release, executes an independent read-only audit,
  commits, tags, pushes, and publishes GitHub Release bundles.
- Keep all tracked files strictly pure ASCII (no BOM, no emojis).
- Never modify files inside v2_handoff/ or .loop/.
- If the step produces visual captures meant for the release page,
  save them under runs/gate03_dem_truth_pipeline/release_shots/ (never
  commit images to git). This folder is cleared before each attempt,
  so regenerate shots on retry.
- Before exiting, update docs/PROGRESS.md, write the prompt for the
  next gate into next_prompt_file (if not COMPLETE), and update
  state.json with a UNIQUE release_tag, release_title, optional
  run_research (true only for high-risk/unknown next gates), and
  status (CONTINUE, HUMAN_CHECKPOINT, COMPLETE, or BLOCKED).

---
RUNNER CONTRACT (MANDATORY)
- Expected current_step_id in state.json: gate03_dem_truth_pipeline
- Do NOT run git commit, git push, git tag, or gh release commands.
  The PowerShell runner verifies ASCII/BOM, builds Debug+Release,
  runs ctest Debug+Release, executes an independent read-only audit,
  commits, tags, pushes, and publishes GitHub Release bundles.
- Keep all tracked files strictly pure ASCII (no BOM, no emojis).
- Never modify files inside v2_handoff/ or .loop/.
- If the step produces visual captures meant for the release page,
  save them under runs/gate03_dem_truth_pipeline/release_shots/ (never
  commit images to git).
- Before exiting, update docs/PROGRESS.md, write the prompt for the
  next gate into next_prompt_file (if not COMPLETE), and update
  state.json with a UNIQUE release_tag, release_title, optional
  run_research (true only for high-risk/unknown next gates), and
  status (CONTINUE, HUMAN_CHECKPOINT, COMPLETE, or BLOCKED).