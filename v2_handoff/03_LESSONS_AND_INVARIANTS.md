# 03 - Lessons and Invariants (highest-value document for v2)

Sources: CHANGELOG.md gate history (Gates 13-80, 2026-12-26 to 2026-12-29),
build/gate39-81 reports, docs/handoff snapshots, the untracked deep-research
report, and direct source spot-checks. Everything below is either cited to a
gate or verified in-repo this teardown.

## 1. Recurring bug classes and root causes

### 1.1 Lattice / snapping / ULP math
- Equivalent-but-not-identical formulas: re-deriving a column center as
  (kcol + 0.5)*dlon instead of the builder's cell-form expression flipped
  floor() at exact lattice boundaries and moved a sample a full column
  (Gate 74). Root cause: floating-point association, not algebra.
- Row-vs-column snap errors: latitude snap using the neighbor ROW center
  instead of neighbor COLUMN centers raised shelves up to 256 m at tier 4;
  per-row cos(lat) made longitude phase row-dependent (~10-14 m drift per
  row) - fixed by phase-locking to a single fixed 45-deg reference cos
  (Gate 71).
- Vertical phase: floor-quantized vertex z origin produced per-chunk 1 m
  vertical steps; fixed by vertex z origin == corner MSL with absolute gz
  (Gate 70).
- Center-rule arithmetic: super-chunk center computed per-cell instead of
  per-span (21.6 km error, Gate 34); off-by-one floor division at exact
  negative multiples (Gate 38); dedup key mixing chunk-LOCAL slot with
  GLOBAL chunk index so trees stamped nothing (Gate 71).
- Tier assignment by center rule dropped band-edge cells; fixed by the
  band-intersection (area) rule (Gate 70).
- Class rule: any re-derivation must mirror the ORIGINAL expression tree
  bit-for-bit; boundaries (floor(), quantization, exact multiples) are where
  ULP flips bite.

### 1.2 Seam cracks / interpenetration
- Hairlines at stitched borders (fixed by snapping all three position
  components + averaged normals, Gate 13); rasterizer T-junction gaps between
  greedy strips (edge overlap + cutout margin, Gate 40); 2:1 T-junction
  crescent gaps (edge-mask + midpoint snapping, Gate 53); terrain
  interpenetrating flat ring tops (polygon-offset factor/units alignment,
  Gates 40-43, G-A1); over-widened terrain cutout opening sky gaps
  (Gate 32b); circular-vs-square radius tests leaving radial gaps
  (Gate 32c/43).
- Carried, never fixed: the ~7 px foothill slope-step magenta crack class
  (since Gate 63; deferred to a mesher-focused gate because fixing it moves
  Gate-62-verified pixels).

### 1.3 Handle / cache / accounting leaks
- GL deleted without erasing the epoch bookkeeping entry -> vacated chunks
  neither drawn nor rebuildable (Gate 38); epoch maps growing monotonically
  (G-A2); element bindings are VAO state - binding an EBO before its VAO
  crashed (Gate 63).
- Tree-orphan GL leak when a retired key re-entered the wanted set ->
  deactivation sweep deleting ALL GL entries plus a generation guard
  (Gate 73); upload-overwrite guard for retired-key re-entry (Gate 71).
- Silent Built-state cache losses uncounted (retire sweep, inactive
  hard-clear, defensive evict) -> explicit buckets + I1/I2/I3 identities so
  "acct ok" became a machine-checkable truth signal (Gates 73/78/79).

### 1.4 Stale async / races / starvation
- FIFO queue starvation and unbounded enqueues in the flat ring streamer
  (fixed with radial sort, budgets, dual-priority queues, Gates 32c-e).
- Global-revision-equality invalidation starved rebuilds under continuous
  live-DEM merges (1938 -> 72 surviving chunks) - fixed by scoped rects +
  bounds-aware stale-box intersection (Gate 73).
- Head-of-line upload block: one oversize chunk over the 4 MiB per-frame cap
  at ready-list index 0 broke the upload loop EVERY frame; 69 chunks stuck
  Built-unuploaded for a 150 s repro while accounting printed "acct ok"
  (Gate 79 E1). Root cause: a stall guard implemented as a rejection.
- Per-frame ready-list deep copy under the handoff mutex made poll cost the
  frame (20.6 of 20.84 ms) - fixed with metadata-only events + one-shot
  payload pulls (Gate 79 B1b).
- ONE chunk-stream worker coupled build rate to frame rate (Gate 79 E2);
  worker params read outside the pop lock raced set_radius_chunks (fixed
  Gate 78 D6a); missing condition-variable notification and drop-oldest
  completion handling in the downloader (Gate 72); posted-but-discarded
  completions between hard-clear and next poll vanished from accounting
  (pre-existing, surfaced by the Gate 79 pool, fixed there).
