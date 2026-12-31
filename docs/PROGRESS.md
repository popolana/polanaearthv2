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
- gate01_core_geo (2026-12-31, tag v0.1.0-gate01): Built the v2 build
  scaffold and the pure core_geo module. Deliverables:
  CMakeLists.txt (root; C++20, multi-config VS generator assumed, -A
  x64, /W4 /permissive- /WX globally, BUILD_TESTING on, ctest enabled,
  no install rules, no external deps, no fetch-content);
  src/core_geo/{version,earth,geodetic,ecef,enu,cube_sphere,math,
  conventions,ephemeris}.{hpp,cpp} (namespace polanaearth::geo; pure
  std C++20, bool + out-parameter error signalling, no heap in math
  paths, no threads). Key content: kEarthMeanRadiusM = 6371000.0
  labeled mean sphere, never WGS84 (C1); kPoleSoftLimitDeg = 89.9 soft
  pole wall kept distinct from the 85.05112878 Mercator and 84.9
  lattice limits (ARCH section 7); spherical geodetic <-> ECEF double
  conversions with untouched-out rejection semantics; ENU frame
  build + local/world delta and point conversions; cube-sphere face
  basis with deterministic X>Y>Z tie-break, per-face cyclic UV
  convention, and documented ULP-boundary edge-hop behavior; vec2/3/4,
  mat3/mat4, quaternion rotate + look-direction build; the ONE
  pitch/heading convention (pitch 0 horizon, +/-89 soft walls, yaw =
  heading from north clockwise) with the legacy conversion applied
  exactly once at input boundaries (INV-21) and a wall ULP tolerance
  (1e-9 deg) so asin(sin(89 deg)) overshoot clamps instead of
  rejecting; derived constants from the mean radius with INV-23
  cross-check helpers (meters-per-degree lat derived, C2
  cos(lat)/cos(45) lon form); ephemeris is the reserved pure seam
  (declination/solar-time/elevation-azimuth approximations, named
  textbook constants, zero cost when unused). tools/repo_ascii_scan
  (ctest repo_ascii, INV-24): filesystem-based byte scan (0x09/0x0A/
  0x0D/0x20-0x7E only), BOM check, binary extension + NUL-sniff
  skips, .git/build/runs/logs/.loop/.qwen/data skipped, --include-
  untracked accepted (documented no-op: filesystem scan already
  covers untracked files). Negative-tested: an injected em-dash file
  is reported with file + byte offset and exit 1. tests/
  test_core_geo.cpp registers exactly the four dotted suites pinned
  in PLAN.md Gate 01; no-argument run executes all suites.
  Deviations from the prompt: none of substance. Two notes: (1) the
  PLAN.md Gate 01 file list includes ephemeris.{hpp,cpp}, which the
  gate prompt deliverables omit; both were created per PLAN.md as the
  design-only seam (no gate prompt content contradicted). (2) The
  cube-sphere uv->direction->uv round-trip may hop to an adjacent
  face at exact face edges (documented tie-break behavior); the
  direction round-trip is exact everywhere, and the tests assert
  direction preservation plus strict-interior u/v preservation.
  Test results: cmake -S . -B build -A x64; Debug and Release builds
  zero warnings (/WX) zero errors; ctest Debug 5/5 and Release 5/5
  (core_geo.math, core_geo.geodetic, core_geo.enu,
  core_geo.conventions, repo_ascii all pass, 54018 checks, 0
  failures); every test binary exits 0. Mid-development failures
  (sentinel reset ordering in tests, a wrong north.z hemisphere
  expectation, an asin ULP overshoot at the pitch wall) were all
  fixed before the final green run. v2_handoff/ and .loop/ untouched;
  no git commands run; no image files created.
  Resume pass (attempt 2, 2026-12-31): the original attempt hit the
  session turn limit after the code, tests, tool, and this entry were
  complete but before state.json and the Gate 02 next_step prompt were
  written. The resume pass re-ran the full acceptance on the resumed
  tree - cmake -S . -B build -A x64, Debug and Release builds zero
  warnings (/WX) zero errors, ctest Debug 5/5 and Release 5/5, no-arg
  test_core_geo run 54018 checks 0 failures exit 0 - confirming this
  entry verbatim, then wrote state.json (current_step_id
  gate01_core_geo, tag v0.1.0-gate01, status CONTINUE) and the Gate 02
  prompt (docs/next_step.md, per PLAN.md Gate 02, resolving the three
  DATA_FORMATS.md section 7 items). No source content changed in the
  resume pass.
