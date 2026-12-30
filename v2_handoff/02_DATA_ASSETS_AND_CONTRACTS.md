# 02 - Data Assets and Contracts

All on-disk counts below were VERIFIED by direct directory counts on
2026-12-31 unless tagged otherwise. Where docs disagree with disk, the disk
number wins and the contradiction is called out.

## 1. On-disk assets v2 can consume untouched

### Cache dirs (.plc1 tile caches + manifest.json)
| Path | Verified contents (2026-12-31) | Notes |
| --- | --- | --- |
| data/cache | 46 files: Brasov/Rasnov local tiles (l0-l2, l2 2x2, l3 6x6), biome_grid_l3_c4326.plb1, manifest.json | v1 default --cache-dir; flat-mode legacy |
| data/cache_earth | 65 files: 8x8 l5 c4326 Earth atlas (64 tiles, each 112x112 float32 samples) + manifest.json | The globe base atlas; --globe requires exactly this verified grid |
| data/cache_earth_z5 | 2 files: single l5 global Web Mercator tile + manifest | Gate 55 alternative base with --globe-lod |
| data/cache_hires | 4 files: Brasov z13 l4 tile, l4 biome .plb1, dem_brasov_z13.f32, manifest | Flat hi-res bench workload |
| data/cache_romania | 65 files: 8x8 l4 Romania tiles + manifest | Regional |
| data/cache_py_z6_eu, cache_py_z8_ro, cache_py_z10_carp | Python-prepared regional caches | Present on disk; contents not re-audited this teardown |

### Raw sources (data/raw/)
- data/raw/terrarium: 1840 PNGs verified 2026-12-31, named
  z{z}_x{x}_y{y}.png. Per-zoom counts: z3 = 64, z5 = 1024 (full global
  32x32), z6 = 49, z8 = 214, z9 = 36, z10 = 88, z11 = 159, z12 = 81,
  z13 = 125 (Brasov-window batches).
  CONTRADICTION (recurring): docs quote 1362 (CONTRACTS, Gate 72-era),
  1743 with z13 = 125 (CLI_AND_LAUNCH, Gate 76-era), all on 2026-12-29.
  Root cause: --globe-dem-live grows this dir with NO eviction (Gate 72 D6
  was documented-only). Any doc number for this dir is stale within hours;
  only count disk.
- data/raw/earth, data/raw/grid, data/raw/romania, data/raw/romania_clamped,
  data/raw/worldcover: .f32 height grids + ESA WorldCover tif; inputs to
  scripts/prepare_*.py and the ingest CLI.
