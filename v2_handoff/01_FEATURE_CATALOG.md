# 01 - Feature Catalog (features only, zero code)

Status legend: ACTIVE = works and is trusted; PARTIAL/FRAGILE = works with
known residual defects or sharp edges; BROKEN = known defect, unfixed;
DEBUG-ONLY = diagnostics that should not ship as user features;
LEGACY/DEAD = superseded, unused, or misleading in current code.
Recommendation legend: KEEP / REDESIGN / DEFER / DROP.

## 1. Planet and globe geometry

| Feature | Behavior | Status | v2 rec |
| --- | --- | --- | --- |
| Cube-sphere Earth | Orbital globe view on a cube-sphere basis; face IDs, per-face UVs; WGS84 radius constant 6,371,000 m in one header. | ACTIVE | KEEP - proven core |
| Geodetic movement | lon/lat/alt canonical state; ENU step integration rejects abs lat > 89.9 deg with outputs untouched on failure; yaw is heading. | ACTIVE | KEEP |
| FPS pitch convention | Single pitch convention (0 = horizon, -89 nadir, +89 zenith); legacy nadir-relative numbers are converted once at the CLI boundary. | ACTIVE (after Gate 70 unification) | KEEP - single convention from day one |
| Reversed-Z depth pipeline | auto mode picks reversed-Z 32-bit FBO; near plane follows AGL via hysteresis (256 m band, 64 m buckets, 0.1-1000 m clamp). | ACTIVE | KEEP concept; REDESIGN the auto/legacy24/reversed-z flag trio into one strategy |
| Shader curvature drop | Vertex z adjusted by the 1/(2R) tangent-plane curvature term so chunk edges follow the sphere. | ACTIVE | KEEP |
| Floating-origin rebase | Flat-app infra only (threshold 1000 m); globe path does not use it; the rebase COUNTER is still pending per SPEC Section 7. | PARTIAL/FRAGILE (flat-only, counter pending) | REDESIGN - one precision strategy, measured, not inherited |

## 2. Elevation / DEM stack

| Feature | Behavior | Status | v2 rec |
| --- | --- | --- | --- |
| Base atlas (.plc1 grid) | Startup scan of a cache dir; frozen stack before window opens; globe requires the verified 8x8 l5 Earth atlas (64 tiles, 112x112 samples). | ACTIVE | KEEP - freeze-once stack is a good contract |
| .plc1 overlay layers | Repeatable overlay dirs; verified tile schema; edge feather blend fraction clampable 0-0.25. | ACTIVE | KEEP |
| Raw Terrarium sparse set (Gate 73) | Per-tile sparse set from raw PNGs at a pinned/auto zoom; cap 512 tiles with farthest-first eviction; finest-first interleave; one-texel margin invalidation. | ACTIVE | KEEP - best DEM design in v1 |
| Startup raw mosaic (Gate 68-era) | Whole-zoom mosaic builder; superseded by the sparse set for gameplay but the flag still exists. | LEGACY/DEAD (superseded path) | DROP the mosaic variant |
| Live DEM streaming (Gate 72) | One background worker; 2 Hz camera request; AGL-to-zoom table with stay-window hysteresis, zoom clamp 8-13; 5x5 window; cache-first; 45 s per-tile failure cooldown; queue 64 / completion 64 with backpressure; merge pump 250 ms; decode budget 3 tiles/frame. | ACTIVE | KEEP - the precedence and backpressure rules are the valuable part |
| DEM pre-fetch (--auto-download-dem) | Startup 5x5 plan download to raw dir; ONE worker serves pre-fetch and live mode; bench-inert by contract. | ACTIVE | KEEP |
| Atomic tile writes | .tmp plus single-step replace-exist write with bounded retries; no delete-then-rename window. | ACTIVE | KEEP verbatim as a contract |
| Nodata / coverage holes | Terrarium nodata -32768 m; missing tiles fall through to coarser present tiles only (no synthesized parents - G73-D1 caveat); uncovered columns degrade loudly, never fabricate. | ACTIVE with documented caveat | KEEP, fix the no-parent-synthesis caveat in v2 by design |
| Explicit coverage bit | 0.0 sentinel replaced by an explicit per-sample coverage bit (Gate 44). | ACTIVE | KEEP |

