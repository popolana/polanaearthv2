GATE 02 - data_layer codecs and golden round-trips

GOAL
Build the src/data_layer module: the .plc1 tile codec, the .plb1
biome mask codec, the manifest.json reader, the atomic file writer,
and the cache caps / deterministic eviction-order primitives. Pure
file I/O only: NO GPU, NO windowing, NO network, NO third-party
dependency of any kind. Prove the codecs with golden round-trips
against the REAL v1 assets in data/cache_earth and data/cache
(read-only), and resolve every [VERIFY-IN-GATE-02] item listed in
docs/DATA_FORMATS.md section 7, pinning the verified facts back into
that document.

READ FIRST (in this order)
1. docs/DATA_FORMATS.md - section 2 (.plc1 layout + the magic
   byte-spelling asymmetry warning), section 3 (.plb1 layout +
   row-0-south rule), section 5 (manifest + cache dir naming),
   section 6 (v2 cache policy + the atomic writer), section 7 (the
   three [VERIFY-IN-GATE-02] items this gate MUST resolve). The byte
   layouts were verified 2026-12-31 against the v1 serializer source;
   never contradict them without new on-disk evidence.
2. docs/ARCHITECTURE.md - section 1.2 (data_layer boundaries: owns
   ALL disk state, publishes immutable shared snapshots), Q8 (schema
   versioning: v1 formats frozen at version 1 and read EXACTLY;
   v2-native manifests start at schema_version 2 + GENERATOR_VERSION;
   per-file integrity is the .plc1/.plb1 payload checksum, never a
   manifest field), C3 (LRU disk cap 2048 PNGs, sidecar access index,
   deterministic eviction, protected classes), INV-08 (atomic tile
   writes), INV-09 (deterministic eviction + caps), INV-13 (field-wise
   comparison, never memcmp padding), INV-18 (file-only counting: a
   directory is not a file).
3. docs/PLAN.md - Gate 02 entry: exact file list and acceptance ctest
   names.

STRICT RULES
1. Do NOT modify anything under v2_handoff/ or .loop/.
2. Pure ASCII only in every file you create or edit (bytes 0x09, 0x0A,
   0x0D, and 0x20-0x7E only). No BOM, no smart quotes, no em dashes,
   no emojis.
3. Do NOT run git commit, git push, git tag, or gh release commands.
   The external PowerShell runner owns all git and GitHub Release
   publishing.
4. NO GPU code, NO window/UI code, NO network code, NO third-party
   libraries. File I/O uses the standard library plus MoveFileExW for
   the single-step atomic replace only, which DATA_FORMATS.md section
   6 sanctions. Error signalling is bool + status/out-parameters;
   corrupt or unparseable inputs are rejected with an error code,
   never silently accepted, never thrown across module boundaries.
5. data/cache_earth and data/cache are READ-ONLY for this gate. Golden
   tests read the real assets in place; writers only ever write into a
   scratch location the test owns (never into data/). The v1 repo at
   C:\Games\AI\polanaearth is read-only reference material.
6. CMake: keep the Gate 01 baseline - multi-config generator
   (Visual Studio), -A x64, C++20, /W4 /permissive- /WX on every
   target (zero warnings is a build error), ctest enabled. Never use
   per-target --clean-first. No install rules, no external deps, no
   fetch-content.
7. Threads: only the atomic_io.torn test may use std::thread (the
   concurrent reader, INV-08). Every thread is joined before exit and
   every binary exits 0. No other gate code spawns threads.
8. Never invent unverified numbers. Design constants you introduce
   must be named and commented; do not quote v1 figures as facts.
   Counts quoted in docs were verified 2026-12-31 by file-only scans
   (INV-18); re-verify on disk before relying on any count.

DELIVERABLES

