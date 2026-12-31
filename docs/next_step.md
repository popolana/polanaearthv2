GATE 05 - world_build + query identity

GOAL
Build the pure, thread-safe world_build module inside src/world_build:
the chunk builder (every build is a pure function of (world_rules,
immutable snapshot, chunk key) - worker-count-agnostic by
construction, Q5), the greedy face-culled mesher with baked AO, the
golden hashes, the fixed-size queue pool, and the query service that
re-derives occupancy from world_rules (never from the mesh cache -
INV-03, the queried==meshed identity). world_build is pure logic
plus the ONE build pool: no GPU, no windowing, no network, no
third-party dependency. It consumes the Gate 04 world_rules module
(the lattice/tiers/column/caves expressions) and the data_layer
immutable snapshot handles handed in by callers; it NEVER touches
data_layer internals and publishes NOTHING to disk. Caves stay
default OFF at this gate (INV-14 flag-OFF parity; the Q7 budget
measurement is Gate 13).

READ FIRST (in this order)
1. docs/ARCHITECTURE.md - section 1 (module boundaries: world_build
   is module 4, pure + thread-safe, "every build is a pure function
   of (world_rules, immutable snapshot, chunk key)"), Q1 (player-
   anchored tier bands; the builder consumes the Gate 04 tier rule),
   Q4 (canonical planetary math in double; render-fit float frames
   are a shell concern - NOT this gate), Q5 (ONE fixed-size queue
   pool: worker count = clamp(hw/2, 2, 12) read ONCE at startup and
   never mutated; jobs are immutable pure structs (snapshot handle +
   chunk key + params); results land in append-only per-job buffers
   merged by the single-threaded planner in chunk-key order; 1-vs-N
   worker byte identity is a build configuration from day one -
   worker count affects only wall throughput, never output bytes),
   Q7 (cave budget; caves OFF at this gate; the budget constants
   live in world_rules/caves.hpp), Q6 (rect invalidation is a
   stream_plan concern - Gate 06; this gate emits no invalidations),
   section 5 (threading and lifecycle contract: workers receive
   immutable snapshot handles; every quit path joins every pool
   before static destruction), and the C6 rows for INV-02, INV-03,
   INV-13, INV-14, INV-16, INV-19.
2. docs/DATA_FORMATS.md - section 4 (Terrarium decode formula;
   nodata sentinel -32768.0 m; row 0 = north in decoded layers) for
   the DEM snapshot consumption contract.
3. docs/PLAN.md - Gate 05 entry: exact file list and acceptance
   ctest names.
4. Gate 01-04 code you build on (read-only reference):
   src/world_rules/{lattice,tiers,column,decor,caves,constants}.hpp
   (the ONE expression tree: lattice_cell_from_lonlat,
   lattice_cell_center_lonlat, lattice_gz_from_height_m,
   lattice_cell_width_m_at_lat; tier_of_cell / tier_cell_of;
   column_surface_at_lonlat / column_surface_for_cell over the
   DemColumn currency; cave_field_is_air_ecef / world_field_is_solid
   with caves default OFF; the derived constants + INV-23 helpers),
   src/data_layer/dem_stack.hpp (DemColumn/DemNamedColumn/
   DemSnapshotHandle - the immutable snapshot currency; coverage
   bits are the INV-07 degrade currency), src/core_geo/{earth,
   geodetic,ecef,math,conventions}.hpp (mean sphere R = 6,371,000 m
   C1; the ECEF/geodetic conversions; the INV-23 helpers).

STRICT RULES
1. Do NOT modify anything under v2_handoff/ or .loop/.
2. Pure ASCII only in every file you create or edit (bytes 0x09,
   0x0A, 0x0D, and 0x20-0x7E only). No BOM, no smart quotes, no
   em dashes, no emojis.
3. Do NOT run git commit, git push, git tag, or gh release
   commands. The external PowerShell runner owns all git and
   GitHub Release publishing.
4. NO GPU code, NO window/UI code, NO network code, NO third-party
   libraries. world_build is pure logic plus the ONE build pool.
   Error signalling is bool + status/out-parameters; corrupt or
   unparseable inputs are rejected with an error code, never
   silently accepted, never thrown across module boundaries.
5. data/ is READ-ONLY for this gate. Tests that touch real assets
   read them in place; writers only ever write into a scratch
   location the test owns (never into data/). The v1 repo at
   C:\Games\AI\polanaearth is read-only reference material.
6. CMake: keep the Gate 01-04 baseline - multi-config generator
   (Visual Studio), -A x64, C++20, /W4 /permissive- /WX on every
   target (zero warnings is a build error), ctest enabled. Never
   use per-target --clean-first. No install rules, no external
   deps, no fetch-content.
