# polanaearth v2 - Architecture

Phase 0 design document. Standalone full-C++ planetary voxel viewer/engine.
Every decision below is locked unless a later gate explicitly reopens it.
Sources: v2_handoff/00..04 (read-only), v1 source headers inspected
read-only for byte formats only, live disk counts verified 2026-12-31.

## 1. Module boundaries

Eight modules, in dependency order (arrows mean "may depend on"):

1. core_geo (pure): Earth constants, geodetic/ECEF/ENU math in double,
   cube-sphere basis, quaternion/matrix/vector math, pitch/yaw
   conventions. No I/O, no GPU, no threads, no allocation policy
   surprises.
2. data_layer (pure + file I/O): .plc1/.plb1 codecs, manifest, DEM
   precedence ladder with explicit coverage bit, live/raw/frozen tile
   sets, atomic writes, caps and deterministic eviction. Owns ALL disk
   state; publishes immutable shared snapshots (tiles shared, never
   copied) to every other module.
3. world_rules (pure): lattice, tiers, absolute-MSL gz quantization,
   column surface rules, decoration scatter primitives, cave/world-field
   pure predicates. Used by BOTH builders and queries; this is the
   queried==meshed seam (INV-03). Never depends on data_layer internals;
   consumes only immutable DEM snapshots handed in by callers.
4. world_build (pure, thread-safe): chunk builder, greedy face-culled
   mesher, baked AO, golden hashes. Worker-count-agnostic by
   construction: every build is a pure function of (world_rules,
   immutable snapshot, chunk key).
5. stream_plan (pure): camera/player-relative window, nearest-first
   enqueue, stall-guard upload budgets, scoped bounds-aware
   invalidation, retire queue, accounting identities I1/I2/I3.
   Deterministic given player pose + data snapshots + frame budget.
6. sim (pure): free-fly with floor clamp, fixed-tick walk, fly/walk
   toggle, (future) edit/inventory/replication seams. Main-loop-owned
   mutable state; one query-context snapshot per burst.
7. shell (platform, Windows): Win32 window + WGL context, dynamic GL
   loader, draw submission, globe macro LOD, chunk renderer,
   atmosphere/lookdev, F3 overlay, input, telemetry registry, and
   thread-join-on-exit. The ONLY layer allowed to touch the GPU; owns
   all GL object lifecycle (INV-17).
8. tools (separate binaries): polana_bench (headless bench/CLI),
   polana_capture, polana_shotdiff, polana_datacount. Bench runs the
   headless core (modules 1-6) without linking shell.

Cross-cutting seams, built on day one:
- Single telemetry source: every overlay/bench field registered with
  its producer; no field computed twice (INV-18).
- Rect invalidation is THE data-change currency, shared by live DEM
  merges and future Tier C edits (Q6).
- Snapshot-handle sharing for all cross-thread reads; workers never
  touch mutable state.
- Config parsed once at startup with strict validation; zero silent
  ignores (C5).

## 2. Compiler/build baseline

- Windows x64 MSVC via CMake multi-config generator (-A x64), C++20.
- Strict flags on every target: /W4 /permissive- /WX (zero warnings is
  a build error). No exceptions anywhere in engine code (status
  structs / bool + error string, the v1-proven pattern).
- Never use per-target --clean-first under the VS multi-config
  generator (it wipes the entire output dir - Gate 76 lesson).
- Every executable exits cleanly (code 0) with ALL worker pools joined
  before static destruction, from EVERY quit path (INV-16), in both
  Debug and Release.
- ASCII-only files, no BOM, enforced by a repo-wide byte-scan ctest
  (INV-24, tools/repo_ascii_scan).
- Determinism compares are field-wise goldens, never memcmp over
  struct padding (INV-13).

## 3. Open-question decisions (Q1-Q9)