- gate01_core_geo attempt 3 (2026-12-31, ephemeris audit-fix pass):
  Surgical fix pass on the attempt-2 tree; no green code rewritten.
  Independent audit returned 2 MAJOR + 2 MINOR findings; all four
  fixed:
  (1) MAJOR INV-21: src/core_geo/ephemeris.cpp
  solar_elevation_azimuth applied a spurious "+ kPi" frame shift to an
  azimuth that acos(cos_az) plus the sin(ha) > 0 reflection already
  yields from-north clockwise, so the equinox-noon sun was reported as
  north (0 deg) instead of due south (180 deg). Deleted the shift
  (azim = az_from_north; the [0, 2pi) wrap kept as a harmless guard),
  renamed the local az_from_south -> az_from_north, and corrected the
  comment to the from-north clockwise convention (N=0, E=90, S=180,
  W=270) matching the conventions.hpp yaw. Clamping, pole-wall and
  non-finite rejection, and outputs-untouched-on-failure semantics
  unchanged.
  (2) MAJOR SCOPE: solar_time_hours_from_lon carried a spurious +12 h
  term (12.0 + lon/15 + utc); mean solar time is utc + lon/15, so
  Greenwich at 12 UTC yielded 0 instead of solar noon 12.0. Dropped
  the 12.0 term (hours = lon_deg / 15.0 + utc_hours); the [0, 24) fmod
  wrap and negative-hours correction unchanged. The ephemeris.hpp
  comment now reads solar_time = lon/15 + utc (equation of time out
  of seam scope).
  (3) MINOR: this PROGRESS.md entry order restored to append-only
  (Q9): the gate01_core_geo entry moved to after the phase0_arch
  attempt 3 entry, and this entry appended at the end.
  (4) MINOR: docs/ARCHITECTURE.md C6 INV-17 row updated to the
  renamed Gate 08 handle test (test_gl_handles -> test_vk_handles,
  gl_handles.pairing -> vk_handles.pairing), matching the section 7
  addendum and PLAN.md Gate 08. Rest of the row untouched.
  Test additions (inside core_geo.math; still exactly four suites):
  ephemeris seam goldens as named constants with derivation comments
  (INV-23 discipline) - noon golden (lat 45, dec 0, ha 0 -> azim 180,
  elev 45, tol 1e-9), west reflection branch (azim 270, tol 1e-9),
  sunrise golden (dec kSolarMeanObliquityDeg, ha -90 -> azim 66.5 +-
  0.15, elev ~0, tol 1e-9), solar-time goldens (lon 0/utc 12 -> 12.0,
  lon 15/utc 11 -> 12.0, lon -180/utc 12 -> 0.0, wrap edge lon -179/
  utc 0 -> 12 + 1/15, tol 1e-9), and rejection checks (non-finite,
  |lat| > kPoleSoftLimitDeg) leaving outputs untouched (v1 pattern).
  Re-run results: cmake -S . -B build -A x64; Debug and Release
  builds zero warnings (/WX) zero errors; ctest Debug 5/5 and Release
  5/5 (core_geo.math, core_geo.geodetic, core_geo.enu,
  core_geo.conventions, repo_ascii); no-arg test_core_geo run 54044
  checks 0 failures exit 0 (was 54018 before the ephemeris
  additions). state.json verified against every required field and
  left unchanged. v2_handoff/ and .loop/ untouched; no git commands
  run; no image files created.
