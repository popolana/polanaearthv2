PHASE 0 - polanaearth v2 Architecture, Decision Ledger, and Gated Plan

GOAL
Design polanaearth v2 from scratch as a standalone full-C++ planetary voxel
viewer/engine using ONLY the lessons, invariants, and assets documented in
v2_handoff/. Do NOT write any C++ source files or CMakeLists.txt in Phase 0.
This phase produces architecture docs, an ordered gate plan, the exact prompt
for Gate 01, and pauses for human review (HC-00).

STRICT RULES
1. Read all five files in v2_handoff/ first:
   - v2_handoff/00_INDEX.md
   - v2_handoff/01_FEATURE_CATALOG.md
   - v2_handoff/02_DATA_ASSETS_AND_CONTRACTS.md
   - v2_handoff/03_LESSONS_AND_INVARIANTS.md
   - v2_handoff/04_V2_SCOPE_AND_DROP_LIST.md
2. Leave v2_handoff/ completely untouched (read-only reference).
3. Pure ASCII only in every file you create or edit (bytes 0x09, 0x0A, 0x0D,
   and 0x20-0x7E only). No BOM, no smart quotes, no em dashes, no emojis.
4. Do NOT run git commit, git push, git tag, or gh release commands. The
   external PowerShell runner owns all git and GitHub Release publishing.
5. Do NOT create CMakeLists.txt or src/ code in Phase 0.
6. If read-only access to the v1 repo headers is provided via extra dirs,
   inspect ONLY binary format headers (.plc1, .plb1) and terrarium decoding
   constants to verify exact byte layouts. Do not copy v1 architecture.
7. Never invent unverified numbers. Verify live on-disk counts under data/
   directly if data/ is present, otherwise mark counts as inherited from
   v2_handoff/02_DATA_ASSETS_AND_CONTRACTS.md (2026-12-31).

REQUIRED DELIVERABLES

1. docs/ARCHITECTURE.md
   Define the complete v2 architecture following the module boundaries in
   04_V2_SCOPE_AND_DROP_LIST.md:
   - core_geo (pure double math, no I/O, no GPU)
   - data_layer (DEM truth pipeline, .plc1/.plb1/Terrarium, atomic writes, caps)
   - world_rules (shared pure lattice/tier/column/decor/cave rules)
   - world_build (thread-safe worker-count-agnostic chunk builder + mesher)
   - stream_plan (window, budgets, stall-guard uploads, scoped invalidation,
     retire queue, I1/I2/I3 accounting)
   - sim (move, fixed-tick walk, future edit/replication seams)
   - shell (windowing, graphics API, shaders, overlay, input, thread joins)
   - tools (headless bench, capture, shot-diff, data-count reporter)

   Explicitly resolve all 9 open questions from 04_V2_SCOPE_AND_DROP_LIST.md
   with one concrete decision + brief rationale + rejected alternative each:
   - Q1: Tier lattice anchoring (camera-relative vs world/player-anchored)
   - Q2: Graphics API & windowing stack (standalone C++ on Windows RTX 5070 Ti;
     justify pragmatically given v1 was CPU-submission-bound ~0.4 ms/frame)
   - Q3: DEM wire format & live zoom hysteresis table
   - Q4: Precision/render fit (double core, rebased float render, curvature,
     reversed-Z + AGL near-plane hysteresis, max render distance)
   - Q5: Threading model (job-graph vs queue-pool; 1-vs-N byte identity from day 1)
   - Q6: Data change currency (scoped rect invalidation + future Tier C edits)
   - Q7: Cave/world-field ms/chunk target budget (numeric ceiling)
   - Q8: Save/cache schema versioning and GENERATOR_VERSION guards
   - Q9: Generated vs hand-maintained repo docs (prevent stale counts)

   Explicitly resolve these 6 handoff contradictions/gaps:
   - C1: Earth model: pick either mean sphere (R = 6,371,000 m) OR true WGS84
     ellipsoid. Never label 6,371,000 m as a "WGS84 radius".
   - C2: Longitude phase reference (INV-05): decide single global cos(45 deg)
     vs per-region/per-anchor fixed reference, addressing equator and pole
     approach checkpoints explicitly.
   - C3: DEM precedence order: pin one unambiguous order for live Terrarium,
     raw sparse Terrarium, frozen .plc1 overlays, and base atlas (no max(),
     no inter-zoom feather). Explicitly decide whether missing parent tiles
     are synthesized or remain present-only fallback (v1 G73-D1 caveat), and
     define an LRU disk cap policy for data/raw/terrarium.
   - C4: Fly/walk toggle semantics: fix the v2_handoff typo cleanly
     (walk-to-fly seeds eye pre-clamped surface + 2 m and one-time 25 m/s
     unless speed was explicit; fly-to-walk re-runs the spawn rule).
   - C5: Strict CLI/config policy: zero dual modes, zero monolithic patch
     prerequisite flags, zero silent ignores (ban --bench-cam class), single
     reversed-Z strategy (drop legacy24/reversed-z flag trio), and keep
     .plc1 l5 distinct from Web Mercator z5.
   - C6: Map every invariant INV-01 through INV-24 from 03_LESSONS_AND_INVARIANTS.md
     to the module that enforces it and the exact automated test/scan that
     proves it. Include explicit memory/VRAM ceiling targets (avoiding the
     unattributed 11.5 GiB commit mystery seen in v1 Gate 81).

   Compiler/build baseline:
   - Windows x64 MSVC via CMake multi-config generator (-A x64), C++20
   - Strict flags (/W4 /permissive- /WX or zero-warning enforcement)
   - Never use per-target --clean-first under VS multi-config generator
   - Every executable exits cleanly (code 0) with all worker pools joined