- Exit paths that skipped thread-pool joins aborted at static destruction
  (Debug modal CRT dialog, Release 0xC0000409) - every quit path must join
  every pool (Gate 80).

### 1.5 Telemetry lying / doc drift
- Bench numbers were fiction before Gate 35 (camera 11 km outside the tile
  coverage, VSync on, auto-sized cells, biome mode never activated); ~99%
  of T2 triangles were garbage z=0 quads in an early bench (Gate 34).
- Quoted values that were wrong by construction: anchor_gen advanced every
  frame while stationary; outer span quoted a cell short per side and
  disagreed across three UI sites; chunks_total printed 0 in chunk mode
  (Gate 71); overdraw ratio 58,650x (whole-run sum vs one frame, Gate 39);
  upload_kb always 0 (counters reset before read, Gate 39); fly-state line
  quoted wheel-scaled fly speed while walking until Gate 79 E2; "voxel
  worker pool: N threads" names the FLAT ring pool, not the chunk stream
  (Gate 79 clarification).
- Data-dir doc drift: raw/terrarium counts quoted 1362 then 1743 within one
  day because live DEM grows the dir with no eviction (verified 1840 on
  2026-12-31). QWEN.md's "28 suites / 70 flags" is stale (37 / 72 verified).
- Class rule: every telemetry field must be traced to a live value at
  write time; generated boards/reports must cite on-disk sources (two board
  wordings had no source at all, Gate 65/66).

### 1.6 Determinism mismatches (Debug vs Release, worker counts)
- The monolithic globe_voxel_patch "Brasov 1 vs 16 workers" check fails
  Release-only, reproducibly, carried unroot-caused from before Gate 71
  through Gate 81 - the canonical "do not conflate with new regressions"
  item.
- A determinism test memcmp'd WalkState INCLUDING indeterminate padding;
  the Release verdict flipped purely from codegen perturbation (Gate 76).
  Never memcmp struct padding.
- GLSL literal-to-uniform rewrites left +/-1 LSB FMA-contraction bands on
  some poses (Gate 57) - parity gates needed a documented tolerance.
- Stale MSVC intermediates produced link errors and a test segfault that
  looked like source bugs (Gates 73/75/76); per-target --clean-first under
  the VS generator wipes the ENTIRE output dir (Gate 76).

### 1.7 Silent decoration / feature drops
- Trees stamped nothing when the dedup key mixed local/global indices
  (Gate 71); slope-gate tree-strip drops and tree pops found only by
  playtest (Gate 63); Gate 78 goldens were first captured with ZERO
  decorations (per-cell chance + corridor carve) while the suite was green;
  biome mode was hotkey-only for years before a flag existed (pre-Gate 36);
  the tree crown stride 2^(t-1) left empty 1 m layers - the barcode/pancake
  look - until Gate 80 T2.

### 1.8 Missing floor clamps / navigation traps
- Free-fly floor clamp (MSL >= surface + 2 m, live-first) is load-bearing;
  walk must BYPASS the fly move path entirely, never clamp against walk
  state (approved Gate 75 stop-gate).
- --bench-cam is flat-mode ENU and silently ignored in globe mode - a Gate
  79 repro ran the wrong 18,000 km pose because of it.
- Legacy pitch numbers survive in --globe-cam/presets with CLI-boundary
  conversion; the wheel changed from altitude zoom (Gate 48) to fly speed
  (Gate 67) - silent control-meaning changes are UX bugs.

### 1.9 Test-design bugs (the harness lied more than once)
- Numerous "engine bugs" were harness bugs caught on first run: far-away
  query camera corrupting seam probes (Gate 77), buffered jump holding
  Space 90 ticks (Gate 75), anchor snap measured against a stale basis
  (Gate 67), smoothstep peak on an integer tier index (Gate 62), gradient
  from quantized deltas (Gate 61), BMP R/B swap in pixel analysis (Gate 39),
  a repro script's own tile-index typo mistaken for a sampler bug (Gate 40).
- Hand-count errors read as leaks ("+1 resident chunk" was 121 == 121,
  Gate 71); suspected sky "pockets" were canopy sky (Gate 61); the Gate 80
  T1 step-face hole was NOT reproducible over 20 oracle runs despite
  earlier reports - left unresolved with a mixed-revision hypothesis.

