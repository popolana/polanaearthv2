# 04 - v2 Scope and Drop List (standalone full C++, design-agnostic)

v2 is a from-scratch standalone full-C++ application. Nothing here locks a
third-party library, graphics API, or windowing system; every recommendation
states requirements and trade-offs only.

## Tier A - Core Vertical Slice / MVP foundation

Goal: a truthful planet + DEM + voxel-streaming core with the invariants of
03_LESSONS built in from day one, verified headlessly before any pixels.

1. Pure math/geo core: WGS84 constants, geodetic/ECEF in double, cube-sphere
   basis, ENU tangent frames, pitch/yaw conventions (INV-01, INV-21).
2. DEM truth pipeline: ONE precedence ladder (live-first, nodata
   fall-through, frozen overlays, base atlas), explicit coverage bit,
   atomic tile writes, bounded caches with deterministic eviction
   (INV-06..09). Reuse v1's on-disk assets untouched (02 file, Section 1).
3. Voxel world rules: absolute-MSL gz quantization, phase-locked tier
   lattice with one reference cos, band-intersection tier rule, column
   surface/bottom rules, shared pure surface/decoration primitives
   (INV-02..05, INV-23).
4. World query service re-deriving occupancy from the same rules as the
   builder - the queried==meshed identity as a permanent test, not a gate
   milestone (INV-03).
5. Chunk streaming planner: camera-relative window, nearest-first,
   stall-guard upload budgets, scoped bounds-aware invalidation, retire
   queue, and accounting identities with a machine-checkable verdict
   (INV-10..12). Worker pool with 1-vs-N byte identity from the first
   commit (INV-13).
6. Headless deterministic build: greedy face-culled mesher with baked AO,
   golden-hash tests for every builder path, no GL dependency anywhere in
   this tier.
7. Verification harness: the ctest-style suite layout, ASCII/BOM scan,
   zero-warning strict builds, exit-code-clean process lifecycle
   (INV-16, INV-24), and bench JSON whose schema describes ONLY the real
   path.

Exit criterion for Tier A: all invariants green headlessly, cold-fill and
steady-state streaming measured, accounting verdict exact under
window-reversal and failure injection.

## Tier B - Full feature parity (once Tier A is clean)

1. Render/window shell: globe macro LOD (quadtree), chunk drawing with
   frustum cull, curvature-correct shader placement, reversed-Z with AGL
   near-plane hysteresis, atmosphere/sky/sun, fog, lookdev config file with
   hot reload (KEEP list from 01).
2. Camera and navigation: free-fly with floor clamp, FPS-pitch mouse look,
   presets, AGL enter/exit deadband, single pitch convention.
3. Grounded walk: fixed-tick controller, quantized-face grounding, derived
   jump impulse, coyote/jump-buffer, soft pole wall, climb-rate correction,
   degrade-never-fabricate, decoration collision through the shared
   primitives, fly/walk toggle with explicit-seed handoff (INV-20, INV-22).
4. Live DEM streaming + one background fetch worker + pre-fetch; the whole
   precedence/caps/backpressure/atomicity contract set.
5. Biome mask + surface materials + decorations (trees/boulders/tufts) with
   the shared scatter/query primitives and v0-stride-1 crown contiguity.
6. Underground: absolute-MSL bedrock floor + pure ECEF cave predicate
   shared by builder and query; budget the predicate cost deliberately
   (v1 paid ~50 ms/chunk - a v2 target should be stated before implementing).
7. F3-style overlay + structured logging with the telemetry truth invariant
   (INV-18) and bench-stable stdout (INV-14).
8. Capture/bench tooling: deterministic flights, quiescent-triggered
   screenshot capture, shot differencing, worst-frame attribution.

## Tier C - Later / nice-to-have