## 3. Voxel terrain - chunk streaming (the real path)

| Feature | Behavior | Status | v2 rec |
| --- | --- | --- | --- |
| Per-chunk sliding window (Gate 70/71) | Camera-relative square window of 32^3 ENU chunks; radius N even in 2-10 (default 4); nearest-first enqueue; per-frame upload budget 4 chunks / 4 MiB as a STALL GUARD (oversize chunk uploads alone); retirement queue 2048 entries / 64 MiB; drawn-until-refill. | ACTIVE | KEEP - budgets, tie-breaks and retire semantics are proven |
| Phase-locked tier lattice | 5 concentric tier bands; single fixed 45-deg reference cos for longitude phase; absolute-MSL gz quantization with vertex z origin == corner MSL; band-intersection (area) tier rule. | ACTIVE | KEEP - these three rules fixed the seam-wall class |
| Scoped invalidation (Gate 73) | Per-tile invalid rects with one-texel margin; bounds-aware stale-box history (4096) drops builds only on rect overlap, never global revision equality; generation guard while inactive; deactivation sweep deletes all GL entries. | ACTIVE | KEEP |
| Worker pool (Gate 79) | Chunk-stream build pool clamp(hw/2, 2, 12); in-flight key set; pop-time bounds-aware stale cancel; 1-vs-4 worker output proven field-identical; thread_local builder scratch reuse. | ACTIVE | KEEP |
| Accounting identities I1/I2/I3 | Exact posted/built/uploaded/evicted/retired identities printed as an "acct ok" verdict line; every silent Built-state loss counted. | ACTIVE (DEBUG-ONLY surface, KEEP the mechanism) | KEEP - make accounting a first-class v2 subsystem |
| Streaming telemetry | 2 Hz fly-state line, chunk rates, upload skip-reason attribution, F3 stream diag line. | ACTIVE after Gate 78/79 content fixes | KEEP with v2 invariant: every quoted field traced |
| Quiescence test hook | Test-only wait-for-quiescence flag; not in the printed usage (known doc gap, report-only). | DEBUG-ONLY | KEEP as a test seam, fix usage text in v2 |

## 4. Voxel terrain - monolithic patch (superseded sibling)

| Feature | Behavior | Status | v2 rec |
| --- | --- | --- | --- |
| Monolithic tangent patch (Gate 59-63) | Fixed-anchor multi-ring voxel patch (radius 2-8 even, size 0.5-4 m, tiers 1-5, default anchor Brasov); world-stable decor; up to 16 workers with byte-identical output. | LEGACY/DEAD for gameplay - but still a HARD PREREQUISITE flag for the streaming path (--globe-vox-stream requires --globe-voxel-patch), and its boulder trigger diverged from the streamer's (%1000<2 vs %10000<3). | DROP - dual maintenance with divergent constants is pure scar tissue |
| Patch bench JSON fields | Bench JSON still emits monolithic fields that read 0 in chunk mode; lacks per-chunk streaming counters (known gap since Gate 71). | BROKEN (misleading) | DROP with the monolith; v2 bench schema describes the real path only |
| Release-only determinism failure | globe_voxel_patch "Brasov 1 vs 16 workers" fails Release reproducibly; carried unroot-caused since before Gate 71. | BROKEN (carried) | MOOT if the monolith is dropped; the LESSON (padding-safe compares, config-parity) carries over |

## 5. Voxel terrain - flat mode (legacy app surface)

| Feature | Behavior | Status | v2 rec |
| --- | --- | --- | --- |
| Flat voxel bubble + LOD rings (T1/T2/T3) | Near-camera voxel bubble, two/three concentric ring tiers, radial nearest-first streaming, dual-priority worker queues; the Brasov flat bench workload. | LEGACY/DEAD for v2 scope (skipped with a log in globe mode; heavy Gate 32-43 history) | DROP unless v2 explicitly keeps a flat demo |
| Flat stitched tile grid | pos_enu snapped across borders, averaged normals; seam_dz 0 verified. | LEGACY/DEAD (flat only) | DROP |
| polanaearth_app (flat preview CLI) | One-frame-step smoke binary with its own flag set; render-to-PPM. | DEBUG-ONLY | REDESIGN as v2's headless smoke tool |