### 1.10 Precision / scale
- float32 ULP of 1-2 m at Earth scale broke view-matrix cancellation, tile
  offsets, and sampler inputs (Gates 18/44/45/46/54) - fixed by double
  basis/offsets/samplers; ECEF needs a hi/lo float split for shader
  positions (Gate 49).
- The 0.0 no-coverage sentinel risked phantom z=0 surfaces at Earth scale -
  replaced by an explicit coverage bit (Gate 44).

## 2. v2 Invariants (MUST always hold; each is testable)

Format: invariant / what breaks if violated / automatic test / human check.

1. INV-01 Canonical planetary coordinates are double (ECEF or geodetic);
   float only inside rebased local render frames. Breaks: 1-2 m ULP jitter,
   view-matrix cancellation. Test: geodetic-ECEF round-trip error bounds at
   global scale + long-flight drift assertion. Human: yes, far poses.
2. INV-02 Any re-derivation of lattice/lattice-cell math uses the builder's
   original expression tree verbatim. Breaks: ULP flips at boundaries move
   samples a full column. Test: cross-component identity over dense boundary
   grids (the Gate 74 pattern). Human: no.
3. INV-03 Queried occupancy == meshed occupancy, by construction (shared
   pure rules, re-derived, never read from the mesh cache). Breaks:
   collision/visual desync at seams. Test: per-chunk voxel-vs-query identity
   over built chunks. Human: spot-check seam walking.
4. INV-04 Vertical quantization is absolute MSL; chunk vertex z origin ==
   corner MSL. Breaks: 1 m per-chunk vertical steps. Test: adjacent-chunk
   edge height delta == 0. Human: no.
5. INV-05 One fixed reference cos for longitude phase across all tiers
   (phase-locked lattice). Breaks: row-dependent shear, seam walls. Test:
   longitude-phase drift per row bounded to 0. Human: no.
6. INV-06 Elevation sampling is live-first with nodata fall-through;
   NEVER max() across sources; no inter-zoom feather. Breaks: floating floor
   clamps, blended double-heights. Test: precedence ladder over synthetic
   multi-source columns. Human: yes at merge fronts.
7. INV-07 Missing/corrupt data degrades loudly and deterministically (stub
   or documented hole); never aborts, never fabricates ground. Breaks:
   crashes and phantom terrain. Test: coverage-hole and corrupt-file suites.
   Human: no.
8. INV-08 Tile writes are single-step atomic replaces; readers never see
   partial files. Breaks: torn reads under live streaming. Test: concurrent
   reader during replace. Human: no.
9. INV-09 Every bounded cache/queue has a deterministic eviction order and
   a tie-break; caps are coded constants compared against observed disk
   counts in reports. Breaks: nondeterminism, silent overshoot. Test: cap +
   tie-break ordering tests. Human: no.
10. INV-10 Streaming accounting identities (posted = built + dropped;
    built = uploaded + pending-loss + unuploaded; uploaded = resident +
    evicted + retired + replaced) close EXACTLY at quiescence; every silent
    loss path has a bucket. Breaks: leaks hide behind "acct ok". Test:
    window-reversal + deactivation + failure-injection suites. Human: no.
11. INV-11 Invalidation is scoped and bounds-aware; NEVER global revision
    equality. Breaks: rebuild starvation under continuous data pushes.
    Test: merge-under-load survival counts. Human: no.
12. INV-12 Per-frame upload budgets are STALL GUARDS: an item over budget
    uploads alone at an empty budget; the queue never blocks at index 0.
    Breaks: permanent head-of-line stalls. Test: oversize-at-head injection.
    Human: no.
13. INV-13 Multi-worker builders are byte-identical for any worker count;
    compares are field-wise, NEVER memcmp over padding. Breaks: Release-only
    phantom nondeterminism. Test: 1-vs-N goldens in Debug AND Release.
    Human: no.
14. INV-14 Default-OFF features produce byte-identical output to pre-feature
    builds; benchmark stdout is byte-stable; interactive-only logs are
    excluded from bench. Breaks: parity baselines become meaningless.
    Test: flag-OFF parity + bench stdout hash. Human: no.
15. INV-15 Zero network in render/sim loops; one background fetch worker
    serves all DEM fetching; bench runs never start it. Breaks: frame hitches
    and bench contamination. Test: fake-fetcher injection + bench-inert log
    assertions. Human: no.
16. INV-16 Every quit path joins every thread pool before static
    destruction. Breaks: exit aborts/modal dialogs. Test: exit-code 0 in
    both configs from every quit path. Human: no.
17. INV-17 GL objects are created/destroyed only on the owning main thread;
    element buffers bind after their VAO. Breaks: crashes and orphan handles.
    Test: create/delete pairing counters (the Gate 81 pattern). Human: no.