### Q1. Tier lattice anchoring
DECISION: World-fixed phase-locked lattice (absolute lon/lat cells,
absolute-MSL gz); TIER BANDS are anchored to the player actor
(walk/fly position), never to the render camera. Band assignment is
recomputed at frame boundaries only, with the bounded staleness
residual documented per INV-22.
RATIONALE: The lattice itself must be world-fixed for seams (INV-04/05).
Anchoring bands to the player gives ONE authority for build-time tier
and query-time tier, which is exactly the queried==meshed identity
(INV-03); v1's camera-relative bands created build-time vs query-time
camera divergence classes and corridor-carve complexity (v1 lesson 5).
Look-around freelens away from the player may show coarser tier; that
is a bounded, documented residual, not a correctness class.
REJECTED: Camera-relative bands (v1) - two reference points, staleness
classes, corridor carve around the wrong point. Pure world-anchored
uniform detail - no economy, and no meaningful "player" in headless
bench (bench defines a deterministic pose actor instead).

### Q2. Graphics API and windowing stack
DECISION: Raw Win32 window + WGL context, OpenGL 4.5 core profile,
entry points loaded dynamically at runtime (no static GL lib, no
third-party runtime dependency). Reversed-Z 32-bit depth is the ONE
strategy (C5).
RATIONALE: v1 measured CPU render submission at ~0.4-0.5 ms/frame and
was CPU-submission-bound, never GPU- or API-bound; the API was never
the bottleneck at this load (RTX 5070 Ti class). Standalone full-C++
means minimal dependencies: raw Win32 is proven, tiny, and keeps the
shell thin. GL 4.5 core gives glClipControl for reversed-Z and leaves
headroom. The shell is the only GPU-touching layer, so the API swap
cost stays contained if that ever changes.
REJECTED: Vulkan - large boilerplate (descriptor/pipeline/sync
machinery) for multi-draw/compute this workload does not need; revisit
only if cave lighting becomes compute-bound, measured, not folklore.
Direct3D 12 - same reasoning, plus zero measured benefit on this
stack. GLFW/SDL wrappers - unnecessary dependency for one window.

### Q3. DEM wire format and live zoom hysteresis
DECISION: Keep Terrarium PNG as the wire format (zero-dep decoder
proven in v1; 1840 tiles already on disk; URL template verified in
v1 source: https://s3.amazonaws.com/elevation-tiles-prod/terrarium/
{z}/{x}/{y}.png). Live zoom selection from AGL with stay-window
hysteresis; v2 table (design constants, zoom clamp inherited [8,13]):

| AGL band (m)   | zoom | switch only when AGL leaves the band by more than |
| -------------- | ---- | ------------------------------------------------- |
| < 1500         | 13   | 256 m                                             |
| 1500 - 3000    | 12   | 256 m                                             |
| 3000 - 6000    | 11   | 256 m                                             |
| 6000 - 12000   | 10   | 256 m                                             |
| 12000 - 25000  | 9    | 256 m                                             |
| >= 25000       | 8    | 256 m                                             |

Inherited v1 streaming contracts (verified, kept): 5x5 request window,
cache-first, 45 s per-tile failure cooldown, request queue 64 (drops
counted), completion queue 64 (backpressure, never drop-oldest),
250 ms merge/invalidate flush window, decode budget 3 tiles/frame,
one background fetch worker serving pre-fetch and live mode, bench
never starts the worker (INV-15).
RATIONALE: The wire format is a solved, asset-compatible problem; the
valuable part of v1 was the precedence/backpressure contract set,
which is kept verbatim. The band table above is a new v2 design
constant set (v1's exact bands were not documented in the handoff;
its clamp [8,13] and 5x5 window are).
REJECTED: Server-side quantized-mesh or heightmap format - requires
server infrastructure, breaks reuse of the 1840 verified on-disk PNGs
and the proven decoder, and buys nothing at this tile budget.

### Q4. Precision / render fit
DECISION: Canonical planetary math in double (ECEF or geodetic)
(INV-01). Render in rebased local float frames: per-chunk/per-sector
ENU tangent frames rebased to a float origin near the render region
(float offsets stay small, so no hi/lo ECEF split is needed - v1's
DS-RTE hi/lo split existed only because it fed ECEF floats to
shaders). Shader-side curvature drop with the 1/(2R) tangent-plane
term. ONE depth strategy: reversed-Z 32-bit with AGL near-plane
hysteresis (enter/exit 256 m band, 64 m buckets, near clamp
0.1-1000 m - inherited constants). Max render distance: 1.0e8 m
(100,000 km, ~15.7 Earth radii); far plane fixed at that value.
RATIONALE: The v1 stack (reversed-Z + AGL hysteresis + curvature) is
proven at planet scale; rebased local frames remove the float-ULP
class (Gates 18/44/45/46/54) without the hi/lo machinery. 100,000 km
is >5x the largest v1 bench pose (18,000 km class) and covers any
orbit/zoom preset while keeping reversed-Z effective precision
adequate under the 64 m near buckets.
REJECTED: Camera-relative double rendering / dual-source - doubles the
shader and pipeline surface for precision the rebased frames already
guarantee; rejected for the same reason v1 abandoned global floats.