## 6. Surface materials, biome, decorations

| Feature | Behavior | Status | v2 rec |
| --- | --- | --- | --- |
| Biome mask .plb1 | ESA WorldCover-derived sidecar; row-0-south layout; shading + ocean specular under --globe-biome (F7). | ACTIVE | KEEP format idea; REDESIGN the loader |
| Column surface rule | Surface block from height + physical gradient; 1-3 Dirt under surface, Stone deeper; tier-invariant slope materials (Gate 61). | ACTIVE | KEEP |
| Trees / boulders / tufts | World-stable hash lattice scatter (Gate 63 rule); shared pure primitives used by BOTH builder and walk query (Gate 78); policy-solid set {Wood, Stone}, Leaves pass-through; corridor carve suppression while walking. | ACTIVE with documented residuals (~6 m camera-relative staleness; deep-tier 3x3 reach edge; tree-below-neighbor-top stamping) | KEEP the shared-primitive design; REDESIGN the camera-relative scatter origin |
| Tree tier contiguity | v0-layer crown fill with stride 1 (Gate 80 T2); the pre-gate 2^(t-1) stride produced 1 m empty bars (barcode/pancake look). | ACTIVE (fixed) | KEEP - regression-test contiguity |

## 7. Underground (bedrock + caves, Gate 76)

| Feature | Behavior | Status | v2 rec |
| --- | --- | --- | --- |
| Bedrock floor | Columns deepened 256 m below top (absolute MSL, pure function of top_gz); +8 bands at default v0. | ACTIVE | KEEP the absolute-MSL purity rule |
| Cave field | ONE stateless pure predicate in 3D ECEF meters: two noise fields, entrance margin 8 voxels, threshold 0.05, depth taper, dead-end modulation; shared by builder AND walk query; flag-OFF byte-identical; monolithic path never sees it. | ACTIVE; build cost ~41-59 ms/chunk with caves ON (predicate-bound, mesh ~98%) | KEEP architecture; REDESIGN cost (cheaper noise or SIMD/band skipping - shape changes need approval) |
| Cave lighting | None; baked AO darkening is the placeholder. | PARTIAL (explicitly out of scope in v1) | DEFER to a v2 lighting phase |

## 8. Macro globe LOD, atmosphere, sky, lookdev

| Feature | Behavior | Status | v2 rec |
| --- | --- | --- | --- |
| Quadtree globe LOD | Streaming quadtree replaces static cube faces; split-distance heuristic; node cap 64-16384 (default 2048); LRU node mesh cache; worker pool; the largest per-frame CPU pass (0.14-0.17 ms, deferred optimization). | ACTIVE | KEEP concept; REDESIGN for v2 render budget |
| Atmosphere (Gate 54-56) | Rayleigh/Mie sky dome, limb glow, tone mapping (F6). | ACTIVE | KEEP |
| Sun | Topocentric sun azimuth/elevation; defaults shift when atmo/biome on. | ACTIVE | KEEP |
| Lookdev presets | Strict-validated JSON schema v1 (3 preset files); F8 hot reload, F9 reset; interactive Python tuner. | ACTIVE | KEEP - config-driven lookdev is valuable |
| Fog / color modes | Exponential fog (G toggle, visibility clamp), abs/norm/biome color cycling (C). | ACTIVE | KEEP |

## 9. Camera and navigation

