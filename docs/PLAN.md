# polanaearth v2 - Gated Plan

Sequential, independently buildable/testable gates. Every gate:
Debug+Release build with /W4 /permissive- /WX, ctest green, all
processes exit 0 with pools joined, ASCII-clean. Release tags are
unique and owned by the external runner (no gate creates git tags).

Human checkpoints (HC) from v2_handoff/04: HC-01 cold fill, HC-02 tier
band boundaries, HC-03 seam crossings, HC-04 walk on quantized faces,
HC-05 live-DEM merge fronts, HC-06 cave interiors, HC-07 atmosphere
limb/sun, HC-08 overlay truth spot-check, HC-09 exit cleanliness,
HC-10 shader/pipeline capture matrix. A gate "pauses" when a human
checkpoint fires after it; HC-00 (this phase) precedes Gate 01.

File layout convention: src/<module>/ for libraries, tests/test_<x>.cpp
for ctest entries, tools/<name>/ for standalone binaries.

## Tier A - headless core (Gates 01..06)

### Gate 01 - CMake scaffold + core_geo (tag: v0.1.0-gate01)
Scope: Root CMake scaffold (C++20, -A x64, /W4 /permissive- /WX, ctest)
plus the pure core_geo module and its unit tests; zero GPU, windowing,
or network code.
Files: CMakeLists.txt; src/core_geo/{version,earth,geodetic,ecef,enu,
cube_sphere,math,conventions,ephemeris}.{hpp,cpp};
tests/test_core_geo.cpp; tools/repo_ascii_scan/; .gitignore refresh
if needed.
Acceptance ctest: core_geo.math, core_geo.geodetic (round-trip bounds
at global scale, INV-01), core_geo.enu, core_geo.conventions
(INV-21 round-trip), repo_ascii (INV-24 byte scan, supporting
--include-untracked). Zero warnings; exit 0 in Debug and Release.
HC pause: none (HC-00 precedes this gate).

### Gate 02 - data_layer codecs (tag: v0.2.0-gate02)
Scope: .plc1/.plb1 reader+writer, manifest reader, atomic writer, and
cache caps, with golden round-trips against the REAL v1 assets in
data/cache_earth and data/cache (read-only), resolving all
[VERIFY-IN-GATE-02] items in DATA_FORMATS.md.
Files: src/data_layer/{plc1,plb1,manifest,atomic_file,cache_caps}.
{hpp,cpp}; tests/test_plc1.cpp, test_plb1.cpp, test_manifest.cpp,
test_atomic_io.cpp, test_cache_caps.cpp.
Acceptance ctest: plc1.golden (decode real cache_earth tiles, exact
byte-layout asserts), plc1.roundtrip (write/read/corrupt-reject),
plb1.roundtrip, plb1.layout (row-0-south vs real file),
manifest.parse, atomic_io.torn (concurrent reader during replace,
INV-08), cache_caps.order (INV-09 cap + tie-break ordering).
HC pause: none.

### Gate 03 - DEM truth pipeline (tag: v0.3.0-gate03)
Scope: The precedence ladder (live-first, nodata fall-through, raw
sparse finest-first, frozen overlays, base atlas), explicit coverage
bit, immutable snapshot handles, and the single fetch-worker seam with
a fake fetcher (no real network code yet beyond the seam).
Files: src/data_layer/{dem_stack,dem_live,dem_sparse,dem_fetch}.
{hpp,cpp}; tests/test_dem_precedence.cpp, test_dem_fetch.cpp,
test_dem_snapshots.cpp.
Acceptance ctest: dem_precedence.ladder (synthetic multi-source
columns, INV-06: no max(), no feather), dem_precedence.holes
(INV-07 loud degrade), dem_fetch.fake (single worker, queue 64 /
completion 64 backpressure, 45 s cooldown, INV-15 bench-inert),
dem_fetch.parent_backfill (C3 chain fill), dem_snapshots.immutable
(one snapshot per build/burst).
HC pause: none.