- gate02_data_layer_codecs (2026-12-31, tag v0.2.0-gate02): Built the
  data_layer module. Deliverables:
  src/data_layer/{plc1,plb1,manifest,atomic_file,cache_caps}.{hpp,cpp}
  (namespace polanaearth::data, links core_geo for the single-source
  kGeneratorVersion); CMakeLists extended with the data_layer library
  and the five Gate 02 test binaries under the seven ctest names
  pinned in PLAN.md (plc1.golden, plc1.roundtrip, plb1.roundtrip,
  plb1.layout, manifest.parse, atomic_io.torn, cache_caps.order); the
  five Gate 01 names unchanged and green.
  Codec content: .plc1 reader+writer, 24-byte header, magic compared
  as the u32 VALUE 0x504C4331 (on-disk bytes 31 43 4C 50; never
  byte-compared against the ASCII string "PLC1"), version u16 1,
  f32 nodata, provenance u8, byte-15 padding written 0 and never
  validated, FNV-1a 64 checksum over the payload block only
  (constants re-verified identical to v1 tile_cache.cpp
  checksum_payload), payload heights f32 row-major row 0 first then
  material u8s then the canonical provenance byte, file size
  24 + px*5 + 1, width/height read from the header and never
  hardcoded; validation order magic, version, provenance validity,
  exact size, checksum; errors BadMagic / VersionMismatch /
  ChecksumMismatch / InvalidGeometry / IoError, outputs untouched on
  rejection. .plb1 reader+writer, 56-byte header, magic u32
  0x31424C50 whose on-disk bytes 50 4C 42 31 DO spell "PLB1" (the
  opposite of the .plc1 asymmetry), row-0-SOUTH payload per v1
  biome_mask.hpp:42-43 (re-verified in the v1 source this pass);
  named design constant kPlb1MaxDimension 65536 rejects huge/corrupt
  dimensions before pixel arithmetic (a rejection bound, not a
  format fact). manifest: self-contained minimal JSON parser (zero
  dependencies), v1-identical field types and ranges, schema_version
  accepted as a string (a JSON number is tolerated and normalized),
  v2 writer emits schema_version "2" + generator_version from core_geo
  version.hpp (single source, Q8/Q9) and never a checksum field;
  malformed JSON or missing/mistyped required fields reject loudly
  (CorruptJson / MissingField / InvalidEntry). atomic_file: the ONE
  v2 write path - .tmp sibling + single-step MoveFileExW
  (MOVEFILE_REPLACE_EXISTING) with bounded retries (default budget 5,
  named), target intact on failure, no tmp left behind; test-only
  injection seams for failure injection and retry exercise.
  cache_caps: kRawTerrariumDiskCapFiles 2048 (C3), kProtectedZoomMax
  5, sidecar-style AccessIndex (monotonic sequences, no clocks, no
  mtimes), documented equal-age tie-break (ascending lexicographic
  on-disk name), protected classes (zoom <= 5 and active-window
  tiles) never evicted, INV-18 file-only recursive scan plus the
  cap-comparison helper (directory entries never counted).
  Section 7 resolutions (all three resolved 2026-12-31 and pinned in
  DATA_FORMATS.md; the section is kept and each item annotated):
  (a) manifest.json authoritative schema pinned in section 5 from v1
  src/ingest/manifest_registry.hpp (ManifestEntry fields/types) plus
  manifest_registry.cpp (the actual JSON serializer/parser - the .hpp
  alone shows the struct, not the on-disk shape), cross-checked
  against data/cache/manifest.json and data/cache_earth/manifest.json
  on disk; cache_index.hpp is a read-only directory scanner, NOT the
  manifest schema (noted in section 5); v1 legacy tolerances
  (optional schema_version, absent entries array, no tile_x/tile_y
  range check) documented; the v2 parser is the strict superset.
  (b) all 64 data/cache_earth .plc1 tiles decode at 112x112
  (plc1.golden, green both configs): every tile exactly 62745 bytes,
  magic bytes 31 43 4C 50 AND u32 0x504C4331, version 1, payload-only
  checksum recomputes equal on all 64, payload provenance byte at
  the canonical position 24 + px*5 synced with header byte 14,
  padding byte observed 0 on all 64 (observed only); the never-
  hardcode probe passes too (data/cache l3 tile decodes at 96x96).
  (c) .plb1 row-0-south confirmed against
  data/cache/biome_grid_l3_c4326.plb1 (plb1.layout, green both
  configs): 1048632 bytes = 56 + 1024*1024, first 12 bytes
  50 4c 42 31 | 01 00 00 00 | 03 00 00 00, bounds 45.175..45.925 /
  24.96..26.04 with sane ordering, lod/crs consistent with the
  data/cache manifest entry, payload class set exactly
  {Water, Forest, Grassland, BareRock, WetlandMoss} = {1, 2, 4, 5, 7}
  (re-scanned 2026-12-31). Orientation authority: the v1 serializer
  citation plus the plb1.roundtrip synthetic orientation test (row 0
  Water / final row SnowIce survive the round-trip); the real grid
  carries no assertable north-south asymmetric feature (row 0 and
  row 1023 both mix classes), so no geographic orientation is
  fabricated against it.
  Deviations/notes: (1) resumed pass - the src/data_layer and tests
  trees were produced by an interrupted earlier attempt of this gate;
  this pass re-verified every v1 citation against the read-only v1
  repo, pinned DATA_FORMATS.md sections 5/7 from on-disk evidence,
  and re-ran the full acceptance. No code content changed in this
  pass. (2) atomic_io.torn counts reader open-failures during
  replace windows (expected under Windows sharing rules) but only
  torn reads and write failures are failures: INV-08 requires every
  SUCCESSFUL read to be complete and checksum-valid; the reader's
  1 ms pause and the contention-phase 32-attempt retry budget are
  named design constants with the sharing-violation fact documented
  in the test file. (3) observed, not fixed: docs/ARCHITECTURE.md
  uses INV-18 in two senses (traced telemetry at lines 48/401,
  disk-scan counting at line 252); this gate follows the prompt and
  DATA_FORMATS.md sense (file-only counting). The locked
  architecture doc is not a Gate 02 deliverable; flagged for a
  future docs pass.
  Test results: cmake -S . -B build -A x64; Debug and Release builds
  zero warnings (/WX) zero errors; ctest Debug 12/12 and Release
  12/12 (all seven Gate 02 names plus all five Gate 01 names); no-arg
  runs per config: test_plc1 792 checks, test_plb1 73, test_manifest
  100, test_atomic_io 16, test_cache_caps 39 (1020 Gate 02 checks
  per config, identical counts in Debug and Release), test_core_geo
  54044 checks, all 0 failures; every test binary exits 0. data/
  untouched (read-only gate); no v1 repo file modified; v2_handoff/
  and .loop/ untouched; no git commands run; no image files created.
