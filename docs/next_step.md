GATE 04 - world_rules

GOAL
Build the pure world_rules module inside src/world_rules: the
world-fixed phase-locked lattice (absolute lon/lat cells, Q1),
player-anchored tier bands (Q1), absolute-MSL gz quantization
(INV-04), the one-reference-cos longitude phase (C2/INV-05), the
band-intersection tier rule, column surface rules, decoration
scatter primitives, and the pure cave/world-field predicate
(default OFF, INV-14/19, Q7 budget shape). world_rules is PURE:
no I/O, no GPU, no windowing, no network, no threads, no
third-party dependency of any kind. It NEVER depends on data_layer
internals; it consumes only immutable DEM snapshot handles
(DemColumn heights + coverage bits) handed in by callers
(ARCHITECTURE.md section 1, module 3). This is the queried==meshed
seam (INV-03): the query path re-derives the SAME expression trees
as the builder (INV-02).

READ FIRST (in this order)
1. docs/ARCHITECTURE.md - section 1 (module boundaries: world_rules
   is module 3, pure, consumed by BOTH builders and queries), Q1
   (world-fixed phase-locked lattice with absolute lon/lat cells and
   absolute-MSL gz; TIER BANDS anchored to the player actor
   (walk/fly position), never to the render camera; band assignment
   recomputed at frame boundaries only, with the bounded staleness
   residual documented per INV-22), C2 (ONE global fixed reference
   cos: phase and cell-width derivation use cos(45 deg) at EVERY
   latitude, every tier, every anchor; no per-row cos, no
   per-anchor reference; physical cell width varies as
   cos(lat)/cos(45); explicit checkpoints: equator approach ~1.41x
   wider cells, pole approach fixed-width lattice cells; the three
   latitude limits 89.9 walk soft wall / 85.05112878 Mercator DEM
   clamp / 84.9 lattice-atlas bound are distinct and never
   conflated), Q6 (ONE rect-invalidation currency; a dedicated edit
   overlay layer is rejected), Q7 (cave cost budget: world-field
   evaluation target <= 8 ms per chunk, HARD ceiling 16 ms; total
   chunk build with caves ON target <= 14 ms, hard ceiling 20 ms;
   measured by polana_bench at Gate 13; miss => reduce cave
   evaluation RESOLUTION (2x2x2 voxel blocks), never the predicate
   shape (INV-19 purity); mandated techniques: band skipping
   (evaluate caves only below surface - 8 voxels),
   permutation-table value noise (no trig per sample), no
   allocation inside the predicate), and the C6 rows for INV-02,
   INV-04, INV-05, INV-14, INV-19, INV-23.
2. docs/DATA_FORMATS.md - section 4 (Terrarium decode formula;
   nodata sentinel -32768.0 m; row 0 = north in decoded layers) for
   the DEM snapshot consumption contract.
3. docs/PLAN.md - Gate 04 entry: exact file list and acceptance
   ctest names.
4. Gate 01/02/03 code you build on (read-only reference):
   src/core_geo/{earth,geodetic,math,conventions,version}.hpp
   (kEarthMeanRadiusM = 6371000.0 labeled MEAN SPHERE, never WGS84
   (C1); the INV-23 derived-constant helpers; the ONE pitch/yaw
   convention), src/data_layer/dem_stack.hpp (the immutable
   DemColumn/DemNamedColumn/DemSnapshotHandle types - the ONLY DEM
   currency world_rules may consume; coverage bits are the INV-07
   degrade currency), src/data_layer/cache_caps.hpp (RawTileKey,
   the l-vs-z namespace discipline per C5).

STRICT RULES
1. Do NOT modify anything under v2_handoff/ or .loop/.
2. Pure ASCII only in every file you create or edit (bytes 0x09,
   0x0A, 0x0D, and 0x20-0x7E only). No BOM, no smart quotes, no
   em dashes, no emojis.
3. Do NOT run git commit, git push, git tag, or gh release
   commands. The external PowerShell runner owns all git and
   GitHub Release publishing.
4. NO GPU code, NO window/UI code, NO network code, NO third-party
   libraries. world_rules is pure for this gate: NO I/O, NO
   threads. Error signalling is bool + status/out-parameters;
   corrupt or unparseable inputs are rejected with an error code,
   never silently accepted, never thrown across module boundaries.
5. data/ is READ-ONLY for this gate. Tests that touch real assets
   read them in place; writers only ever write into a scratch
   location the test owns (never into data/). The v1 repo at
   C:\Games\AI\polanaearth is read-only reference material.