### Q5. Threading model
DECISION: Fixed-size queue-pool. Worker count = clamp(hw/2, 2, 12)
(inherited envelope), read ONCE at startup, never mutated at runtime
(v1 Gate 78 D6a race class is designed out). Jobs are immutable pure
structs (snapshot handle + chunk key + params); results land in
append-only per-job buffers merged by the single-threaded planner in
chunk-key order. 1-vs-N worker byte identity is a build configuration
from day one: the planner enforces deterministic merge order, so
worker count affects only wall throughput, never output bytes.
RATIONALE: Chunk builds are mutually independent given an immutable
snapshot; there are no inter-job dependencies, so a job-graph DAG
machinery would add synchronization and accounting surface for zero
benefit. The v1 pool's problems were accounting and races, both
addressed by immutable jobs + single-thread merge + I1/I2/I3
identities, not by the pool shape.
REJECTED: Job-graph executor - dependency tracking nothing needs;
runtime-adjustable worker count - reopens the read-outside-lock race
class.

### Q6. Data change currency
DECISION: ONE rect-invalidation currency for everything: live DEM
merges, raw-set changes, and future Tier C edits all emit scoped
per-rect invalidations (one-texel DEM margin for tile merges;
per-cell rect for edits) into the same bounds-aware stale-box history
(4096 entries) and the same accounting buckets. Tier C edits get a
dedicated accounting COUNTER (edit_invalidations), not a separate
pipeline.
RATIONALE: v1 proved scoped rects + bounds-aware staleness (Gate 73);
global-revision equality starved rebuilds under continuous merges.
One currency means one invalidation path to test and one place leaks
can hide; a dedicated edit overlay layer would fork the rebuild logic
for no correctness gain before any dig feature exists.
REJECTED: Dedicated edit overlay layer - two change currencies, two
invalidation semantics, duplicated staleness bugs.

### Q7. Cave/world-field cost budget
DECISION (numeric ceilings, stated before implementation):
- World-field evaluation (cave predicate + noise): target <= 8 ms per
  chunk on one worker; HARD ceiling 16 ms per chunk.
- Total chunk build with caves ON: target <= 14 ms per chunk
  (mesh ~6 ms + field ~8 ms); hard ceiling 20 ms per chunk.
- Measured by polana_bench at Gate 13 before caves default ON; if the
  ceiling is missed, reduce cave evaluation RESOLUTION (2x2x2 voxel
  blocks) - never the predicate shape (INV-19 purity).
Techniques mandated by the budget: SIMD-friendly pure functions with
no allocation inside the predicate, band skipping (evaluate caves
only below surface - 8 voxels), permutation-table value noise (no
trig per sample).
RATIONALE: v1 paid ~50 ms/chunk with caves ON (predicate-bound, mesh
~98% of the OFF cost); that was tolerated in v1 but 04 requires a
stated v2 target before writing the predicate. The ceiling keeps the
default window cold-fill inside the Gate 06 budget while leaving
headroom for the resolution-reduction fallback.
REJECTED: No target (v1's tolerate-and-see approach made the cave
field the single largest unreviewed build cost).

### Q8. Save/cache schema versioning and GENERATOR_VERSION guards
DECISION: Every on-disk artifact carries a schema version in its
header. v2 reads v1 format version 1 for .plc1 and .plb1 EXACTLY
(magic + version + checksum + geometry validated; mismatch = reject,
never guess). v2-native artifacts (.pvl1 edit persistence, v2
manifest) start at schema_version 2 and embed a GENERATOR_VERSION
string constant; a reader with a different GENERATOR_VERSION rejects
the file loudly and falls back to base atlas + explicit coverage holes
(INV-07), never aborts, never fabricates. Every cache dir keeps a
manifest.json recording schema version, CRS, bounds, and source
versions; writers always stamp the current schema version. Per-file
integrity remains the .plc1/.plb1 payload checksum, not a manifest
field (DATA_FORMATS.md section 5).
RATIONALE: Tier C content does not exist yet, so the guard is cheap
now and impossible to retrofit cheaply later. Version-1 formats are
frozen: v2 consumes the verified v1 assets untouched, so v2 never
rewrites them at v1 schema.
REJECTED: Silent version migration (guessing old layouts corrupts
determinism); single global app-version gate on every file (too
coarse - a format that never changed should not invalidate on app
updates).