18. INV-18 Every telemetry field is traced to a live value at emission;
    stale/reset/foreign-pool values are forbidden; doc-quoted data counts
    come from disk scans, never from memory. Breaks: lying dashboards.
    Test: field-source assertions + idle-decay checks. Human: spot-check.
19. INV-19 World-field functions (caves, noise) are pure functions of ECEF
    meter positions + quantized inputs; no lat/lon space, no RNG state, no
    generator. Breaks: pole/seam anisotropy, worker-count variance. Test:
    pole/antimeridian isotropy + 1-vs-16 identity. Human: cave interiors.
20. INV-20 The fly floor clamp (MSL >= surface + margin) applies only to the
    fly path; walk state is never clamped by it; walk never fabricates
    ground when uncovered. Breaks: sinking walkers, clamped flights.
    Test: clamp-vs-walk isolation + degrade tests. Human: yes.
21. INV-21 One pitch/heading convention end-to-end; legacy inputs converted
    exactly once at the input boundary. Breaks: control-meaning drift.
    Test: conversion round-trip. Human: yes (feel).
22. INV-22 Camera-relative structures (tier bands, decor scatter, corridors)
    carry a BOUNDED, DOCUMENTED staleness residual; transitions write at
    frame boundaries only. Breaks: mid-frame torn params, pop-in walls.
    Test: transition-write counting + residual bound. Human: yes at band
    edges during flight.
23. INV-23 Derived constants are derived (jump impulse from gravity and
    height; cell widths from latitude; bedrock bands from v0) - never
    hardcoded duplicates. Breaks: tuning drift across files. Test: constant
    cross-checks. Human: no.
24. INV-24 ASCII-only files, no BOM, zero warnings under strict flags, no
    exceptions - enforced by scan in CI-like tooling. Breaks: the recurring
    .ps1 BOM class and portability. Test: byte scan. Human: no.

## 3. Architectural dead ends / do not repeat

- Dual voxel builders: the monolithic tangent patch was superseded by chunk
  streaming but kept alive as a REQUIRED prerequisite flag, forcing divergent
  constants (two boulder triggers), dead bench fields, and a carried
  Release-only determinism failure. One world-building path only.
- Dual app modes: flat bubble/ring/tile-grid mode coexisted with the globe
  for 40+ gates, doubling flag surface, bench semantics (--bench-cam), and
  log noise. One mode, or make the second a separate demo binary.
- Global-revision invalidation (superseded by scoped rects).
- Deep-copying large ready payloads under a mutex per frame (metadata +
  one-shot pulls instead).
- A single build worker sharing fate with the frame loop (pool + independent
  queues instead).
- Legacy pitch convention kept as a live input format (convert at boundary).
- Snap/hysteresis CLI knobs kept "for compatibility" while unused.
- 0.0 as a data sentinel; memcmp-based determinism; per-target clean-first
  under a multi-config generator; generated progress boards quoting
  unsourced numbers.
- Docs-as-truth for volatile data: any figure about data/ or perf must be
  regenerated, never copied forward between handoff files.

## 4. Open bugs / caveats at teardown (2026-12-31)

- Gate 81 PAUSED: N=10 settle-level ~11.5 GiB unaccounted private commit
  (heap-segment/GL-driver hypothesis; VMMap split recommended; Phase B
  capped only with approval).
- Gate 80 T1 observed step-face hole: NOT reproduced by the 20-run oracle;
  mixed-revision hypothesis; parked as Gate 82.
- Tier-4/z13 halo-gap defect: found by inspection only; fix + test churn
  deferred with Gate 82.
- T3 radial windows + Bayer crossfade: parked as Gate 83.
- ~7 px foothill slope-step crack class: pre-existing, mesher-gate work.
- Release-only globe_voxel_patch 1-vs-16 determinism: carried, unroot-caused.
- Idle walk sub-point drift (0.8 m observed at Gate 77; ~250 m class in
  earlier logs): pre-existing, unexplained.
- bench_g70 hops/reentry worst frames (140.8 / 359.2 ms; fallback_draws
  120): carried bench gaps.
- Bench JSON lacks per-chunk streaming counters; monolithic fields read 0.
- G73-D1: coarse fallback only from tiles present in the raw set (no
  synthesized parents); inherited by query fallback.
- Walk missing: wall slide, water physics, tick interpolation; crouch
  capsule height declared but unread by physics.
- --globe-vox-stream-wait missing from printed usage (report-only fix).
- Cave interiors unlit (baked AO placeholder); floating trees after dig
  (dig itself unimplemented); CONTRACTS.md over its own soft cap.