2. docs/DATA_FORMATS.md
   Document exact reusable asset layouts under data/, cache naming, Terrarium
   PNG formula/nodata/URL template, and exact byte-level .plc1 and .plb1 header
   schemas. If v1 headers were not readable in this session, mark exact byte
   offsets as [VERIFY-IN-GATE-02] and list the exact header files to inspect.

3. docs/PLAN.md
   Break v2 into small, independently buildable/testable sequential gates:
   - Tier A (Gates 01..06): pure headless core, DEM stack, world_rules,
     world_build + mesher, stream_plan + pool + accounting, headless bench/CLI
   - Tier B (Gates 07..13): minimal shell + globe LOD + reversed-Z, chunk
     renderer + curvature + tier-tint debug, free-fly + floor clamp + F3
     truth overlay, grounded walk + shared deco collision, live DEM streaming,
     biome + trees/boulders/tufts, caves + atmosphere/lookdev/capture harness
   For EACH gate specify:
   - Gate ID and unique git release tag (e.g., v0.1.0-gate01)
   - Single-sentence scope (small enough for one fresh headless qwen run)
   - Exact files/modules touched
   - Automated acceptance checks (exact ctest names / assertions)
   - Whether a Mandatory Human Visual Checkpoint (from 04 file HC-01..HC-10)
     pauses the loop after that gate

4. docs/PROGRESS.md
   Append a concise Phase 0 entry recording what was designed, decisions locked,
   contradictions resolved, and any [VERIFY-IN-GATE-XX] items.

5. docs/next_step.md
   Write the exact, self-contained prompt for Gate 01 (core_geo + CMake
   scaffolding + strict compiler warnings + ASCII/BOM test + core_geo unit
   tests). Gate 01 must NOT introduce any GPU, windowing, or network code.

6. state.json
   Update state.json with:
   - schema_version: 1
   - status: "HUMAN_CHECKPOINT"
   - current_step_id: "phase0_arch"
   - current_step_title: "Phase 0: Architecture, decisions, and gated plan"
   - release_tag: "v0.0.0-phase0"
   - release_title: "Phase 0: Architecture, Invariant Map, and Gate Plan"
   - is_prerelease: true
   - needs_human_checkpoint: true
   - human_checkpoint_id: "HC-00"
   - human_checkpoint_notes: "Review docs/ARCHITECTURE.md (Q1-Q9, C1-C6, INV-01..24), docs/DATA_FORMATS.md, and docs/PLAN.md before Gate 01 begins."
   - next_step_id: "gate01_core_geo"
   - next_step_title: "Gate 01: CMake scaffold and core_geo pure math"
   - next_prompt_file: "docs/next_step.md"
   - summary_file: "docs/PROGRESS.md"