- data/raw/*.f32: rasnov grids (rasnov_256, rasnov_l2_x{0,1}_y{0,1}).

### Configs
- configs/lookdev_default.json, lookdev_g57_tuned.json, lookdev_user_v1.json:
  lookdev schema v1 presets; strict validation with clamped ranges; F8
  hot-reload. v2-reusable as a config-driven look contract.

### Formats (verified in source headers where noted)
- .plc1 tile cache: magic "PLC1" + version-1 header, float32 heights +
  uint8 material ids + checksum; manifest.json per cache dir (CRS, bounds,
  source versions, checksums, schema version).
- .plb1 biome mask: magic 0x31424C50, version 1, 56-byte header, row-0-south
  layout (tests assert round-trip + corruption rejection).
- Terrarium PNG encoding (verified src/geo/terrarium_overlay.hpp): meters =
  R*256 + G + B/256 - 32768; R,G integer meters, B the 1/256 fraction;
  range about [-32768, +32767.996]; nodata sentinel -32768.0 m; tiles are
  256x256 (wrong-size corrupt tiles are non-fatal); Web Mercator XYZ with y
  growing south; latitude clamp 85.05112878; zoom domain [1,15] for DEM use.
- Source URL template: AWS elevation-tiles-prod terrarium {z}/{x}/{y}.png.

## 2. Coordinate frames, units, precision, depth

- Canonical planetary state: WGS84 constants in one core header; positions in
  double ECEF or (lon_deg, lat_deg, alt_msl); NEVER global float world
  positions (SPEC invariant, honored in the globe path).
- Earth radius constant: 6,371,000 m (verified in cube_sphere.hpp).
- Local render frames: ENU tangent (or rebased ECEF float) uploaded per
  frame/sector; flat app rebases floating origin at a 1000 m threshold
  (flat only; the rebase counter is still pending).
- Shader-side planet fit: tangent-plane curvature drop with a 1/(2R)
  coefficient (verified in viewer_shaders.cpp) plus anchor MSL phase;
  ECEF positions use a hi/lo float split in the DS-RTE path (single-float
  ECEF error 0.683 m vs 5.6e-9 m with the split - Gate 49 measurement).
- Vertical datum: absolute MSL everywhere; voxel gz quantization is
  floor(h_msl / v0) ABSOLUTE (never chunk-local); chunk vertex z origin ==
  corner MSL. This is the watertight-seam rule.
- Depth convention: reversed-Z 32-bit preferred; near plane tracks AGL with
  hysteresis (enter/exit 256 m band, 64 m buckets, near clamp 0.1-1000 m);
  glClipControl probed at runtime with spec constants; default origin is
  LOWER_LEFT and must be restored after blits (Gate 50 lesson).
- Pitch convention: single FPS convention (0 horizon, -89 nadir, +89
  zenith); legacy numbers converted once at the CLI boundary.
- Walk altitude: feet rest on the QUANTIZED mesh face (top_gz + 1) * v0;
  the F3 AGL readout is eye-datum above the last resolved ground face
  (airborne retains the last face).

## 3. DEM precedence and sampling contracts (the truth pipeline)

Strict order, verified in docs + source-cited behavior; all readers must use
the SAME order (this was an explicit invariant):
1. Live Terrarium tiles: highest covering zoom wins; per-tile nodata falls
   through; NO feather between Terrarium zooms; NEVER max() with anything.
2. Raw sparse set (Gate 73): interleaved by meters-per-pixel order (finest
   first) among frozen overlay layers; coarser fallback only from tiles
   PRESENT in the set (no synthesized parents - G73-D1 caveat).
3. Frozen overlays (.plc1 dirs): verified layers with an edge feather blend
   fraction (default 0.05, clamp 0-0.25).
4. Base atlas last.
Readers of elevation data (all must match the writers' precedence): chunk
builder (one live snapshot per build), walk/query service (one snapshot per
burst), floor clamp, AGL sampling, surface tracker. The LOD macro-mesh path
and the monolithic patch builder stay FROZEN (startup stack only) - a known
asymmetry: live DEM does not refresh the macro mesh.

Other contracts:
- Offline/non-blocking: zero network in the render/sim loop; the single
  downloader worker serves pre-fetch and live mode; missing tiles are
  non-fatal nodata holes; bench runs never start the worker.
- Atomic writes: .tmp plus single-step replace-exist (MoveFileExW on
  Windows), bounded retries, target intact on failure; no reader ever sees a
  half-written tile.
- Caps (coded constants vs observed): live tiles max 128 (~32 MiB
  float32) with farthest-first eviction; raw sparse max 512 (~128 MiB);
  request queue 64 (drops counted), completion queue 64 (backpressure,
  NEVER drop-oldest); per-tile failure cooldown 45 s; live zoom clamp
  [8,13]; merge/invalidate flush window 250 ms; decode budget 3 tiles/frame;
  retire queue 2048 entries / 64 MiB; stale-box history 4096 (~160 KiB);
  mosaic caps 1024 tiles / 64 Mi px (z5 global mosaic saturates both).
  Observed z5 = 1024 PNGs is exactly at the mosaic cap - any second global
  zoom would evict.
- Determinism tie-breaks: sparse keep-order is z-descending with finer-tile
  wins at distance ties; eviction is farthest-first from the union-bbox
  center; chunk cache keyed (tier, cx, cz) with a deterministic-failure key
  set.
- Thread/revision boundaries: frozen stack is immutable post-freeze; the
  live set publishes an immutable shared snapshot (tiles shared, never
  copied) mutated on the main thread only; workers take ONE snapshot per
  build/burst; streamer cache and wanted sets are main-thread only; GL
  objects are host-owned, never touched by workers; gameplay/sim state is
  main-loop only.
- Invalidations: scoped per-tile rects with a one-texel margin; staleness is
  bounds-aware (rect overlap vs a newer stamp), NEVER global revision
  equality; accounting identities I1/I2/I3 must close at quiescence.

## 4. Measured hardware/performance envelope (v1 reports, Release)

What was fast (Gate 79 Phase D/E measurements):
- CPU render submission: p50 ~0.4-0.5 ms/frame at bench poses; per-phase
  lod 0.14-0.17 ms (largest), vox 0.09, overlay ~0, swap ~0.02, residual
  ~0.15 ms. GPU is async; the app is CPU-submission-bound, not GPU-bound.
- Streaming steady state after Gate 79: poll ~0.17 ms, upload path
  negligible; cold fill of the repro window ~2 s with the worker pool
  (vs ~20 s single-worker); frame max 15.1 ms; N=10 worst frame 13.74 ms.
- fps at fixed Brasov pose: 2540 (N=2) / 1961 (N=4) / 874 (N=10) p50-class.

What actually bottlenecked:
- Chunk BUILD is predicate/mesh-bound: caves OFF ~4.5-5 ms/chunk, caves ON
  ~54-62 ms/chunk (mesh ~98% of build; the cave noise predicate dominates);
  wall throughput scales with the pool (clamp(hw/2, 2, 12)), per-chunk
  build_ms rises under parallel memory-bandwidth contention (documented,
  not a regression).
- DEM live decode: <= 3 tiles/frame at ~3 ms; the 250 ms merge pump and
  2 Hz request cadence keep it off the critical path.
- Memory: VRAM 134-700 MiB across poses (caves-ON N=4 ~908 MiB); app-side
  tracked containers 137-163 MiB at N=10.
- UNRESOLVED at teardown (Gate 81 Phase A finding): at N=10 settle, private
  commit ~11.6 GiB with only ~137 MiB tracked; it collapses to 0.8-6.0 GiB
  during sustained flight at unchanged VRAM and recovers at settle -
  attributed to heap-segment reclaim and GL driver host memory, NOT app
  containers and NOT a leak; a user-run VMMap heap split is the recommended
  next step. Session-level drift C_fresh vs A passed (0.55%).
- Historical hitch classes now fixed: head-of-line upload block (frame max
  115.9 -> 15.1 ms), ready-list deep copy (20.6 -> 0.003 ms), N=10 cold-fill
  hitch 148.89 -> 9.93 ms.