### Gate 04 - world_rules (tag: v0.4.0-gate04)
Scope: Pure lattice, tier bands (player-anchored, Q1), absolute-MSL
gz quantization, one-reference-cos phase (C2), band-intersection tier
rule, column surface rules, decoration scatter primitives, and the
pure cave/world-field predicate (default OFF, INV-14/19).
Files: src/world_rules/{lattice,tiers,column,decor,caves,constants}.
{hpp,cpp}; tests/test_world_rules.cpp, test_lattice_seams.cpp,
test_world_fields.cpp, test_constants.cpp.
Acceptance ctest: lattice.quantize (INV-04), lattice.phase
(INV-05 zero per-row drift), lattice.tier_rule (band intersection),
lattice.expr_identity (INV-02 dense boundary grids vs builder-style
re-derivation), seams.adjacent (edge delta == 0), world_fields.purity
(INV-19: ECEF-only inputs, 1-vs-16 identity, pole/antimeridian
isotropy), constants.crosscheck (INV-23).
HC pause: none.

### Gate 05 - world_build + query identity (tag: v0.5.0-gate05)
Scope: Thread-safe chunk builder, greedy face-culled mesher with
baked AO, golden hashes, fixed-size queue pool, and the query service
that re-derives occupancy from world_rules (never from the mesh cache).
Files: src/world_build/{chunk_builder,mesher,ao,worker_pool,query_service}.
{hpp,cpp}; tests/test_world_build.cpp, test_worker_identity.cpp,
test_query_identity.cpp.
Acceptance ctest: world_build.golden (hash goldens per builder path,
caves OFF), world_build.ao (baked AO determinism),
worker_identity.1vsN (INV-13 field-wise goldens, Debug AND Release),
query_identity.45chunk (INV-03 per-chunk voxel-vs-query identity),
build.flagoff_parity (INV-14).
HC pause: none.

### Gate 06 - stream_plan + headless bench CLI (tag: v0.6.0-gate06)
Scope: Camera/player-relative window, nearest-first enqueue, stall-guard
upload budgets, scoped bounds-aware invalidation, retire queue, I1/I2/
I3 accounting with machine-checkable verdict, and polana_bench (headless
deterministic bench CLI, JSON schema describing ONLY the real path).
TIER A EXIT: all invariants green headlessly; accounting verdict exact
under window-reversal and failure injection; cold-fill and steady-state
streaming measured and within budgets (Q7 ceilings stated, cave-ON
measured at Gate 13).
Files: src/stream_plan/{window,budget,invalidation,retire,accounting}.
{hpp,cpp}; tools/polana_bench/; tests/test_stream_window.cpp,
test_stream_budgets.cpp, test_stream_invalidation.cpp,
test_stream_accounting.cpp, test_bench_parity.cpp.
Acceptance ctest: stream_window.order (nearest-first, deterministic),
stream_budgets.stallguard (INV-12 oversize-at-head uploads alone),
stream_invalidation.scoped (INV-11 merge-under-load survival,
INV-22 transition-write counting + bounded staleness residual: max
observed staleness at frame-boundary band reassignment <= one
reassignment interval), stream_accounting.identities
(INV-10: reversal + deactivation + failure injection close exactly;
memory attribution buckets per C6, "unaccounted" fails the check),
bench_parity.stdout (INV-14 byte-stable stdout hash, flag-OFF parity).
HC pause: none (no pixels yet).

## Tier B - full feature parity (Gates 07..13)

### Gate 07 - minimal shell + globe LOD + reversed-Z (tag: v0.7.0-gate07)
Scope: Win32 window + Vulkan 1.3 context (dynamic loader / Volk or
GetProcAddress, headless-capable device creation for tests, validation
layers in Debug), quadtree globe macro LOD meshing, reversed-Z 32-bit
pipeline with AGL near-plane hysteresis, curvature-correct shader
placement, and clean shutdown from every quit path.
Files: src/shell/{win32_window,vk_context,vk_loader,globe_lod,
pipeline,main}.{hpp,cpp}; tests/test_shell_math.cpp (headless-safe
pipeline math), test_process_exit.cpp.
Acceptance ctest: shell_math.reversedz (near-plane hysteresis bands,
64 m buckets, 0.1-1000 m clamp), shell_math.curvature (1/(2R) term),
process_exit.allpaths (INV-16 exit 0 from Esc/window-close/error, both
configs). Visual: globe renders at default pose.
HC pause: YES - HC-09 (exit cleanliness from every quit path, no
dialogs, exit code 0).