| Feature | Behavior | Status | v2 rec |
| --- | --- | --- | --- |
| Free-fly | WASD + Space/E up + Ctrl/Q down, Shift sprint 4x, wheel scales base speed (clamp 5-250000 m/s, default 1000), mouse-lock look, R reset; floor clamp MSL >= surface + 2 m where covered (live-first). | ACTIVE | KEEP |
| Grounded walk (Gate 75/78) | Fixed 60 Hz tick (0-4 ticks/frame, spiral guard); quantized-face grounding (feet flush on the meshed face); step-up 0.5 m walls above; jump 1.2 m (derived impulse); run 7 / crouch 2 m/s; coyote 0.10 s, jump buffer 0.15 s; soft 89.9 pole wall; climb-rate correction 2 m/s; degrade never fabricates ground; capsule sweep vs policy-solid deco. | ACTIVE with residuals: no wall slide, no water physics, no tick interpolation; spawn overrides ALT | KEEP - the face model is the crown jewel |
| Fly/walk toggle (Gate 80 T4) | F5 toggles; walk-to-fly seeds eye pre-clamped surface+2 m and a one-time 25 m/s unless speed was explicit; walk-to-fly re-runs spawn rule. | ACTIVE | KEEP |
| View presets | Six presets (orbit, europe_med, romania_120km, north_ridge, brasov day/golden); presets re-anchor walk via the spawn rule. | ACTIVE | KEEP |
| Stream anchor | Snap 128 m / hysteresis 512 m on the great-circle sub-point distance; ENU-tangent snap frame. | ACTIVE (monolithic coordinator era; chunk window recomputes per frame) | REDESIGN - v1 kept both mechanisms |
| Window AGL deadband | Streaming window enters below 10 km AGL, exits above 14 km; dedicated diagnostics branch. | ACTIVE | KEEP |

## 10. UI / HUD / overlays / debug visualization

| Feature | Behavior | Status | v2 rec |
| --- | --- | --- | --- |
| F3 debug overlay | GDI atlas + GL quad batch; mode tag, pose, AGL/MSL, chunk accounting verdict, rates, DEM live line, walk line, version suffix (gate + git hash + config). | ACTIVE | KEEP; v2 must single-source every field |
| Debug view modes | Face tint + wireframe (M), LOD palette (M), tier tint + chunk borders, magenta clear hole test, depth-precision probe one-shot. | DEBUG-ONLY | KEEP as v2 debug draws |
| Logging | One macro, "[viewer] subsystem:" prefixes; 2 Hz interactive lines; bench stdout kept byte-stable and interactive-only lines excluded. | ACTIVE | KEEP the discipline; make it a v2 contract |
| Version string | Configure-time git hash + manual gate constant in F3 line 1 and window title; bench title stays version-free. | ACTIVE | KEEP idea; automate both fields |

## 11. CLI / configuration surface

72 parsed tokens (verified). Full matrix in docs/handoff/CLI_AND_LAUNCH.md
(authoritative and current as of Gate 76 recount). Categorized summary:

### Core user-facing
--globe, --globe-lod, --globe-vox-stream, --globe-vox-stream-radius,
--globe-walk, --globe-caves, --globe-cam, --globe-fly-speed, --globe-atmo,
--globe-biome, --globe-sun-az-el, --globe-lookdev, --globe-dem-overlay,
--globe-dem-blend-frac, --globe-raw-dem, --globe-dem-live,
--globe-dem-frozen, --auto-download-dem, --cache-dir, --load-grid,
--grid-lod, --grid-crs, --biome-file, --cell-size, --max-fps, --fog,
--fog-visibility-m, --color-mode, --globe-vox-tier-tint, --help,
--no-mouse-capture.

### Diagnostics / capture / bench
--benchmark-seconds, --benchmark-out, --bench-screenshot-dir,
--bench-lookback, --bench-cam, --bench-trace-csv, --bench-width,
--bench-height, --globe-vox-stream-bench, --globe-vox-stream-reentry,
--globe-vox-shot-at, --globe-vox-stream-wait, --globe-depth-probe,
--globe-clear-magenta, --globe-debug-faces, --globe-lod-debug,
--globe-depth-mode. Plus env-only gates: POLANA_GATE79_DIAG (CSV trace),
POLANA_GATE81_MEM (memory sampler, uncommitted).

### Legacy / redundant / should-drop (with why)
- --globe-vox-stream-snap, --globe-vox-stream-hysteresis: parsed, VALIDATED,
  and UNUSED by the chunk window since Gate 71 (legacy knobs for the
  monolithic coordinator). Pure trap surface.
- --globe-voxel-patch (+ --globe-voxel-anchor/-radius/-size/-tiers/-no-trees):
  the monolithic family is superseded by streaming yet remains a REQUIRED
  prerequisite for --globe-vox-stream - a duplicated-mode tax that forced
  divergent constants (boulder trigger) and misleading bench fields.
