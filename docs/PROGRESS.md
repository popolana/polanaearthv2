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