### Gate 08 - chunk renderer + tier-tint debug (tag: v0.8.0-gate08)
Scope: Upload/draw chunk meshes from the stream plan with frustum
cull, drawn-until-refill, curvature shader on chunks, tier-tint +
chunk-border debug draws, and the BMP capture path in polana_capture.
The chunk renderer runs under the shell-wide Vulkan create/destroy
pairing counter introduced here (the counter covers all shell Vulkan
objects, Gate 07 included).
Files: src/shell/{chunk_renderer,frustum_cull,debug_draws}.{hpp,cpp};
tools/polana_capture/; tests/test_shell_render_math.cpp;
tests/test_vk_handles.cpp.
Acceptance ctest: render_math.cull (frustum bounds), render_math.tint
(tier palette mapping), capture.bmp (deterministic capture file),
vk_handles.pairing (create/destroy counters balanced at exit via
headless Vulkan validation or mock device, buffer-to-allocation
binding invariants checked, all shell Vulkan objects covered including
Gate 07 pipeline/globe objects via the global counter, exit 0 both
configs).
HC pause: none (band/seam visuals are human-checked at Gate 09's
HC-02/HC-03 flight session, which exercises this renderer).

### Gate 09 - free-fly + floor clamp + F3 truth overlay (tag: v0.9.0-gate09)
Scope: WASD/free-fly with the MSL >= surface + 2 m floor clamp (fly
path only, INV-20), FPS-pitch mouse look with the single convention
(INV-21), the F3 overlay fed exclusively by the single-source
telemetry registry (INV-18), and presets.
Files: src/sim/fly.{hpp,cpp}; src/shell/{input,f3_overlay,telemetry}.;
tests/test_fly_clamp.cpp, test_telemetry.cpp.
Acceptance ctest: fly_clamp.isolation (INV-20 clamp-vs-walk isolation;
clamp applies only to fly), telemetry.traced (INV-18 field-source
assertions + idle-decay), telemetry.single_source (no field computed
twice), conventions.roundtrip (INV-21).
HC pause: YES - HC-01 (cold fill, first 10 s of streaming at default
pose, accounting verdict on screen), HC-02 (tier band boundaries at
several AGLs during sustained flight), HC-03 (seam crossings: pole
approach, antimeridian, steep-slope seam - the C2 checkpoints),
HC-08 (overlay truth spot-check: 5 F3 fields verified against reality).

### Gate 10 - grounded walk + shared deco collision (tag: v0.10.0-gate10)
Scope: Fixed 60 Hz walk tick (0-4 ticks/frame), quantized-face
grounding, derived jump impulse, coyote/jump-buffer, soft pole wall,
climb-rate correction, degrade-never-fabricate, capsule collision
against policy-solid decorations via the shared world_rules
primitives, and the F5 fly/walk toggle with the corrected C4
semantics.
Files: src/sim/{walk,toggle}.{hpp,cpp}; tests/test_walk_physics.cpp,
test_walk_toggle.cpp.
Acceptance ctest: walk_physics.face (feet flush on quantized face,
INV-04 datum), walk_physics.derived (INV-23 jump impulse from
gravity/height), walk_physics.tick (fixed-tick determinism, spiral
guard), walk_physics.deco (policy-solid {Wood, Stone}, corridor
carve), walk_physics.degrade (never fabricates ground),
walk_toggle.c4 (walk->fly seeds surface+2 m and one-time 25 m/s
unless explicit; fly->walk re-runs spawn rule).
HC pause: YES - HC-04 (step-up wall behavior, jump-over, ledge
walk-off, deco collision feels solid).