7. Threads: std::thread is allowed ONLY in src/world_build/
   worker_pool (the fixed-size queue pool, Q5). The dem_fetch worker
   seam (Gate 03) stays the ONLY other threaded component in the
   codebase. Every binary exits 0; worker_pool joins ALL workers in
   stop() AND in the destructor (the full every-quit-path exit proof
   is Gate 07's test_process_exit, but the pool must be join-safe
   from day one); every test is deterministic.
8. Never invent unverified numbers. The inherited constants (Q5
   worker envelope clamp(hw/2, 2, 12); the Q7 cave budgets quoted in
   world_rules/caves.hpp; the 8-voxel band-skip bound; the latitude
   limits 89.9 / 85.05112878 / 84.9; the C2 cos(45 deg) reference;
   the C1 mean sphere R = 6,371,000 m) are PINNED constants quoted
   from ARCHITECTURE.md; name them as constants with a comment
   citing their source, and do not re-derive or "correct" them. Any
   NEW constant you introduce (chunk dimensions, AO kernel shape,
   greedy-merge rules, hash choice, AO bake order, golden hash seed)
   must be named and commented as a design constant.
9. INV-13 determinism discipline: determinism compares are FIELD-
   WISE goldens, never memcmp over struct padding. The 1-vs-N worker
   identity test compares field-wise goldens in Debug AND Release.
10. INV-02/INV-03 discipline: the query service RE-DERIVES occupancy
    from the world_rules expressions (the SAME expression trees as
    the builder); it NEVER reads the mesh cache. The builder and the
    query service share the world_rules primitives verbatim - no
    variant expressions, no cached voxel arrays on the query path.
11. INV-14 discipline: caves are default OFF. With caves OFF, the
    build output must be byte-identical to the caves-disabled
    reference path (build.flagoff_parity); the cave predicate is
    never consulted (the carve pass is skipped entirely).
12. One-reference-cos rule (C2/INV-05) and the absolute-MSL rule
    (INV-04) carry over from Gate 04: consume the world_rules
    expressions; do NOT re-implement lattice/gz/tier math inside
    world_build.

DELIVERABLES

1. CMakeLists.txt (extend the root file)
   - Add src/world_build/{chunk_builder,mesher,ao,worker_pool,
     query_service}.{hpp,cpp} as a NEW static library world_build
     (same flags as data_layer/world_rules; link world_rules, which
     brings data_layer and core_geo transitively; link core_geo
     explicitly as well).
   - Test executables per the PLAN.md Gate 05 file list:
     tests/test_world_build.cpp, tests/test_worker_identity.cpp,
     tests/test_query_identity.cpp.
   - ctest registrations EXACTLY as pinned in docs/PLAN.md Gate 05:
     world_build.golden, world_build.ao, worker_identity.1vsN,
     query_identity.45chunk, build.flagoff_parity. Do not invent
     other names.
   - All twenty-four existing ctest entries keep passing unchanged
     (the five Gate 01 names, the seven Gate 02 names, the five Gate
     03 names, the seven Gate 04 names); repo_ascii_scan must stay
     green over every new file this gate adds.

2. src/world_build/ (namespace polanaearth::world_build)
   - chunk_builder: the thread-safe chunk builder. Every build is a
     pure function of (world_rules, immutable snapshot, chunk key) -
     Q5 worker-count-agnostic by construction. Consumes the Gate 04
     world_rules expressions (lattice addressing, tier rule, column
     surface rules over DemColumn handles handed in by callers) and
     the immutable DemSnapshotHandle; degrades loudly through the
     coverage bits (INV-07: uncovered columns are counted holes,
     ground is NEVER fabricated). Caves OFF at this gate: the carve
     pass is skipped entirely (INV-14); the cave seam (world_rules/
     caves.hpp) is wired but gated so the flag-OFF byte identity is
     structural, not incidental.
   - mesher: greedy face-culled mesher (merge coplanar adjacent
     faces; the greedy order and merge rules are design constants -
     name and comment them). Output is deterministic field-wise
     data (no GPU buffers here).
   - ao: baked ambient occlusion (per-vertex/face AO baked into the
     chunk data; the kernel shape, sample counts, and bake order are
     design constants - name and comment them; pure double math).
   - worker_pool: the ONE fixed-size queue pool (Q5). Worker count =
     clamp(hw/2, 2, 12) read ONCE at startup and never mutated at
     runtime (the pool constructor takes the count explicitly - the
     application reads the envelope once and passes it; tests
     construct pools with explicit counts). Jobs are immutable pure
     structs (snapshot handle + chunk key + params); results land in
     append-only per-job buffers; the single-threaded planner merges
     in chunk-key order (deterministic merge order by construction:
     worker count affects only wall throughput, never output bytes).
     stop() AND the destructor join ALL workers before returning
     (INV-16 shape; every quit path). No job-graph machinery (Q5
     REJECTED the DAG executor).
   - query_service: re-derives occupancy from world_rules for a
     query point/chunk (INV-03: queried == meshed). It NEVER reads
     the mesh cache; it re-derives through the SAME world_rules
     expression trees as the builder (INV-02). The 45-chunk identity
     suite (query_identity.45chunk) proves per-chunk voxel-vs-query
     identity over the built chunks.
   - Golden hashes: a deterministic 64-bit hash over the chunk's
     field-wise golden data (the hash choice and any seed are design
     constants - name and comment them; e.g. FNV-1a or a splitmix-
     style finalizer; never memcmp over struct padding, INV-13).
   - Immutable snapshot consumption: world_build publishes NOTHING
     to disk and reads NOTHING itself; every DEM input is an
     immutable handle handed in by callers.

