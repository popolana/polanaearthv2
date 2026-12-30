# v2 Handoff Index - polanaearth clean-room teardown

Teardown date: 2026-12-31. Repo state verified read-only at this date.

## Verified repo state at teardown
- Branch main, HEAD a8ce316 (Gate 80 closeout, 2026-12-29). The working tree
  carries UNCOMMITTED Gate 81 Phase A instrumentation (10 modified files plus
  new src/app/gate81_mem.hpp, tests/test_gate81.cpp, docs/research/).
- Active gate: Gate 81 (N=10 memory attribution), Status PHASE_A, COMPLETE and
  PAUSED for the D7 user review of the attribution table; no Phase B edit is
  allowed without approval. Known finding: at N=10 settle, ~11.5 GiB of private
  commit is "unaccounted" by app-level tracking (tracked containers 137-163
  MiB); it collapses to 0.8-6.0 GiB during sustained flight at unchanged VRAM,
  pointing at heap-segment reclaim / GL driver host memory, not a leak.
- Suites: 37 ctest entries in CMakeLists.txt (36 at Gate 80 close; 37 after the
  Gate 81 suite recount - verified by direct count). CLI: 72 parsed tokens
  (verified by direct recount of viewer_main.cpp).
- Known pre-existing failures/debt: Release-only globe_voxel_patch
  "Brasov world-stable 1 vs 16 workers" determinism check (Debug green);
  ~7 px foothill slope-step mesher crack class; Gate 80 T1 observed step-face
  hole NOT reproduced (parked as Gate 82); T3 radial windows + Bayer crossfade
  parked as Gate 83; tier-4/z13 halo-gap defect found by inspection only;
  idle walk sub-point drift; bench_g70 hop/reentry worst-frame gaps.
- Note: QWEN.md's stack line ("28 ctest suites, 70 CLI flags") is STALE -
  confirmed stale by the Gate 81 ACTIVE_GATE fix 6 and by my own recount.

## File map (load only the file you need per step)
- 01_FEATURE_CATALOG.md - every capability domain, user-visible behavior,
  status (ACTIVE / PARTIAL-FRAGILE / BROKEN / DEBUG-ONLY / LEGACY-DEAD),
  v2 recommendation, and the categorized CLI/hotkey table with lying or
  redundant flags flagged. Also: what the test/capture suite verifies and its
  blind spots.
- 02_DATA_ASSETS_AND_CONTRACTS.md - on-disk assets with VERIFIED counts as of
  2026-12-31, formats, coordinate frames, precision and depth strategy, DEM
  precedence/nodata/caps/atomicity contracts, threading boundaries, and the
  measured hardware/performance envelope.
- 03_LESSONS_AND_INVARIANTS.md - recurring v1 bug classes with root causes,
  numbered testable v2 invariants, architectural dead ends, and open bugs at
  teardown. Highest-value file for a v2 designer.
- 04_V2_SCOPE_AND_DROP_LIST.md - Tier A/B/C scope proposal, permanent drop
  list, module/seam boundaries for standalone full C++ v2, mandatory human
  visual checkpoints, and open Phase 0/1 questions (pros/cons, no lock-in).

## Top 10 lessons learned across v1 (Gates 13-81)
1. Mirror the builder's expression tree bit-for-bit when re-deriving lattice
   positions; an "equivalent" formula flipped floor() at exact boundaries and
   moved samples a full column (Gate 74 ULP incident).
2. Keep queried-world == meshed-world by construction: collision re-derives
   occupancy from the same deterministic DEM/column rule as the mesher; never
   trust the mesh cache for occupancy.
3. Treat every telemetry number as guilty until traced: v1 benches quoted
   fiction (camera 11 km outside the tile, VSync on), speed lines quoted the
   wrong mode's speed, GL counters orphaned, an overdraw ratio read 58,650x.
4. A per-frame upload budget is a stall guard, not a rejection rule: one
   oversize chunk at the ready-list head blocked 69 chunks for 150 s while
   accounting still printed "acct ok" (Gate 79 E1).
5. Camera-relative tier bands buy detail economy but breed bounded staleness
   classes (build-time vs query-time camera, corridor carve); every band rule
   must be phase-locked and every residual documented.
6. Every silent cache loss needs an accounting bucket; the I1/I2/I3 identities
   caught leak classes (tree-orphan GL, inactive drops) that unit tests missed.
7. Determinism is a per-gate contract: 1-vs-N worker byte-identity goldens,
   never memcmp struct padding (a Release flip came from padding bytes), and
   Debug-vs-Release divergence is real, not hypothetical.
8. Tests green does not mean visuals correct: index-concat bugs, seam shelves,
   shading smearing, and zero-decoration goldens all passed suites while human
   capture/playtest found them. Pixel-level human checks are mandatory.
9. Precision discipline: canonical planetary math in double (ECEF / geodetic),
   float only in rebased local render frames, shader-side curvature correction,
   reversed-Z with near-plane hysteresis for planet scale.
10. Ops hygiene is a first-class bug class: stale MSVC intermediates caused
    link/segfault "source bugs", BOM'd .ps1 files recurred for 8 gates, and
    quit paths that skipped thread-pool joins aborted at static destruction.