6. CMake: keep the Gate 01/02 baseline - multi-config generator
   (Visual Studio), -A x64, C++20, /W4 /permissive- /WX on every
   target (zero warnings is a build error), ctest enabled. Never
   use per-target --clean-first. No install rules, no external
   deps, no fetch-content.
7. Threads: NO std::thread in Gate 04 code or tests (world_rules is
   pure; the dem_fetch worker seam stays the ONLY threaded
   component in the codebase). Every binary exits 0; every test is
   deterministic.
8. Never invent unverified numbers. The inherited constants
   (Q7 budgets: world-field target <= 8 ms/chunk, hard ceiling
   16 ms, total build with caves ON target <= 14 ms, hard ceiling
   20 ms; the 8-voxel band-skip bound; the 2x2x2 resolution-
   reduction fallback; the latitude limits 89.9 walk soft wall,
   85.05112878 Mercator DEM clamp, 84.9 lattice-atlas bound; the
   C2 cos(45 deg) reference; the C1 mean sphere R = 6,371,000 m)
   are PINNED constants quoted from ARCHITECTURE.md; name them as
   constants with a comment citing their source, and do not
   re-derive or "correct" them. Any NEW constant you introduce
   must be named and commented as a design constant.
9. One-reference-cos rule (C2/INV-05): phase and cell-width
   derivation use cos(45 deg) at EVERY latitude, every tier, every
   anchor. No per-row cos, no per-anchor reference. Physical cell
   width varies with latitude as cos(lat)/cos(45) - bounded,
   deterministic, and absorbed because lattice cells are address
   units, not meters; great-circle meters are used for band
   distances.
10. Absolute-MSL rule (INV-04) + degrade-never-fabricate (INV-07
    currency): gz quantization is absolute MSL; adjacent-chunk
    edge height delta must be EXACTLY 0 (seams.adjacent). DEM
    samples carry the explicit coverage bit from data_layer
    DemColumn; uncovered samples degrade LOUDLY (counted,
    surfaced through status); ground is NEVER fabricated.
    Queried==meshed discipline (INV-02/INV-03): the query path
    re-derives from the SAME expression trees as the builder -
    lattice.expr_identity proves it over dense boundary grids.

DELIVERABLES

1. CMakeLists.txt (extend the root file)
   - Add src/world_rules/{lattice,tiers,column,decor,caves,
     constants}.{hpp,cpp} as a NEW static library world_rules
     (same flags as data_layer; link core_geo).
   - Test executables per the PLAN.md Gate 04 file list:
     tests/test_world_rules.cpp, tests/test_lattice_seams.cpp,
     tests/test_world_fields.cpp, tests/test_constants.cpp.
   - ctest registrations EXACTLY as pinned in docs/PLAN.md Gate 04:
     lattice.quantize, lattice.phase, lattice.tier_rule,
     lattice.expr_identity, seams.adjacent, world_fields.purity,
     constants.crosscheck. Do not invent other names.
   - All seventeen existing ctest entries keep passing unchanged
     (the five Gate 01 names, the seven Gate 02 names, the five
     Gate 03 names); repo_ascii_scan must stay green over every
     new file this gate adds.