### Q9. Generated vs hand-maintained repo docs
DECISION: Hand-maintained (stable design content): docs/ARCHITECTURE.md,
docs/DATA_FORMATS.md, docs/PLAN.md, docs/PROGRESS.md (append-only).
Generated (volatile content): on-disk data counts (polana_datacount
writes them; no doc quotes a data/ count without a [GENERATED] marker
pointing at the tool), ctest suite count, CLI flag count, version
string (git hash + gate constant, single source in core_geo/version).
PROGRESS.md entries are written by the agent each step; everything a
stale QWEN.md ever got wrong (28 suites / 70 flags class) must be
tool-generated or absent.
RATIONALE: v1's doc drift (raw/terrarium 1362 -> 1743 -> 1840 in two
days; stale stack summaries for ~10 gates) is a named bug class
(INV-18: doc-quoted counts come from disk scans, never from memory).
REJECTED: All-docs-generated (design prose does not generate);
all-hand-maintained with periodic recount (this is exactly what v1
failed to do reliably).

## 4. Handoff contradiction / gap resolutions (C1-C6)

### C1. Earth model
DECISION: MEAN SPHERE, R = 6,371,000 m, for ALL geometry (lattice,
curvature, atmosphere, quadtree nodes). This constant is labeled
"mean sphere radius" everywhere and is NEVER called a WGS84 radius.
Geodetic coordinates in v2 are spherical coordinates on that same
sphere (single consistent model); DEM heights are radial heights above
the mean sphere. Verified: v1 cube_sphere.hpp kEarthRadiusM =
6371000.0 (a mean sphere, mislabeled "WGS84" in the feature catalog).
RATIONALE: Every existing verified asset (64-tile l5 atlas, 1840
Terrarium PNGs, all goldens) was built and validated under this model.
WGS84 ellipsoid would require geodetic normals, ellipsoidal-vs-
orthometric height handling, and per-vertex flattening for an accuracy
gain invisible at voxel scale, and would invalidate every golden under
a different model.
REJECTED: True WGS84 ellipsoid - cost and golden invalidation with no
visible benefit; keeping the "WGS84" label - the mislabel is the bug.

### C2. Longitude phase reference (INV-05)
DECISION: ONE global fixed reference cos: phase and cell-width
derivation use cos(45 deg) at EVERY latitude, every tier, every
anchor. No per-row cos, no per-anchor reference.
RATIONALE: This is the v1 Gate 71 fix that closed the row-dependent
shear/seam-wall class; per-region or per-anchor references reintroduce
phase differences between regions (the exact bug class). Physical cell
width then varies with latitude as cos(lat)/cos(45) - bounded,
deterministic, and absorbed because lattice cells are address units,
not meters; great-circle meters are used for band distances.
EXPLICIT CHECKPOINTS: (a) Equator approach: cells are ~1.41x wider in
meters than at 45 deg - covered by HC-03 seam crossings. (b) Pole
approach: lon cells converge physically but stay fixed-width in the
lattice; voxel lattice and DEM tiles are bounded to |lat| <= 84.9 deg
(the verified atlas bound; Mercator limit 85.05112878 bounds DEM
tiles); walk uses the soft 89.9 deg pole wall. Both are HC-03 test
poses.
REJECTED: Per-region/per-anchor fixed reference - phase discontinuity
between anchors; per-row cos(lat) - the original row-dependent shear
bug.

### C3. DEM precedence order, missing parents, disk cap
DECISION - pinned order (every reader and writer uses the SAME order;
no max(), no inter-zoom feather):
1. Live Terrarium tiles: highest covering zoom wins; per-tile nodata
   falls through to the next source; NEVER max() with anything.