- Dig/build with canonical world-cell addressing (tier-0 cell + absolute gz),
  per-cell invalid rects with a dedicated accounting bucket, .pvl1-style
  atomic persistence, integer tick-credited edit budgets, bounded undo ring
  (the research doc's D-77 ledger is the seed; nothing was ever wired in v1).
- Inventory/combat contracts, then replication: state-sync first, trust
  inputs never positions, transport on its own thread with queues,
  prediction/rollback only after the fixed tick is proven.
- Cave lighting, water physics, wall slide, render interpolation, compact
  vertex format, globe-LOD-pass optimization, progress-board-style tooling.

## Drop list (leave behind permanently)

- The monolithic tangent-patch builder and its prerequisite-flag chain
  (dual maintenance, divergent boulder trigger, dead bench fields, the
  carried Release-only determinism failure).
- Flat mode as a co-equal app mode: voxel bubble, LOD rings T1/T2/T3,
  stitched tile grid, flat-only bench semantics, and the flat/globe split
  of --bench-cam. (If a flat demo is ever wanted, it is a separate binary.)
- Unused legacy knobs: stream snap/hysteresis CLI tokens; legacy pitch input
  format; the dead reversed-z/legacy24 fallback variants; the static-face
  subdivision flag superseded by LOD.
- The 0.0 coverage sentinel pattern; memcmp determinism; global-revision
  invalidation; per-frame payload deep copies under lock; single-worker
  build coupled to frame rate.
- Startup whole-zoom Terrarium mosaic (superseded by the sparse set).
- Progress-board tooling that quotes unsourced numbers; docs that carry
  volatile data counts (regenerate from disk instead).
- QWEN.md/README-style stack summaries that go stale (28 suites / 70 flags
  was wrong for the last ~10 gates): v2 should generate its counts.

## Recommended module/seam boundaries (standalone full C++)

1. core_geo (pure): constants, geodetic/ECEF/ENU, cube sphere, quaternion/
   matrix math. No I/O, no GL, no allocation policy surprises.
2. data_layer (pure + file I/O): tile cache formats, manifest, DEM stack
   with the precedence ladder, atomic writes, caps/eviction. Owns ALL disk
   state; everything else consumes immutable snapshots.
3. world_rules (pure): lattice, tiers, column/surface/decoration/cave rules
   as shared functions used by BOTH builders and queries. This is the
   queried==meshed seam; it must never depend on data_layer internals.
4. world_build (pure, thread-safe): chunk build + mesher + golden hashes;
   worker-count-agnostic by construction.
5. stream_plan (pure): window, enqueue order, budgets, invalidation,
   accounting identities. Deterministic given camera + data snapshots.
6. sim (pure): move, walk, (later) edit/inventory/replication contracts.
   Main-loop-owned state; one query-context snapshot per burst.
7. shell (platform): windowing, GL/Vulkan abstraction, draw submission,
   overlay, input. The ONLY layer allowed to touch the GPU; owns all GL
   object lifecycle and thread-join-on-exit.
8. tools (separate binaries): bench, capture, shot-diff, data-count
   reporter. Bench must be able to run the headless core without the shell.
Cross-cutting seams to build in on day one: single telemetry source (every
field registered with its producer), bbox/rect invalidation as THE data
change currency, snapshot-handle sharing for cross-thread reads, and
config parsed once with explicit prerequisite validation (no silent
ignores - the --bench-cam class of lying flags is forbidden).

## Mandatory human visual checkpoints

v1's automated checks passed while real visuals were broken repeatedly
(01 file, Section 12). v2 must pause for human eyeball inspection at:

1. Cold fill: first 10 s of streaming at the default pose (pop-in, ordering,
   accounting verdict on screen).
2. Tier-band boundaries at several AGLs during sustained flight (band-edge
   pops, decor corridor carve, shear).
3. Seam crossings: pole approach, antimeridian, and a steep-slope seam
   (the ULP/crack classes are boundary-only).
4. Walk on quantized faces: step-up wall behavior, jump-over, ledge
   walk-off, deco collision (trees/boulders feel solid).
5. Live-DEM merge fronts: tiles activating under flight (blend steps,
   rebuild churn, floor-clamp floats).
6. Cave interiors and entrances (lighting, watertight surface, dead ends).
7. Atmosphere limb + sun positions at golden-hour presets; fog transitions.
8. Overlay truth spot-check: pick 5 F3 fields, verify each against reality
   (speed while walking, chunk counts, AGL datum).
9. Exit cleanliness from every quit path (no dialogs, exit code 0).
10. Any shader/pipeline change: full capture matrix diff, not spot shots.

## Open architectural questions for v2 Phase 0/1 (decide explicitly)

1. Tier lattice anchoring: keep camera-relative bands (v1: detail economy,
   bounded staleness classes) vs world-anchored or player-anchored bands
   (simpler reasoning, uniform cost)? Pros/cons must weigh the decor-corridor
   and query-mirror complexity v1 paid for.
2. Graphics API and windowing: v1 proved GL 3.3 Core suffices for this load
   (CPU-submission-bound, ~0.4 ms CPU render); a v2 could choose a modern
   API for multi-draw and compute, but the measured bottleneck was NEVER
   the API - decide on team/runtime grounds, not performance folklore.
3. DEM strategy: keep Terrarium PNG tiles as the wire format (zero-dep
   decoder already proven) vs a server-side quantized-mesh or heightmap
   format; keep the live-zoom hysteresis table regardless.
4. Precision/render fit: reversed-Z + AGL near hysteresis + shader
   curvature (proven) vs camera-relative double rendering or dual-source;
   state the max render distance the choice must serve.
5. Threading model: v1's mutex-queue pools worked but the accounting and
   race classes were heavy; decide job-graph vs queue-pool up front, and
   make worker-count independence a build flag from day one.
6. Data change currency: v1's rect invalidation + stale-box history worked;
   decide whether edits (Tier C) share the same rect pipeline or get a
   dedicated overlay layer before any dig feature is scheduled.
7. Cave/field cost budget: state a target ms/chunk for world-field
   evaluation before writing the predicate (v1: ~50 ms/chunk was
   tolerated but is the single largest build cost).
8. Persistence and versioning: .plc1/.plb1 formats are v1-proven but
   version-1-only; decide schema versioning + GENERATOR_VERSION-style save
   guards before Tier C content exists.
9. Repo/process: v1's gate ritual (handoff docs, active-gate file,
   changelog) kept a multi-session effort coherent but produced doc drift;
   decide which process artifacts v2 keeps and which become generated.