2. src/world_rules/ (namespace polanaearth::world)
   - lattice: world-fixed phase-locked cell addressing (absolute
     lon/lat cells, Q1); absolute-MSL gz quantization (INV-04);
     one-reference-cos longitude phase and cell-width derivation
     (C2); the three latitude limits distinct and never conflated
     (89.9 walk soft wall / 85.05112878 Mercator DEM clamp / 84.9
     lattice-atlas bound).
   - tiers: player-anchored tier bands (Q1): band assignment is a
     pure function of (player anchor, cell), recomputed at frame
     boundaries only; the bounded staleness residual is documented
     (INV-22). Render-camera anchoring is BANNED (it created the
     build-time vs query-time divergence class, v1 lesson 5).
   - column: column surface rules over immutable DEM snapshot
     columns (DemColumn heights + coverage bits handed in by
     callers; NEVER data_layer internals); degrade-never-fabricate
     (the INV-07 coverage-bit currency).
   - decor: decoration scatter primitives (world-stable hash
     lattice; Gate 12 consumes the primitives; no stamping or
     meshing here).
   - caves: the pure cave/world-field predicate, default OFF
     (INV-14 flag-OFF parity): permutation-table value noise (no
     trig per sample), no allocation inside the predicate, band
     skipping (evaluate caves only below surface - 8 voxels), Q7
     budget shape (the target/ceiling constants named here per
     rule 8; measured by polana_bench at Gate 13; a miss reduces
     evaluation RESOLUTION, never the predicate shape).
   - constants: derived constants with INV-23 cross-check helpers
     (jump impulse from gravity/height, cell widths, bedrock
     bands), single-sourced from the core_geo constants (mean
     radius R = 6,371,000 m, C1; never a hardcoded duplicate).
   - Immutable snapshot consumption: world_rules publishes NOTHING
     to disk and reads NOTHING itself; every DEM input is an
     immutable handle handed in by callers (ARCHITECTURE.md
     section 1: "consumes only immutable DEM snapshots handed in
     by callers").

3. tests/ (four self-checking mains, each exits 0 on pass; a
   no-argument or suite-argument run of each binary executes its
   own registered suites; same tiny check-framework pattern as the
   Gate 02/03 tests; locate data/ relative to the repo root via
   --repo-root; a MISSING golden asset FAILS with a clear
   diagnostic - goldens never silently pass or skip; never write
   into data/)
   - test_world_rules.cpp -> lattice.quantize (INV-04 quantization
     determinism), lattice.phase (INV-05 zero per-row longitude
     drift), lattice.tier_rule (band intersection),
     lattice.expr_identity (INV-02 dense boundary grids:
     builder-style expression vs query-style re-derivation,
     verbatim expression trees).
   - test_lattice_seams.cpp -> seams.adjacent (adjacent-chunk edge
     height delta == 0 exactly, INV-04; the C2 explicit
     checkpoints: equator approach ~1.41x wider physical cells,
     pole approach fixed-width lattice cells, antimeridian phase
     continuity).
   - test_world_fields.cpp -> world_fields.purity (INV-19:
     ECEF-only inputs, 1-vs-16 identity, pole/antimeridian
     isotropy).
   - test_constants.cpp -> constants.crosscheck (INV-23: derived
     constants cross-checked against the mean radius and the
     core_geo sources, never against hardcoded duplicates).

4. No [VERIFY-IN-*] items are registered for Gate 04. If on-disk
   evidence contradicts docs/DATA_FORMATS.md or docs/ARCHITECTURE.md
   text you rely on, the on-disk evidence wins: fix the doc and
   note the correction in docs/PROGRESS.md.

5. docs/PROGRESS.md - append a concise Gate 04 entry: what was
   built, any deviations from this prompt, test results (both
   configs, check counts).

6. state.json - update before exiting:
   - schema_version: 1, status: "CONTINUE" (no human checkpoint
     defined for Gate 04), current_step_id: "gate04_world_rules",
     current_step_title: "Gate 04: world_rules", release_tag:
     "v0.4.0-gate04", release_title: "Gate 04: world_rules",
     is_prerelease: true, needs_human_checkpoint: false,
     human_checkpoint_id: "", human_checkpoint_notes: "",
     next_step_id: "gate05_world_build", next_step_title:
     "Gate 05: world_build + query identity", next_prompt_file:
     "docs/next_step.md", summary_file: "docs/PROGRESS.md".
   - Write the Gate 05 prompt (overwrite docs/next_step.md) per
     the Gate 05 entry in docs/PLAN.md, self-contained, with the
     same rule/contract structure as this file.

ACCEPTANCE (all must pass before you report done)
- cmake -S . -B build -A x64 && cmake --build build --config Debug
  && cmake --build build --config Release: zero warnings (/WX),
  zero errors.
- ctest --test-dir build -C Debug and -C Release: the seven Gate 04
  names (lattice.quantize, lattice.phase, lattice.tier_rule,
  lattice.expr_identity, seams.adjacent, world_fields.purity,
  constants.crosscheck) AND the seventeen Gate 01/02/03 names all
  pass (24 tests per config, 48 total); every test binary exits 0.
- data/ assets untouched (read-only gate); no v1 repo file modified.
- All new files pure ASCII, no BOM.

---
RUNNER CONTRACT (MANDATORY)
- Expected current_step_id in state.json: gate04_world_rules
- Do NOT run git commit, git push, git tag, or gh release commands.
  The PowerShell runner verifies ASCII/BOM, builds Debug+Release,
  runs ctest Debug+Release, executes an independent read-only audit,
  commits, tags, pushes, and publishes GitHub Release bundles.
- Keep all tracked files strictly pure ASCII (no BOM, no emojis).
- Never modify files inside v2_handoff/ or .loop/. Never modify the
  v1 repo (C:\Games\AI\polanaearth) - read-only reference only.
- This step produces no visual captures (headless Tier A gate); do
  not create runs/gate04_world_rules/release_shots/ or any image
  files.
- Before exiting, update docs/PROGRESS.md, write the prompt for the
  next gate into docs/next_step.md (Gate 05, per PLAN.md), and
  update state.json with a UNIQUE release_tag and status (CONTINUE,
  HUMAN_CHECKPOINT, COMPLETE, or BLOCKED).