1. CMakeLists.txt (extend the Gate 01 root file)
   - data_layer static library from
     src/data_layer/{plc1,plb1,manifest,atomic_file,cache_caps}.
     {hpp,cpp}, linking core_geo where needed.
   - Test executables, one per file, per the PLAN.md Gate 02 file
     list: tests/test_plc1.cpp, tests/test_plb1.cpp,
     tests/test_manifest.cpp, tests/test_atomic_io.cpp,
     tests/test_cache_caps.cpp.
   - ctest registrations EXACTLY as pinned in docs/PLAN.md Gate 02;
     do not invent other names:
     plc1.golden, plc1.roundtrip, plb1.roundtrip, plb1.layout,
     manifest.parse, atomic_io.torn, cache_caps.order.
   - All five Gate 01 ctest entries keep passing unchanged
     (core_geo.math, core_geo.geodetic, core_geo.enu,
     core_geo.conventions, repo_ascii); repo_ascii_scan must stay
     green over every new file this gate adds.
   - Namespace convention follows Gate 01 (polanaearth::geo):
     use polanaearth::data for data_layer.

2. src/data_layer/ (namespace polanaearth::data, header + cpp)
   - plc1: reader + writer for the .plc1 tile format, byte-for-byte
     per DATA_FORMATS.md section 2. 24-byte header; magic compared as
     the u32 VALUE 0x504C4331, NEVER byte-compared against the ASCII
     string "PLC1" (the on-disk bytes are 31 43 4C 50); version u16 =
     1; width/height u16; nodata_value f32; provenance u8 (0
     RealData, 1 FallbackStub, 2 NoDataMasked); byte 15 is struct
     padding for u64 checksum alignment: readers must NOT validate
     it, writers must write 0; checksum u64 over the payload block
     only. Validation order: magic, version, provenance validity,
     exact file size, checksum; error codes BadMagic /
     VersionMismatch / ChecksumMismatch / InvalidGeometry. Payload:
     pixel_count f32 heights row-major row 0 first (absolute MSL
     meters), pixel_count u8 material ids, then 1 canonical
     payload-provenance byte synced with header byte 14. File size =
     24 + pixel_count * 5 + 1. NEVER hardcode tile dimensions: read
     width/height from the header and derive pixel_count (cache_earth
     l5 tiles are 112x112 but the data/cache l3 tile is 96x96).
   - plb1: reader + writer for the .plb1 biome mask, byte-for-byte
     per DATA_FORMATS.md section 3. 56-byte header: magic u32
     0x31424C50 whose on-disk bytes 50 4C 42 31 DO spell "PLB1" (the
     opposite of the .plc1 asymmetry; do not assume the two formats
     behave alike); version u32 = 1; lod u32; crs_tag u32; width
     u32; height u32; lat_min/lat_max/lon_min/lon_max f64. Payload at
     offset 56: width * height u8 biome classes, row-0-SOUTH (row 0 =
     lat_min, column 0 = west, i.e. GeoTIFF north-up flipped).
     BiomeClass enum: 0 Unknown, 1 Water, 2 Forest, 3 Shrubland,
     4 Grassland, 5 BareRock, 6 SnowIce, 7 WetlandMoss. Validation:
     magic, version, dimensions, exact file size, bound ordering;
     reject huge/corrupt dimensions.
   - manifest: manifest.json reader, plus a v2 writer used only by
     tests/scratch code. Per DATA_FORMATS.md section 5: NO per-file
     checksum field exists and none may be written; the top-level
     schema_version is observed as the STRING "1" in v1 files and
     parsers must accept a string; v2-written manifests use
     schema_version 2 plus the GENERATOR_VERSION string (single
     source: src/core_geo/version.hpp kGeneratorVersion, Q8/Q9 -
     never hardcode a second copy). The authoritative field list,
     types, and top-level shape are the section 7 verification
     target (DELIVERABLES item 4): inspect the v1 headers read-only
     and pin the result in DATA_FORMATS.md before coding the parser.
   - atomic_file: the atomic writer per DATA_FORMATS.md section 6 -
     write a .tmp sibling, single-step replace-exist via MoveFileExW
     with bounded retries, target file intact on failure, readers
     never see a partial file (INV-08). Every v2 write path (v2
     manifests, future caches) goes through this one writer.
   - cache_caps: cap + deterministic eviction-order primitives per
     ARCHITECTURE.md C3 and INV-09: a named cap constant (2048 for
     the raw terrarium set, per C3), LRU order from an explicit
     sidecar-style access index (deterministic, never file mtime), a
     documented deterministic tie-break for equal-age entries,
     protected classes exposed as a policy primitive (zoom <= 5 and
     active-streaming-window tiles are never evicted; Gate 11 wires
     the live window), and a file-only disk-scan comparison helper
     (INV-18: directory entries are never counted).