- gate03_dem_truth_pipeline (2026-12-31, tag v0.3.0-gate03): Built
  the DEM truth pipeline inside data_layer. Deliverables:
  src/data_layer/{dem_stack,dem_live,dem_sparse,dem_fetch}.{hpp,cpp}
  (namespace polanaearth::data); CMakeLists extended with the four
  dem sources in the data_layer library and the three test binaries
  under the five ctest names pinned in PLAN.md (dem_precedence.ladder,
  dem_precedence.holes, dem_fetch.fake, dem_fetch.parent_backfill,
  dem_snapshots.immutable); the twelve Gate 01/02 names unchanged and
  green. dem_stack: the C3 precedence-ladder resolver over named
  source columns - kind bands (Live, RawSparse, FrozenOverlay,
  BaseAtlas), within the Live/RawSparse bands z-descending
  (finest-first, meters-per-pixel order), frozen-overlay band
  ascending-name tie-break (resolver design constant, documented),
  BaseAtlas stable input order; per-sample single-source selection
  (INV-06: no max(), no inter-zoom feather - the resolved value is
  the winning source's value verbatim); per-tile nodata (the
  -32768.0 m sentinel, DATA_FORMATS.md section 4) and coverage-bit-0
  samples fall through to the next source; explicit per-sample
  coverage bit; loud-degrade accounting (counted holes,
  nodata_fallthroughs, uncovered_fallthroughs, per-source winner
  counts); uncovered samples carry the sentinel height with bit 0,
  never zero-filled (INV-07); corrupt inputs rejected loudly
  (EmptySources / NullColumn / InvalidGeometry / NonFiniteHeight /
  BadCoverageBit / DimensionMismatch, out parameters untouched).
  DemColumn (immutable grid, row 0 = north per DATA_FORMATS.md
  section 4), DemNamedColumn, DemSnapshot (private column vector,
  const accessor, shared_ptr<const> handle) and
  DemSnapshotPublisher (one snapshot per build/burst: equal inputs
  see the pointer-equal handle, tiles shared by pointer identity and
  never copied; any input change publishes a new snapshot; only the
  most recent input set is cached). The C3 frozen-overlay edge
  feather is represented as named constants (default 0.05, clamp
  0-0.25) plus a clamp helper and is never consulted by selection.
  Pure: no I/O, no threads. dem_live: the live tile set seam -
  decoded Terrarium columns as immutable shared handles, exposed in
  highest-covering-zoom-first order (z-descending, (x, y) ascending
  tie-break), same-key replacement counted, inherited 128-tile
  resident cap (DATA_FORMATS.md section 4) rejected loudly; the
  pinned Terrarium RGB decode formula (R*256 + G + B/256 - 32768)
  as a pure helper; no hysteresis table (Gate 11), no network.
  dem_sparse: the raw sparse set - strict z{z}_x{x}_y{y}.png name
  parser (strict full-string match, decimal integers, no leading
  zeros, zoom in the [1, 30] wire domain, extent-checked;
  round-trip verified against the cache_caps raw_tile_key_to_name -
  the single name-form source, reused not forked); wrong-form names
  and corrupt/null tiles are non-fatal counted holes (INV-07), never
  fabricated; inherited 512-tile resident cap rejected loudly;
  finest-first (z-descending) order plus to_ladder_sources.
  dem_fetch: the single fetch-worker seam with an injected fetcher
  (IDemFetcher) and a deterministic clock seam (IDemClock); NO
  network code (the real WinHTTP worker is Gate 11). The pinned Q3
  contracts are named constants with their source: 5x5 request
  window, request queue 64 (drops counted), completion queue 64
  (backpressure, never drop-oldest), 45 s per-tile failure cooldown
  (boundary: re-enqueue allowed at failed_at + 45000 ms), 250 ms
  merge/invalidate flush window, 3 tiles/frame decode budget (the
  last three pinned here per the keep-verbatim rule but consumed by
  the Gate 11 stream wiring). ONE worker thread (thread_count audit
  seam 0/1; a second start is refused; stop() joins before returning;
  the destructor stops); INV-15 bench-inertness proven through the
  seam state (an unstarted worker is inert no matter what is
  enqueued: zero threads, zero fetcher calls); pump_all is the
  deterministic manual-pump test seam (no thread); pending requests
  survive stop; an in-flight shutdown result is counted loudly
  (shutdown_discards), never silent. C3 parent-chain backfill:
  parent_backfill_keys computes the covering chain z-1 .. 8 (finest
  parent first, Web Mercator shift math, zoom/extent validation),
  deduped against the resident set; uncovered results are never
  synthesized (the test asserts no completion for a failed parent
  plus a ladder cross-check that the uncovered region degrades
  through coverage bits). Tests: test_dem_precedence (ladder +
  holes), test_dem_fetch (fake + parent_backfill), test_dem_snapshots
  (immutable) - 890 + 633 + 50 = 1573 checks per config, identical
  in Debug and Release, all exit 0; a 10-iteration determinism
  stress over test_dem_fetch (threaded paths) yielded identical
  results. Ladder proofs: a shuffled six-source input still resolves
  in exact C3 order; highest covering zoom wins with the exact value
  (no feather); nodata fall-through; finest-first (z12 beats z9 where
  both cover - not max); per-source winner counts sum to the sample
  count; row 0 = north preserved; two injected holes counted loudly
  with sentinel heights (never 0). Fetch proofs: the 65th request is
  dropped and counted; 64 completions at capacity with 5 further
  requests stall the pump once, then resume after a 10-completion
  drain; 45 s cooldown boundary (44999 ms rejected, 45000 ms
  accepted; per-tile; reset on re-failure); INV-15 inertness
  (0 threads / 0 fetches before start, 1 thread while running,
  joined after stop, restart allowed); a 50-key threaded run
  preserves exact request order. Snapshot proofs: tile pointer
  identity shared never copied (use_count >= 2); five rebuilds
  pointer-equal; input change and republishing an older input set
  each publish a new handle; a new equal-content tile object is a
  new snapshot (identity semantics) while the field-wise comparator
  (INV-13 discipline, never memcmp) sees the pointer difference; two
  publishers produce field-wise identical snapshots; the ladder
  consumes snapshot handles with field-wise identical resolution.
  Deviations/notes: (1) the C3 "interleaved finest-first among
  frozen overlay layers" phrasing is resolved per the gate prompt
  rule 9 into kind bands (the raw sparse band is consulted before
  the frozen-overlay band, each internally finest-first); documented
  in dem_stack.hpp. (2) The frozen-overlay edge feather is
  represented as constants + clamp only; the Gate 03 resolver does
  not blend (rule 9: never blur the single-source selection test);
  blending belongs to presentation layers (Gate 12+). (3) The Gate 03
  sets hold decoded columns handed in by callers; PNG decode is
  Gate 11 (zero-dependency decoder); the inherited resident caps are
  enforced by loud rejection and the LRU eviction wiring (cache_caps
  AccessIndex, 2048-file disk cap) is deferred to Gate 11 - no
  second policy forked. (4) Live-set labels are
  "live/z{z}_x{x}_y{y}" (no .png suffix; that is the raw-cache
  on-disk name form, dem_sparse's domain). (5) The Gate 03 tests are
  fully synthetic; data/ is neither read nor written; --repo-root is
  accepted for runner/pattern consistency with the Gate 02 binaries.
  Test results: cmake -S . -B build -A x64; Debug and Release builds
  zero warnings (/WX) zero errors; ctest Debug 17/17 and Release
  17/17 (the five Gate 03 names plus the seven Gate 02 names plus
  the five Gate 01 names); no-arg runs per config:
  test_dem_precedence 890 checks, test_dem_fetch 633,
  test_dem_snapshots 50 (1573 Gate 03 checks per config, identical
  counts in Debug and Release), test_core_geo 54044, all 0
  failures; every test binary exits 0. data/ untouched (read-only
  gate); no v1 repo file modified; v2_handoff/ and .loop/ untouched;
  no git commands run; no image files created.
- gate04_world_rules (2026-12-31, tag v0.4.0-gate04): Built the pure
  world_rules module. Deliverables: src/world_rules/{lattice,tiers,
  column,decor,caves,constants}.{hpp,cpp} (namespace polanaearth::
  world); CMakeLists extended with the world_rules static library and
  the four test binaries under the seven ctest names pinned in PLAN.md
  (lattice.quantize, lattice.phase, lattice.tier_rule,
  lattice.expr_identity, seams.adjacent, world_fields.purity,
  constants.crosscheck); the seventeen Gate 01/02/03 names unchanged
  and green. lattice: the world-fixed phase-locked cell addressing
  (Q1: absolute lon/lat cells, power-of-two counts 2^18 lon / 2^17
  lat rows, dlon = dlat = 360/262144 = 0.001373291015625 deg exact
  in binary64; phase origin lon = 0 eastward, index space cyclic at
  the 0/360 meridian, antimeridian at index 2^17 a plain +1 step);
  the ONE expression tree (INV-02: cell address, cell center, gz -
  builders and queries share the primitives verbatim); absolute-MSL
  gz quantization (INV-04: floor semantics over the Terrarium decode
  domain [-32768, +32768), never trunc, negative MSL symmetric); the
  C2 one-reference-cos width expressions (physical width = dlon *
  kMetersPerDegreeLat * cos(lat)/cos(45) via the core_geo single
  source; angular width constant at every latitude - zero per-row
  drift, INV-05); the three latitude limits distinct and never
  conflated (89.9 core_geo kPoleSoftLimitDeg single source;
  85.05112878 and 84.9 newly named in constants.hpp - they existed
  only in doc prose before this gate). tiers: player-anchored band
  assignment (Q1): PlayerAnchor is the walk/fly position, render-
  camera anchoring banned (v1 lesson 5); the band-intersection rule
  (cell center -> great-circle distance -> half-open band rings of
  2048 m, clamped to 8 tiers, identity band->tier mapping);
  phase-locked power-of-two tier subdivision (tier t width = dlon *
  2^t); frame-boundary recomputation + INV-22 bounded staleness
  documented as caller discipline. column: surface rules over the
  public immutable DemColumn currency (heights + coverage bits handed
  in by callers; caller-owned ColumnGridDesc extents; row 0 = north;
  bin-ownership nearest sampling; wrap extents for antimeridian-
  crossing grids); degrade-never-fabricate (INV-07: uncovered /
  sentinel / outside-extent probes are counted loud holes surfaced
  through the status, never clamped or zero-filled); the surface gz
  is the ONE lattice expression. decor: world-stable splitmix64-chain
  hash primitives + global-key scatter/jitter decisions (chunk-local
  keys banned - Gate 71 class); no stamping/meshing (Gate 12 owns
  those). caves: the pure world-field predicate - ECEF-only inputs
  (INV-19: no lon/lat seam can enter; pole/antimeridian isotropy by
  construction), permutation-table value noise (bijective 256-table
  generated offline by a documented LCG Fisher-Yates rule, seed
  20261231; no trig per sample; no allocation), absolute-MSL bedrock
  floor below -1500 m, Q7 budget constants named with their source
  (8/16 ms field, 14/20 ms total build, 8-voxel band skip, 2x2x2
  resolution-reduction block - measured by polana_bench at Gate 13;
  a miss reduces RESOLUTION, never the predicate shape), caves
  default OFF (INV-14: flag OFF -> uniformly solid, carve pass
  skipped). constants: derived constants single-sourced from the
  core_geo mean radius (C1) - kLatticeCellDeg, kLatticeCellWidthRefM
  (~152.7 m at the 45 deg reference), kJumpImpulseMPerS =
  sqrt(2*g*h) - plus the INV-23 cross-check helpers (quoted-value +
  rel-tol + abs-error pattern, reusing the core_geo meters-per-degree
  helper rather than forking it). Pure module: no I/O, no GPU, no
  windowing, no network, no threads, no third-party dependency; bool
  + status/out-parameters everywhere; corrupt inputs rejected with
  error codes, never thrown. Tests: test_world_rules (quantize +
  phase + tier_rule + expr_identity), test_lattice_seams
  (adjacent), test_world_fields (purity), test_constants
  (crosscheck) - 6999 + 570 + 1853 + 66 = 9488 Gate 04 checks per
  config, identical in Debug and Release, all exit 0. Proofs:
  quantization bit-exact determinism + floor/trunc asymmetry at
  ULP edges + context-free absolute gz across two columns at
  different places; zero per-row longitude drift (lon index
  bit-identical across latitudes over a 256x9 grid); boundary values
  belong to cell k with ULP neighborhoods exact; antimeridian phase
  continuity (lon 180 and -180 address the same cell; neighbor chain
  +1 across index 2^17); adjacent-chunk edge height delta EXACTLY 0
  at three seams (mid-latitude, antimeridian via a wrap extent,
  0/360 wrap) with each side deriving the face from its own cell
  indices through the phase-locked expression; C2 checkpoints
  (equator ~1.41x wider physical cells vs 45 deg; pole fixed-width
  lattice cells with physical width cos(84.9)/cos(45); antimeridian
  continuity); tier rule re-derived independently (great-circle
  distance -> half-open bands) with determinism + pole-wall
  rejection; INV-02 dense boundary grids (22 lon x 7 lat boundary
  values + ULP neighborhoods, bit-exact builder vs query-style
  re-derivation of the cell, center, and gz expressions); world-field
  purity (perm-table bijection, ECEF-only geodetic-vs-direct
  bit-identity, 1-vs-16 batch/reversed/single-point identity,
  antimeridian + pole-wall gradient-bounded isotropy with a named
  test-local bound 0.01/m derived from the noise shape, INV-14
  default-OFF uniform solidity, Q7 helper arithmetic); constants
  cross-checked against the mean radius and core_geo sources (never
  hardcoded duplicates), wrong quotes fail loudly, the three
  latitude limits verified distinct and ordered. Deviations/notes:
  (1) world_rules links data_layer as well as core_geo - solely for
  the PUBLIC immutable snapshot currency (data_layer/dem_stack.hpp:
  DemColumn/DemSnapshotHandle, the DEM currency the gate prompt says
  world_rules consumes); it never touches data_layer internals (no
  codec, ladder-resolver, fetch, or cache code). (2) Antimeridian-
  crossing DEM extents are handed in as WRAP extents (lon_min >
  lon_max); a non-wrap extent with |lon| > 180 is rejected loudly by
  the column validation (lon values live in [-180, 180]). (3) The
  seven ctest names are fixed by PLAN.md, so the decor primitives
  carry no dedicated suite; minimal determinism/boundary checks are
  folded into lattice.expr_identity (the full decor.scatter suite is
  Gate 12's). (4) kJumpImpulseMPerS is an inline const initialized
  at static-init time, not constexpr - std::sqrt is not constexpr on
  the MSVC toolset (MSBuild 18.12). (5) Design constants introduced
  by this gate (all named + commented in-source per rule 8): lattice
  counts 2^18/2^17, voxel size 1.0 m, bedrock top -1500 m MSL, tier
  band width 2048 m, tier count 8, cave noise scale 1/512 per meter,
  cave air fraction 0.30, octave count 2, perm-table seed 20261231,
  gravity 9.80665, jump height 1.2 m. (6) Cells whose center passes
  the 89.9 soft wall are rejected loudly by the center expression
  (they exist as addresses; the DEM atlas bound 84.9 is the coverage
  limit). (7) The Gate 04 tests are fully synthetic; data/ is neither
  read nor written; --repo-root is accepted for runner/pattern
  consistency with the earlier gate binaries. Test results: cmake -S
  . -B build -A x64; Debug and Release builds zero warnings (/WX)
  zero errors; ctest Debug 24/24 and Release 24/24 (the seven Gate
  04 names plus the seventeen Gate 01/02/03 names); no-arg runs per
  config: test_world_rules 6999 checks, test_lattice_seams 570,
  test_world_fields 1853, test_constants 66 (9488 Gate 04 checks per
  config, identical counts in Debug and Release), all 0 failures;
  every test binary exits 0; repo_ascii_scan clean (77 text files,
  --include-untracked). data/ untouched (read-only gate); no v1 repo
  file modified; v2_handoff/ and .loop/ untouched; no git commands
  run; no image files created.
- gate04_world_rules attempt 2 (2026-12-31, tag v0.4.0-gate04,
  audit-fix pass): No module rebuild; the attempt-1 deliverables
  stand as built. Independent audit returned 1 MAJOR + 3 MINOR
  findings; all four fixed:
  (1) MAJOR INV-07 (column.cpp): desc_sanity rejected a zero lon
  extent (lon_min == lon_max) but not a zero lat extent
  (lat_min_deg == lat_max_deg passed), and not the wrap extent
  lon_min = 180 / lon_max = -180 whose lon_span computes to
  360 - 360 = 0. Either case yielded dlat or dlon = 0.0, so
  column_surface_at_lonlat computed (lat_max - lat)/0.0 or
  (lon_probe - lon_min)/0.0 = NaN/Inf, then
  static_cast<std::int64_t>(std::floor(NaN/Inf)) was undefined
  behavior; on MSVC the result (INT64_MIN) was silently clamped to
  index 0 and a 'valid' surface sample was returned from a
  degenerate grid - violating strict rule 4 / INV-07 (corrupt
  inputs rejected with an error code, never silently accepted or
  fabricated). Fix: desc_sanity now rejects lat_min_deg >=
  lat_max_deg (the strict lat-side counterpart of the lon check;
  non-finite extents were already rejected above), and
  column_validate rejects lon_span <= 0.0 with InvalidDesc after
  computing it (the 180/-180 full-wrap class is the only span == 0
  case; <= 0.0 is the boundary-discipline guard). With width and
  height >= 1 (already checked) and the strict lat test, dlat and
  dlon are then guaranteed > 0; the index clamps (fp edge
  absorption at extent boundaries) are kept and can never mask a
  degenerate grid. Negative tests added to the lattice.quantize
  suite: zero lat extent desc -> column_desc_is_valid and
  column_surface_at_lonlat (interior probe 0.5, 5.0) both
  InvalidDesc with stats.probes == 0 and out_sample untouched
  (!covered, height_m == 0.0); full-wrap 180/-180 desc (32x32,
  probe at lon 180 - inside the degenerate extent, where the
  unfixed code divided by dlon == 0) -> same; near-wrap regression
  guard (179.9/-179.9, the seams-test class) still validates ok.
  column_desc_is_valid had zero prior test coverage - now covered.
  (2) MINOR INV-19 caves envelope (caves.cpp/caves.hpp):
  validate_params_and_ecef accepted any finite positive
  noise_scale_inv_m; a huge scale (1e300) made ecef.x * frequency
  exceed int64 range -> UB floor casts at the octave frequencies.
  Fix: new design constant kCaveNoiseCoordEnvelope =
  4503599627370496.0 (2^52, the largest integer exactly
  representable in binary64) with a boundary-discipline comment;
  validate now rejects InvalidParams when
  sqrt(radial_sq) * noise_scale_inv_m * 2^(noise_octaves - 1)
  exceeds the envelope. Default params sit far inside it (~25k:
  6.4e6 m * (1/512) * 2); predicate shape unchanged (INV-19).
  Negative test added to world_fields.purity:
  noise_scale_inv_m = 1e300 -> InvalidParams, out untouched.
  (3) MINOR SCOPE doc tension (column.hpp): the header claimed
  "hot-loop callers (Gate 05 builders) validate once via
  column_desc_is_valid" while column_surface_at_lonlat re-runs
  full per-call validation. Reworded (comment-only, no behavior
  change): validation is per-call by contract; column_desc_is_valid
  is a pure public validator; a pre-validated probe entry point can
  be added in Gate 05 if the hot path needs it. The
  ColumnError::InvalidDesc and column_desc_is_valid doc comments
  were synced with the new rejection conditions.
  (4) MINOR SCOPE runner script (run_v2_loop.ps1): the diff
  (Invoke-QwenStream streams log lines via StreamWriter with
  AutoFlush and returns Text = "" with the log read from disk) is
  a runner-owner infrastructure change outside the Gate 04
  deliverable list; attributed here, NOT reverted (the current
  runner uses this script and the .loop/logs/*.jsonl files exist).
  Test results: cmake -S . -B build -A x64; Debug and Release
  builds zero warnings (/WX) zero errors; ctest Debug 24/24 and
  Release 24/24 (the seven Gate 04 names plus the seventeen Gate
  01/02/03 names); no-arg runs per config: test_world_rules 7014
  checks, test_lattice_seams 570, test_world_fields 1855,
  test_constants 66 (9505 Gate 04 checks per config, identical
  counts in Debug and Release), all 0 failures; every test binary
  exits 0; repo_ascii green (the repo_ascii ctest entry covers the
  edited files; explicit byte scan of all six edited files: no
  BOM, no bytes outside 0x09/0x0A/0x0D/0x20-0x7E). state.json and
  docs/next_step.md already carried the correct Gate 04 / Gate 05
  values from attempt 1 - unchanged. data/ untouched (read-only
  gate); no v1 repo file modified; v2_handoff/ and .loop/
  untouched; no git commit/push/tag commands run; no image files
  created.
- gate04_world_rules attempt 3 (2026-12-31, tag v0.4.0-gate04,
  audit-fix pass): No module rebuild; the attempt-1/2 deliverables
  stand as built. The attempt-3 independent audit returned 1
  blocking MAJOR + 2 MINOR findings; the MAJOR is fixed and both
  MINORs are dispositioned (the run_v2_loop.ps1 MINOR needs no
  code):
  (1) MAJOR INV-07 (column.cpp, column_validate): the attempt-2
  guard rejected degenerate spans but trusted the division - the
  comment claimed that with width/height >= 1 and strict
  lat_min < lat_max, "dlat and dlon are then guaranteed > 0".
  FALSE in binary64: a positive span with nonzero dims does NOT
  imply span/dims > 0 under denormal rounding (e.g. lon_span =
  numeric_limits<double>::denorm_min() = DBL_TRUE_MIN passes the
  !(lon_span > 0.0) guard, but dlon = denorm_min / 2 = 2^-1075
  lands exactly halfway between 0.0 and the smallest denormal;
  round-half-to-even yields 0.0; same class for dlat with
  height >= 2). column_surface_at_lonlat then computed
  col_f/row_f = positive/0.0 = Inf (or 0/0 = NaN at the extent
  edge); static_cast<std::int64_t>(std::floor(Inf/NaN)) is
  undefined behavior - on MSVC/x64 the result (INT64_MIN) was
  silently clamped to index 0, fabricating a 'valid' surface
  sample with status.ok = true (strict rule 4 / INV-07
  violation; constructible; the attempt-2 negatives covered only
  the exact-zero classes). Fix: column_validate now rejects
  loudly after computing dlat/dlon and before status.ok = true:
  !(out_geometry.dlat > 0.0) || !(out_geometry.dlon > 0.0) ->
  ColumnError::InvalidDesc (the !() form stays loud; NaN is
  impossible there - both numerators > 0 and finite, both dims
  >= 1). The false comment is corrected (span > 0 plus nonzero
  dims do NOT imply positive bin widths under denormal rounding;
  the explicit dlat/dlon guard is the actual boundary
  discipline); the span guard and the index clamps (fp-edge
  absorption) are kept. Soundness: with dlat/dlon > 0 the
  probe-side numerators are bounded ((lon_probe - lon_min) <=
  lon_span, dlon ~= lon_span/width, so col_f <= ~width + 1,
  row_f <= ~height + 1) and the floor casts are well-defined.
  Scope: dlat/dlon are the ONLY caller-supplied divisions in
  world_rules (lattice/tiers divide by fixed constants; caves
  carries the 2^52 envelope guard), so the audit class is
  contained here. column.hpp comments synced (ColumnError::
  InvalidDesc + column_desc_is_valid doc now mention the
  denormal-rounded dlat/dlon rejection; comment-only, no
  behavior change).
  Negative tests added to tests/test_world_rules.cpp
  lattice.quantize (no new ctest names; the attempt-2 negatives
  kept green): denorm_min() == DBL_TRUE_MIN (a language-defined
  value, not a new design constant). Lon case: 2x1 column +
  desc lon extent [0, denorm_min] width 2 -> dlon rounds to 0.0
  (dlat = 0.5 exact > 0); column_desc_is_valid -> InvalidDesc,
  column_surface_at_lonlat (interior probe lon 0.0, lat 10.5 -
  the only representable lons inside the extent are 0.0 and
  denorm_min) -> InvalidDesc with stats.probes == 0 and
  out_sample untouched (!covered, height_m == 0.0). Lat case:
  1x2 column + desc lat extent [0, denorm_min] height 2 -> dlat
  rounds to 0.0 (dlon = 1.0 exact > 0); same assertion set,
  interior probe (lon 0.5, lat 0.0).
  (2) MINOR INV-04 coverage gap (tests/test_lattice_seams.cpp):
  seam 1 evaluated both "sides" through the SAME desc + column,
  so delta == 0 reduced to sampling purity plus bit-identical
  face-index derivation; the composed two-desc adjacent-grid
  scenario was never exercised. Added as seam 1b to
  suite_adjacent: face F = 7290 * kLatticeCellDeg (exact:
  7290 * 45 * 2^-15, ~10.011291503906250); desc A = 32x32
  [F - 0.25, F], desc B = 32x32 [F, F + 0.25] (0.25 dyadic:
  dlon = 2^-7 exact; both extents include F, inclusive);
  column A heights h(r,c) = 500 + r*7 + c (east-edge col 31 =
  531 + r*7), column B heights h(r,c) = 531 + r*7 + c
  (west-edge col 0 = 531 + r*7 = A's edge height), built with
  data::make_dem_column (all covered). The shared-face lon = F
  is probed at lat = 40.0 + (k + 0.5) * 0.01 (k = 0..31, the
  seam-1 sweep) through EACH pair via probe_edge; A lands on
  col 31 (col_f ~ 32 -> clamped, the edge absorbs; the +/-ulp
  jitter of F - (F - 0.25) cannot change A's column), B on
  col 0. check_edge_delta_zero asserts height_m equal, delta ==
  0.0 EXACTLY, gz equal, both covered.
  (3) MINOR SCOPE run_v2_loop.ps1 (carried forward, no action):
  the Invoke-QwenStream rewrite (streaming log lines via
  StreamWriter with AutoFlush; Text = "" with the log read from
  disk) is a runner-owner infrastructure change verified
  self-consistent and outside the Gate 04 deliverable list;
  attributed here, NOT reverted, NOT touched.
  Test results: cmake -S . -B build -A x64; Debug and Release
  builds zero warnings (/WX) zero errors; ctest Debug 24/24 and
  Release 24/24 (the seven Gate 04 names plus the seventeen Gate
  01/02/03 names); all-suite runs per config: test_world_rules
  7028 checks, test_lattice_seams 700, test_world_fields 1855,
  test_constants 66 (9649 Gate 04 checks per config, identical
  counts in Debug and Release - denormal division is
  IEEE-deterministic on x64 SSE2, no /fp:fast), all 0 failures;
  every test binary exits 0; repo_ascii green (the repo_ascii
  ctest entry covers the edited files; explicit byte scan of all
  four edited files - column.cpp, column.hpp, test_world_rules.cpp,
  test_lattice_seams.cpp: no BOM, no bytes outside
  0x09/0x0A/0x0D/0x20-0x7E). state.json and docs/next_step.md
  verified against the required values - unchanged. data/
  untouched (read-only gate); no v1 repo file modified;
  v2_handoff/ and .loop/ untouched; no git commit/push/tag
  commands run; no image files created.