2. Raw sparse set: interleaved finest-first (meters-per-pixel order,
   z-descending) among frozen overlay layers.
3. Frozen .plc1 overlay dirs: verified layers, edge feather blend
   fraction default 0.05, clamp 0-0.25.
4. Base atlas (.plc1 Earth grid) last.
MISSING PARENTS: v2 fixes the G73-D1 caveat WITHOUT synthesizing:
coarse fallback still comes only from tiles PRESENT on disk, but the
fetch worker now backfills the parent chain - activating a tile at
zoom z requests its covering tiles down the zoom chain (bounded:
z-1 .. 8 per activated column, deduped against the resident set).
Uncovered columns degrade loudly through explicit per-sample coverage
bits; ground is NEVER fabricated (synthesized parents would violate
INV-07's never-fabricate rule).
LRU DISK CAP for data/raw/terrarium: hard cap 2048 PNGs (current
verified count 1840, so the cap is live-today headroom, not a
retrofit). Eviction is LRU by an access index recorded in a
sidecar index file (deterministic, not file mtime), never evicting
tiles at zoom <= 5 or tiles inside the active streaming window;
evictions are counted in the polana_datacount report. v1 grew this
dir with NO eviction (1362 -> 1743 -> 1840 in two days); v2 does not.
RATIONALE: One unambiguous ladder is the INV-06 invariant; presence-
only fallback with parent backfill keeps determinism and the no-
fabrication rule while removing the coverage-starvation caveat; the
cap makes the doc-drift class structurally impossible.
REJECTED: Synthesized parent tiles (fabricates ground, breaks
INV-07); unbounded growth (v1 behavior, the documented doc-drift
root cause).

### C4. Fly/walk toggle semantics (typo fixed)
DECISION: The v2_handoff sentence "walk-to-fly ... walk-to-fly re-runs
spawn rule" contains a typo; the corrected semantics are:
- F5 walk -> fly: seed the eye at the pre-clamped surface + 2 m (the
  fly floor clamp), and seed speed one-time at 25 m/s UNLESS the user
  had set an explicit speed via the wheel, in which case the explicit
  speed is kept.
- F5 fly -> walk: re-runs the spawn rule (place feet flush on the
  quantized face; spawn overrides stored ALT).
RATIONALE: Matches the v1 Gate 80 T4 behavior; the second clause can
only mean fly-to-walk (re-running a spawn rule while already walking
is meaningless). Stated cleanly here so no later gate inherits the
ambiguous sentence.
REJECTED: Leaving the typo for "faithfulness" - the runner contract
requires resolving handoff gaps explicitly.

### C5. Strict CLI/config policy
DECISION:
- Zero dual modes: one globe mode; no flat app surface, no
  flat-mode flag families.
- Zero monolithic-patch prerequisite flags: the chunk streaming path
  has no prerequisite flag chain.
- Zero silent ignores: config is parsed once at startup with strict
  validation; an unknown flag is a startup ERROR with a message
  naming the flag; a known flag that does not apply in the current
  build is an ERROR, never a logged skip. The --bench-cam class of
  lying flags is banned.
- ONE reversed-Z strategy: reversed-Z 32-bit always; the
  legacy24/reversed-z/auto flag trio is dropped; runtime capability
  probing is internal, not a user-visible mode.
- .plc1 l5 stays distinct from Web Mercator z5: "l" denotes .plc1
  cache levels in the cache CRS scheme; "z" denotes Web Mercator zoom
  for Terrarium tiles. The two namespaces are never equated in code,
  docs, or flags.
RATIONALE: v1's 72 parsed tokens included trap surface (unused but
validated knobs, prerequisite chains, silently-ignored flags) that
caused real repro bugs (the 18,000 km wrong-pose run) and divergent
constants. Strict-parse-at-startup makes lying flags structurally
impossible.
REJECTED: Compat shims for old flags - every v1 trap class documented
in 03 is a reason the shim would be a bug farm.

### C6. Invariant map INV-01..INV-24 with memory/VRAM ceilings
Module enforcement map (module that enforces / automated proof):