3. tests/ (five self-checking mains, each exits 0 on pass; a
   no-argument or suite-argument run of each binary executes its own
   registered suites)
   - test_plc1.cpp -> plc1.golden + plc1.roundtrip.
     golden: decode the real data/cache_earth tiles (64 .plc1 files,
     each 112x112 float32 samples) read-only; assert the exact byte
     layout: 24-byte header fields, magic u32 0x504C4331, file size
     62745 = 24 + 112*112*5 + 1 for every tile, payload order (heights
     row-major row 0 first, then material ids, then the canonical
     provenance byte), header provenance byte 14 synced with the
     payload provenance byte, checksum recomputation over the payload
     only, byte 15 padding observed (not validated, per the reader
     rule). roundtrip: write/read a synthetic tile through the
     writer; assert byte-identical payload and FIELD-WISE header
     equality (NEVER memcmp struct padding; INV-13 discipline).
     Corrupt-reject: flip the magic, bump the version, truncate the
     file, corrupt the payload -> each yields the matching error code
     with outputs untouched.
   - test_plb1.cpp -> plb1.roundtrip + plb1.layout.
     layout: read the real data/cache/biome_grid_l3_c4326.plb1
     (1048632 bytes = 56 + 1024*1024; first 12 bytes
     50 4c 42 31 | 01 00 00 00 | 03 00 00 00) and prove the row-0-
     south layout against it: row 0 maps to lat_min, column 0 maps
     to lon_min, bound ordering sane (lat_min <= lat_max,
     lon_min <= lon_max), lod/crs_tag consistent with the data/cache
     manifest entry for that file. roundtrip: synthetic write/read/
     corrupt-reject like plc1.
   - test_manifest.cpp -> manifest.parse. Parse the real
     data/cache/manifest.json and data/cache_earth/manifest.json
     read-only against the schema pinned from the section 7
     verification; schema_version accepted as a string; every pinned
     entry field type-checked; malformed JSON or a missing required
     field rejects loudly with an error code.
   - test_atomic_io.cpp -> atomic_io.torn. Concurrent reader during
     replace (INV-08): a reader loop and a replace loop run
     together; every successful read yields a complete, checksum-
     valid file (never a partial); the target is intact on injected
     failure; bounded retries exercised; all threads joined; exit 0.
   - test_cache_caps.cpp -> cache_caps.order. Cap + tie-break
     ordering (INV-09): at the cap boundary the eviction order is
     deterministic and reproducible across repeated runs; equal-age
     entries fall to the documented tie-break; protected classes
     survive eviction; the cap-comparison helper matches a file-only
     disk scan (INV-18).
   - Asset discovery: tests locate data/ relative to the repo root
     (compile-time path or a CLI-passed path). If a golden asset is
     MISSING, the test FAILS with a clear diagnostic - goldens never
     silently pass or skip. Never write into data/.
   - All suites run green in Debug AND Release; byte-exactness must
     not depend on the configuration.

4. Resolve the [VERIFY-IN-GATE-02] items (docs/DATA_FORMATS.md
   section 7) and pin the results back into docs/DATA_FORMATS.md:
   a. manifest.json exact schema: inspect the v1 repo READ-ONLY at
      C:\Games\AI\polanaearth - src/ingest/manifest_registry.hpp and
      src/cache/cache_index.hpp (verified present 2026-12-31).
      Cross-check against the real data/cache/manifest.json and
      data/cache_earth/manifest.json on disk. Then rewrite section 5
      with the authoritative field names, types, and top-level shape,
      and mark section 7 resolved: keep the section, annotate each
      item with its verified outcome and date. The section 5 observed
      field list (lod, tile_x, tile_y, crs, width, height,
      nodata_cells, provider_version, file_name, lat_min, lat_max,
      lon_min, lon_max) is a sample, NOT the contract.
   b. Confirm all 64 data/cache_earth tiles decode at 112x112 under
      the section 2 schema - this is what plc1.golden proves; record
      the confirmed outcome in section 7.
   c. Confirm the .plb1 row-0-south layout against
      data/cache/biome_grid_l3_c4326.plb1 on disk - plb1.layout
      proves it; record the confirmed outcome in section 7.
   If a verified item contradicts the current DATA_FORMATS.md text,
   the on-disk evidence wins: fix the doc and note the correction in
   docs/PROGRESS.md.