- --bench-cam: flat-mode ENU pose, SILENTLY IGNORED in globe mode (Gate 79
  finding: a repro ran the wrong 18,000 km pose because of this). Lying flag.
- --globe-depth-mode legacy24/reversed-z variants: the legacy fallback lost
  its activation path in Gate 49b; GPU behavior never re-probed.
- --tile-lod/-x/-y/-crs: flat single-tile selection; partial sets silently
  fall back to a default tile.
- --voxel-bubble, --voxel-radius-chunks, --voxel-size-m, --lod-ring*:
  flat-mode family, logged-skipped in globe mode.
- --globe-subdiv: static-face subdivision, superseded by --globe-lod.
- Historical lies (fixed, but instructive): the 2 Hz fly-state line quoted
  fly speed while walking until Gate 79 E2; "voxel worker pool: N threads"
  names the FLAT ring pool, not the chunk stream.

### Hotkeys
WASD/Space/Ctrl/Shift (move), wheel (fly speed; no-op while walking),
LMB/RMB look, F wireframe, G fog, C color, R reset, V bubble (flat),
[ ] radius/window-N, - = voxel size (flat), M debug cycle, F3 overlay,
F5 fly/walk toggle, F6 atmo, F7 biome, F8/F9 lookdev, 1-6 presets,
Alt mouse lock, Esc quit. Under benchmark: all input dropped.

## 12. Benchmark, capture, and automated verification

| Capability | What it verifies | Status / blind spot |
| --- | --- | --- |
| 37 ctest suites | Math, cache, mesher, lattice seams, DEM precedence, downloader vs fake fetcher, query identity (45 chunks / 46,080 columns), walk physics replays, accounting identities, byte-identity goldens, profiling inertness. | Strong; but see blind spots below |
| Bench harness (run_bench*.ps1, JSON out) | Frame-time percentiles, tri/draw counters, drift; flat parity baseline JSON. | Pre-Gate-35 numbers were FICTION (bad camera, VSync); schema still carries dead monolithic fields in chunk mode |
| Deterministic bench flights (hops/reentry) | Reproducible camera paths, worst-frame capture. | bench_g70 hop/reentry worst frames carried as known gaps |
| BMP screenshot + magenta hole tests | Pixel capture at time S; hole diagnosis. | Manual analysis; no automated pixel assertions |
| Gate 80 quiescent capture harness | Non-bench pose captures after 10 quiescent frames; closed-loop walk/jump repro with moved/cleared flags. | ACTIVE (newest capture tooling) |
| diff_shots / contact_sheet / metrics_tool | Shot differencing, board metrics. | Tooling only |

Blind spots where tests passed while visuals were broken: the F3 overlay was
verified by string math only (no headless GL pixel gate); Gate 78 goldens were
first captured with ZERO decorations while green; Gate 60's index-concat bug
drew chunk 0's span everywhere until a magenta diagnosis; Gate 71's seam
shelves/walls/cracks passed every suite until playtest; Gate 34/35 bench
numbers were garbage while "passing". Rule for v2: no visual feature ships
without a human-checked capture scenario (see 04 file).

## 13. Multiplayer-ready sim contracts (never wired)

| Feature | Behavior | Status | v2 rec |
| --- | --- | --- | --- |
| sim_replication / sim_inventory / sim_combat / sim_voxel_edit | Header-only contracts: envelopes, snapshots, 36-slot inventory rules, damage pipeline, edit command validation. No runtime, no transport, no wired edit surface. | LEGACY/DEAD (contract-level only; sim_voxel_edit has zero production callers) | DEFER - v2 should re-derive from the research doc's decision ledger, not inherit these shapes |

## 14. Tooling and pipeline (repo-external value)

- Python prep scripts (uv + rasterio): DEM pyramid/grid/Clamp/biome prep -
  ACTIVE, reusable concept for v2 asset pipeline.
- Progress board + stoplight + metrics + serve_board: gate-process tooling -
  DEBUG-ONLY for v1 process; some board wordings ("pancake", "28.5 ms") had
  no on-disk source (Gate 65/66 finding) - do not trust generated boards.
- Ingest CLI (.plc1 writer, synthetic DEM fallback): ACTIVE, superseded in
  practice by the Python pipeline + live Terrarium path.