### Gate 11 - live DEM streaming (tag: v0.11.0-gate11)
Scope: Wire the real fetch worker into the shell loop (pre-fetch +
live mode, Q3 hysteresis table, 5x5 window, 250 ms merge pump, 3
tiles/frame decode budget), scoped rect invalidation driving chunk
rebuilds, and the raw-dir LRU disk cap (2048 files, C3).
Files: src/data_layer/dem_fetch_winhttp.{hpp,cpp} (the ONLY network
code in v2); src/shell/dem_bridge.; tests/test_live_dem.cpp,
test_merge_front.cpp, test_raw_lru.cpp.
Acceptance ctest: live_dem.cadence (2 Hz requests, cache-first,
cooldown), live_dem.backpressure (queue 64 / completion 64, never
drop-oldest), live_dem.bench_inert (INV-15: bench never starts the
worker), merge_front.survival (INV-11 survival under continuous
merges), raw_lru.cap (2048-file cap, deterministic LRU order,
zoom<=5 and window tiles never evicted).
HC pause: YES - HC-05 (live-DEM merge fronts: tiles activating under
flight, floor-clamp floats).

### Gate 12 - biome + trees/boulders/tufts (tag: v0.12.0-gate12)
Scope: Biome mask sampling via data_layer .plb1, surface materials
from the column rule, world-stable hash-lattice scatter for
trees/boulders/tufts through the shared world_rules primitives,
v0-stride-1 crown contiguity, and biome shading/ocean specular.
Files: src/world_rules/{decor,materials}.{hpp,cpp} (extend);
src/world_build/decor_stamp.; src/shell/biome_pass.;
tests/test_decor.cpp, test_biome.cpp.
Acceptance ctest: decor.scatter (world-stable hash lattice, global
vs local key separation - the Gate 71 dedup class), decor.crown
(stride-1 contiguity regression, no 1 m empty bars), decor.policy
({Wood, Stone} solid, Leaves pass-through), biome.sample (row-0-south
layout, corrupt-mask rejection).
HC pause: YES - HC-04 re-run with full decoration set (walk among
trees/boulders feels solid; zero-decoration golden guard: the suite
must FAIL if a golden captures zero decorations, the Gate 78 class).

### Gate 13 - caves + atmosphere/lookdev/capture harness (tag: v0.13.0-gate13)
Scope: Caves ON with the Q7 budget verified by bench (world-field
target <= 8 ms/chunk, hard ceiling 16 ms; total build <= 14/20 ms),
absolute-MSL bedrock floor, atmosphere/sky/sun, fog, lookdev JSON
with strict validation + hot reload, and the capture harness
(quiescent-triggered shots, shot-diff, worst-frame attribution,
per-subsystem memory attribution table per C6).
Files: src/world_build/cave_budget.; src/shell/{atmosphere,lookdev,
fog}; tools/{polana_capture,polana_shotdiff,polana_datacount};
tests/test_caves_budget.cpp, test_atmo.cpp, test_lookdev.cpp,
test_capture.cpp, test_mem_attribution.cpp.
Acceptance ctest: caves_budget.ceiling (Q7 numeric ceilings measured
on the reference machine; bench fails if exceeded), caves.budget_off
(INV-14 flag-OFF byte identity), atmo.limb (analytic sanity),
lookdev.strict (schema validation, clamped ranges, hot reload),
capture.quiescent (deterministic quiescent-triggered shots),
mem_attribution.attributed (C6: every GiB-scale commit delta tagged;
"unaccounted" fails; ceilings: containers <= 1024 MiB N=10, commit
<= 2.0 GiB, VRAM <= 2.0 GiB caves ON).
HC pause: YES - HC-06 (cave interiors and entrances), HC-07
(atmosphere limb + sun positions at golden-hour presets, fog
transitions), HC-10 (shader/pipeline change: full capture matrix
diff, not spot shots).

## After Gate 13

Tier C (dig/edit with the shared rect currency, inventory/combat,
replication, cave lighting, water physics, interpolation) is
out of scope for this plan; ARCHITECTURE.md Q6/Q8 pre-lock the
seams so Tier C does not fork the invalidation or versioning paths.