Naming convention for the third column: an entry written test_<area>
names the TEST EXECUTABLE. The ctest REGISTRATION names are the dotted
suite.check names pinned per gate in PLAN.md Gates 01-13 (for example
core_geo.math, core_geo.geodetic, plc1.golden, repo_ascii). This table
is not the authority on test names; PLAN.md is. Any docs/next_step.md
acceptance list must match its PLAN.md gate entry exactly.

| INV | Enforced by | Automated test / scan |
| --- | ----------- | --------------------- |
| INV-01 double canonical coords | core_geo | test_core_geo: geodetic-ECEF round-trip error bounds at global scale + long-flight drift assertion |
| INV-02 verbatim expression trees | world_rules | test_world_rules: cross-component identity over dense boundary grids (Gate 74 pattern: builder expr vs query re-derivation) |
| INV-03 queried == meshed | world_rules + world_build | test_query_identity: per-chunk voxel-vs-query identity over all built chunks, re-derived, never read from mesh cache |
| INV-04 absolute-MSL quantization | world_rules | test_lattice_seams: adjacent-chunk edge height delta == 0 |
| INV-05 one reference cos | world_rules | test_lattice_seams: longitude-phase drift per row bounded to 0 |
| INV-06 precedence, no max() | data_layer | test_dem_precedence: ladder over synthetic multi-source columns |
| INV-07 loud degrade, no fabrication | data_layer | test_dem_precedence + test_atomic_io: coverage-hole and corrupt-file suites |
| INV-08 atomic tile writes | data_layer | test_atomic_io: concurrent reader during replace |
| INV-09 deterministic eviction + caps | data_layer | test_cache_caps: cap + tie-break ordering tests; caps compared against disk scan |
| INV-10 accounting identities | stream_plan | test_stream_accounting: window-reversal + deactivation + failure-injection suites close I1/I2/I3 exactly at quiescence |
| INV-11 scoped bounds-aware invalidation | stream_plan | test_stream_invalidation: merge-under-load survival counts |
| INV-12 budgets are stall guards | stream_plan | test_stream_budgets: oversize-at-head injection uploads alone at empty budget |
| INV-13 1-vs-N byte identity | world_build | test_worker_identity: 1-vs-N goldens, field-wise compares, Debug AND Release |
| INV-14 flag-OFF parity, bench-stable stdout | world_build + tools | test_bench_parity: default-OFF parity + bench stdout hash |
| INV-15 zero network in loops | data_layer (fetch worker) | test_dem_fetch: fake-fetcher injection + bench-inert log assertions |
| INV-16 every quit path joins pools | shell + tools | test_process_exit: subprocess exit code 0 from every quit path, both configs |
| INV-17 GL lifecycle on owner thread | shell | test_vk_handles: create/delete pairing counters + EBO-after-VAO asserts, registered as vk_handles.pairing in PLAN.md Gate 08 |
| INV-18 traced telemetry | shell + tools | test_telemetry: field-source assertions + idle-decay checks; polana_datacount disk scans |
| INV-19 pure world fields | world_rules | test_world_fields: pole/antimeridian isotropy + 1-vs-16 identity |
| INV-20 fly clamp never touches walk | sim | test_walk_physics: clamp-vs-walk isolation + degrade-never-fabricate tests |
| INV-21 one pitch convention | core_geo | test_core_geo: legacy-input conversion round-trip |
| INV-22 bounded documented staleness | stream_plan + sim | test_stream_invalidation + test_walk_physics: transition-write counting + residual bound |
| INV-23 derived constants | world_rules | test_constants: constant cross-checks (jump impulse from gravity/height, cell widths, bedrock bands) |
| INV-24 ASCII/no-BOM/zero-warning/no-exceptions | repo-wide | repo_ascii (exe tools/repo_ascii_scan): byte scan; /WX build in CI-like runner; exception-free grep scan |

MEMORY / VRAM CEILING TARGETS (v2 design constants, stated to prevent
the v1 Gate 81 unattributed-commit class from recurring):
- Every MiB-scale allocation site is registered with a subsystem tag
  from day one; a per-subsystem commit sampler is a bench feature
  (not a last-resort Gate 81 instrumentation).
- App-tracked containers: <= 512 MiB at default window (N=4) settle;
  <= 1024 MiB at N=10 settle.
- Total process private commit: HARD ceiling 2.0 GiB at N=10 settle
  (v1 showed ~11.5 GiB of which only ~137 MiB was attributed; v2
  requires every GiB-scale commit delta to be attributable to a
  tagged subsystem or the bench fails its own budget check).