5. docs/PROGRESS.md - append a concise Gate 02 entry: what was built,
   the three section 7 resolutions, any deviations from this prompt,
   test results (both configs, check counts).

6. state.json - update before exiting:
   - schema_version: 1, status: "CONTINUE" (no human checkpoint
     defined for Gate 02), current_step_id: "gate02_data_layer_codecs",
     current_step_title: "Gate 02: data_layer codecs and golden
     round-trips", release_tag: "v0.2.0-gate02", release_title:
     "Gate 02: data_layer codecs and golden round-trips",
     is_prerelease: true, needs_human_checkpoint: false,
     human_checkpoint_id: "", human_checkpoint_notes: "",
     next_step_id: "gate03_dem_truth_pipeline", next_step_title:
     "Gate 03: DEM truth pipeline", next_prompt_file:
     "docs/next_step.md", summary_file: "docs/PROGRESS.md".
   Write the Gate 03 prompt (overwrite docs/next_step.md) per the
   Gate 03 entry in docs/PLAN.md, self-contained, with the same
   rule/contract structure as this file.

ACCEPTANCE (all must pass before you report done)
- cmake -S . -B build -A x64 && cmake --build build --config Debug
  && cmake --build build --config Release: zero warnings (/WX), zero
  errors.
- ctest --test-dir build -C Debug and -C Release: the seven Gate 02
  names (plc1.golden, plc1.roundtrip, plb1.roundtrip, plb1.layout,
  manifest.parse, atomic_io.torn, cache_caps.order) AND the five
  Gate 01 names (core_geo.math, core_geo.geodetic, core_geo.enu,
  core_geo.conventions, repo_ascii) all pass (12 tests per config,
  24 total); every test binary exits 0.
- data/ assets untouched (read-only gate); no v1 repo file modified.
- All new files pure ASCII, no BOM.

RUNNER CONTRACT (MANDATORY)
- Expected current_step_id in state.json: gate02_data_layer_codecs.
- Do NOT run git commit, git push, git tag, or gh release commands.
  The PowerShell runner verifies ASCII/BOM, builds Debug+Release,
  runs ctest Debug+Release, executes an independent read-only audit,
  commits, tags, pushes, and publishes GitHub Release bundles.
- Keep all tracked files strictly pure ASCII (no BOM, no emojis).
- Never modify files inside v2_handoff/ or .loop/. Never modify the
  v1 repo (C:\Games\AI\polanaearth) - read-only reference only.
- This step produces no visual captures; do not create
  runs/gate02_data_layer_codecs/release_shots/ or any image files.
- Before exiting, update docs/PROGRESS.md, write the prompt for the
  next gate into docs/next_step.md (Gate 03, per PLAN.md), and update
  state.json with a UNIQUE release_tag and status (CONTINUE,
  HUMAN_CHECKPOINT, COMPLETE, or BLOCKED).

---
RUNNER CONTRACT (MANDATORY)
- Expected current_step_id in state.json: gate02_data_layer_codecs
- Do NOT run git commit, git push, git tag, or gh release commands.
  The PowerShell runner verifies ASCII/BOM, builds Debug+Release,
  runs ctest Debug+Release, executes an independent read-only audit,
  commits, tags, pushes, and publishes GitHub Release bundles.
- Keep all tracked files strictly pure ASCII (no BOM, no emojis).
- Never modify files inside v2_handoff/ or .loop/.
- If the step produces visual captures meant for the release page,
  save them under runs/gate02_data_layer_codecs/release_shots/ (never
  commit images to git). This folder is cleared before each attempt,
  so regenerate shots on retry.
- Before exiting, update docs/PROGRESS.md, write the prompt for the
  next gate into next_prompt_file (if not COMPLETE), and update
  state.json with a UNIQUE release_tag, release_title, optional
  run_research (true only for high-risk/unknown next gates), and
  status (CONTINUE, HUMAN_CHECKPOINT, COMPLETE, or BLOCKED).