3. tests/ (three self-checking mains, each exits 0 on pass; a
   no-argument or suite-argument run of each binary executes its
   own registered suites; same tiny check-framework pattern as the
   Gate 02-04 tests; locate data/ relative to the repo root via
   --repo-root; a MISSING golden asset FAILS with a clear diagnostic
   - goldens never silently pass or skip; never write into data/;
   synthetic columns/snapshots are fine and preferred - the Gate 04
   suites are the pattern)
   - test_world_build.cpp -> world_build.golden (hash goldens per
     builder path, caves OFF: the golden data is deterministic and
     the hash is field-wise stable across rebuilds), world_build.ao
     (baked AO determinism: same input -> same AO field-wise, across
     repeated builds and configs), build.flagoff_parity (INV-14:
     caves-OFF build output byte-identical to the caves-disabled
     reference path across repeated builds; the cave predicate is
     never consulted with the flag OFF).
   - test_worker_identity.cpp -> worker_identity.1vsN (INV-13: the
     same chunk set built with 1 worker and with N workers produces
     field-wise identical goldens - Debug AND Release; deterministic
     merge order in chunk-key order; the pool joins before exit).
   - test_query_identity.cpp -> query_identity.45chunk (INV-03:
     per-chunk voxel-vs-query identity over the built chunks - the
     query service re-derives occupancy from world_rules and matches
     the builder's voxels exactly, chunk by chunk; never read from
     the mesh cache).

4. No [VERIFY-IN-*] items are registered for Gate 05. If on-disk
   evidence contradicts docs/DATA_FORMATS.md or docs/ARCHITECTURE.md
   text you rely on, the on-disk evidence wins: fix the doc and
   note the correction in docs/PROGRESS.md.

5. docs/PROGRESS.md - append a concise Gate 05 entry: what was
   built, any deviations from this prompt, test results (both
   configs, check counts).

6. state.json - update before exiting:
   - schema_version: 1, status: "CONTINUE" (no human checkpoint
     defined for Gate 05), current_step_id: "gate05_world_build",
     current_step_title: "Gate 05: world_build + query identity",
     release_tag: "v0.5.0-gate05", release_title: "Gate 05:
     world_build + query identity", is_prerelease: true,
     needs_human_checkpoint: false, human_checkpoint_id: "",
     human_checkpoint_notes: "", next_step_id:
     "gate06_stream_plan_bench", next_step_title: "Gate 06:
     stream_plan + headless bench CLI", next_prompt_file:
     "docs/next_step.md", summary_file: "docs/PROGRESS.md".
   - Write the Gate 06 prompt (overwrite docs/next_step.md) per
     the Gate 06 entry in docs/PLAN.md, self-contained, with the
     same rule/contract structure as this file.

ACCEPTANCE (all must pass before you report done)
- cmake -S . -B build -A x64 && cmake --build build --config Debug
  && cmake --build build --config Release: zero warnings (/WX),
  zero errors.
- ctest --test-dir build -C Debug and -C Release: the five Gate 05
  names (world_build.golden, world_build.ao, worker_identity.1vsN,
  query_identity.45chunk, build.flagoff_parity) AND the twenty-four
  Gate 01/02/03/04 names all pass (29 tests per config, 58 total);
  every test binary exits 0.
- data/ assets untouched (read-only gate); no v1 repo file modified.
- All new files pure ASCII, no BOM.

---
RUNNER CONTRACT (MANDATORY)
- Expected current_step_id in state.json: gate05_world_build
- Do NOT run git commit, git push, git tag, or gh release commands.
  The PowerShell runner verifies ASCII/BOM, builds Debug+Release,
  runs ctest Debug+Release, executes an independent read-only audit,
  commits, tags, pushes, and publishes GitHub Release bundles.
- Keep all tracked files strictly pure ASCII (no BOM, no emojis).
- Never modify files inside v2_handoff/ or .loop/. Never modify the
  v1 repo (C:\Games\AI\polanaearth) - read-only reference only.
- This step produces no visual captures (headless Tier A gate); do
  not create runs/gate05_world_build/release_shots/ or any image
  files.
- Before exiting, update docs/PROGRESS.md, write the prompt for the
  next gate into docs/next_step.md (Gate 06, per PLAN.md), and
  update state.json with a UNIQUE release_tag and status (CONTINUE,
  HUMAN_CHECKPOINT, COMPLETE, or BLOCKED).