- VRAM: <= 1.0 GiB at N=4; <= 2.0 GiB at N=10 with caves ON (v1
  observed 134-700 MiB across poses, ~908 MiB N=4 caves ON).
- The bench prints an attribution table (subsystem, MiB) alongside
  the I1/I2/I3 verdict; "unaccounted" is a failing bucket, never a
  shrug.

## 5. Threading and lifecycle contract

- Threads: main loop (sim + stream planning + GL), chunk-build pool
  (fixed, startup-sized), DEM fetch worker (ONE, serves pre-fetch and
  live), DEM decode/merge pump (off the render loop, 250 ms cadence).
- Workers receive immutable snapshot handles; GL objects are
  host-owned by the main thread and never touched by workers.
- Every quit path (Esc, window close, bench end, error path) joins
  every pool before static destruction; exit code 0; verified by
  test_process_exit in Debug and Release.

## 6. What v2 deliberately does NOT inherit

From the 04 drop list: monolithic tangent patch + prerequisite flags;
flat mode as co-equal app mode; unused snap/hysteresis CLI knobs;
legacy pitch input format; legacy24/reversed-z fallback variants;
static-face subdivision; 0.0 coverage sentinel; memcmp determinism;
global-revision invalidation; per-frame payload deep copies under
lock; single build worker coupled to frame rate; startup whole-zoom
mosaic; unsourced generated boards; stale stack-summary docs.

## 7. Phase 0.5 Addendum (Vulkan, Wishlist Seams, Pole/Scan Fixes)

### Q2 (Updated) - Graphics API & Windowing
DECISION: Raw Win32 window + Vulkan 1.3 (dynamic loader via Volk or
direct GetProcAddress, headless-capable device creation for tests,
validation layers enabled in Debug). Reversed-Z 32-bit depth remains
the ONE depth strategy. Keep a thin RenderDevice seam between
world_build and shell so ray tracing (VK_KHR_ray_query / RT pipelines),
compute shaders, and graphics-settings tiers slot in later without
touching core modules.

### Q6 (Updated) - Two-Lane Data Change Currency
DECISION: Keep ONE dirty-rect consumer in stream_plan, fed by two lanes:
- Lane A (Structural/DEM): live DEM merges, raw-set updates, and voxel
  dig/place edits emit scoped rects into the 4096-entry stale-box
  history (edit_invalidations counter for edits).
- Lane B (Dynamic Sim): fluids, power/electricity graphs, and machines
  tick in sparse active-cell sets inside sim; Lane B emits a Lane A
  dirty rect only when a visible voxel/state changes.

### Reserved Future Seams (design-only in Tier A/B, do not implement early)
1. Ephemeris / astronomical time service (core_geo/ephemeris.hpp):
   Pure double math from UTC epoch + (lon_deg, lat_deg) -> solar
   declination, solar elevation/azimuth, timezone solar time, seasonal
   phase, and planetary positions. Zero runtime cost when unused.
2. Unified actor / input-command interface (sim):
   Local player, bots, NPCs, and future remote multiplayer clients all
   drive the exact same fixed-tick sim via an ActorInputCommand struct
   (never trust raw positions across the network).
3. Canonical editable cell ID (world_rules):
   Tier-0 cell address + absolute-MSL gz (struct EditableCellId),
   shared by future dig/build, crafting blocks, fluids, and wiring.
4. Pre-generation CLI seam (tools):
   Headless spiral/bbox runner invoking world_build + data_layer only.

### Clarified Boundaries & Test Rules
- Latitude limits (distinct, never conflated):
  * 89.9 deg: core_geo ENU / camera / walk soft pole wall (prevents
    camera barrel-roll singularity).
  * 85.05112878 deg: Web Mercator Terrarium DEM clamp.
  * 84.9 deg: voxel lattice / atlas coverage bound.
- tools/repo_ascii_scan must support --include-untracked (default ON
  when invoked by the runner) so newly created gate files are scanned
  before git commit.
- Gate 08 handle test renamed from gl_handles.pairing to
  vk_handles.pairing (headless Vulkan validation / mock device
  create-destroy pairing, zero desktop window required).