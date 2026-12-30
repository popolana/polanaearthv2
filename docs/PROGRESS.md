# polanaearth v2 progress

- seed: imported v2_handoff and initialized runner config.
- phase0_arch (2026-12-31, tag v0.0.0-phase0): Designed v2 from scratch
  using only v2_handoff/ (read-only) plus read-only inspection of v1
  format headers and live disk counts. Deliverables:
  docs/ARCHITECTURE.md (8-module boundaries, build baseline, Q1-Q9
  decisions, C1-C6 resolutions, INV-01..24 enforcement map, memory/
  VRAM ceiling targets), docs/DATA_FORMATS.md (verified .plc1 24-byte
  header, .plb1 56-byte header, Terrarium formula/URL/caps, data/
  counts verified on disk 2026-12-31: terrarium 1840 PNGs, cache_earth
  65, cache_romania 65, cache 46), docs/PLAN.md (13 gates, Tier A
  01-06 headless, Tier B 07-13, HC-01..HC-10 mapped to gates),
  docs/next_step.md (Gate 01 prompt).
  Decisions locked: Q1 player-anchored tier bands on world-fixed
  lattice; Q2 Win32/WGL + OpenGL 4.5 core dynamic loader; Q3 Terrarium
  PNG + new AGL/zoom hysteresis table; Q4 double core + rebased float
  render + reversed-Z, max render distance 1.0e8 m; Q5 fixed queue-pool,
  startup-sized, 1-vs-N byte identity; Q6 one rect-invalidation
  currency incl. future edits; Q7 world-field <= 8 ms/chunk target,
  16 ms hard ceiling; Q8 frozen v1 format v1, v2-native schema 2 +
  GENERATOR_VERSION; Q9 generated volatile counts vs hand docs.
  Contradictions resolved: C1 mean sphere R = 6,371,000 m (never
  labeled WGS84); C2 single global cos(45 deg) reference, equator/pole
  checkpoints explicit; C3 pinned 4-level precedence, parent backfill
  instead of synthesis, 2048-file LRU disk cap; C4 fly/walk toggle
  typo corrected; C5 strict CLI policy, single reversed-Z strategy,
  l-vs-z namespaces; C6 full invariant map + commit/VRAM ceilings
  (unattributed-commit class banned by C6 attribution buckets).
  [VERIFY-IN-GATE-02] items: manifest.json exact schema (inspect
  src/ingest/manifest_registry.hpp, src/cache/cache_index.hpp),
  cache_earth 112x112 decode golden, .plb1 row-0-south on-disk check.
  Next: HC-00 human review, then Gate 01 (v0.1.0-gate01).
- phase0_arch attempt 2 (2026-12-31, docs-only audit-fix pass): No
  architecture content changed; Q1-Q9, C1-C6 and the INV-01..24 map
  stand as locked in attempt 1. Independent audit returned one MAJOR
  and four MINOR findings; all five fixed:
  (1) INV-18 count correction: data/raw is 2074 files. The prior figure
  was a directory-item count that overstated it by 6 (the six
  subdirectories). Fresh
  file-only scan (Get-ChildItem -File -Recurse, 2026-12-31 01:13):
  data/raw = 2074 (2069 in subdirs + 5 loose rasnov_*.f32); subdirs
  earth=64, grid=36, romania=64, romania_clamped=64, terrarium=1840,
  worldcover=1; data/ total 2262; cache dirs unchanged (cache 46,
  cache_earth 65, cache_earth_z5 2, cache_hires 4, cache_romania 65,
  cache_py_z6_eu 2, cache_py_z8_ro 2, cache_py_z10_carp 2).
  (2) .plc1 magic annotated: on-disk bytes are 31 43 4C 50; 0x504C4331
  is the little-endian u32 and "PLC1" is only its big-endian spelling.
  Never byte-compare against the ASCII string. Documented the
  asymmetry (.plb1 on-disk bytes 50 4C 42 31 do spell "PLB1") and the
  byte-15 struct-padding rule (readers must not validate it, writers
  must write 0) plus the never-hardcode-width warning (l5 112x112 vs
  l3 96x96).
  (3) Removed the false manifest "per-file checksums" claim: no
  checksum field exists in data/cache/manifest.json or
  data/cache_earth/manifest.json. Recorded the observed entry fields
  and that top-level schema_version is the STRING "1". Authoritative
  schema stays [VERIFY-IN-GATE-02].
  (4) data/cache contents completed: 42 .plc1 + 1 .plb1 + manifest.json
  + preview.ppm + tile0.ppm = 46.
  (5) ctest-name drift pinned to PLAN.md's dotted suite.check
  convention: docs/next_step.md Gate 01 now registers core_geo.math,
  core_geo.geodetic, core_geo.enu, core_geo.conventions plus
  repo_ascii, and ARCHITECTURE.md C6 INV-24 names repo_ascii (exe
  tools/repo_ascii_scan). PLAN.md names were not renumbered; a naming
  note now states PLAN.md is the authority on test names.
  No build ran (docs-only). v2_handoff/ and .loop/ untouched; no git
  commands run.
- phase0_arch attempt 3 (2026-12-31, docs-only audit-fix pass): No
  architecture content changed; Q1-Q9, C1-C6 and the INV-01..24 map
  stand as locked. Independent audit returned 1 blocking MAJOR +
  2 MINOR; all three fixed:
  (1) INV-17 proof registered: PLAN.md Gate 08 now adds
  tests/test_gl_handles.cpp with acceptance ctest gl_handles.pairing
  (create/delete counters balanced at exit, EBO bound only after its
  VAO, global counter covers all shell GL objects including Gate 07
  pipeline/globe objects, exit 0 both configs), and the
  ARCHITECTURE.md C6 INV-17 row cites that registered name. The
  unsatisfiable "headless gates assert the counter scaffolding"
  clause is deleted. GL exists only in Tier B, so the test lives in
  Gate 08 (where chunk_renderer first binds per-chunk VAO/EBO), not
  in any Tier A gate.
  (2) Q8 checksum contradiction resolved: ARCHITECTURE.md Q8 no
  longer claims manifest.json records checksums; per-file integrity
  remains the .plc1/.plb1 payload checksum, not a manifest field
  (DATA_FORMATS.md section 5, verified on disk).
  (3) INV-22 residual bound registered: PLAN.md Gate 06
  stream_invalidation.scoped extended with the bounded-staleness
  residual check (max observed staleness at frame-boundary band
  reassignment <= one reassignment interval), completing the full
  INV-22 proof cited by ARCHITECTURE.md C6.
  No build ran (docs-only). v2_handoff/ and .loop/ untouched; no git
  commands run.
