GATE 01 - CMake scaffold + core_geo pure math

GOAL
Create the v2 build scaffold and the pure core_geo module: Earth
constants, geodetic/ECEF/ENU math in double, cube-sphere basis,
vector/matrix/quaternion math, and pitch/yaw conventions, with unit
tests and a repo-wide ASCII/BOM scan. This gate introduces NO GPU,
windowing, network, or third-party dependency of any kind. Pure
headless math only.

READ FIRST (in this order)
1. docs/ARCHITECTURE.md - sections 1 (module boundaries), 2 (build
   baseline), 3 (Q1-Q9), 4 (C1-C6). Locked decisions this gate must
   honor: mean sphere R = 6,371,000 m labeled "mean sphere" and NEVER
   "WGS84" (C1); single pitch convention, legacy inputs converted once
   at the boundary (INV-21); derived constants are derived, never
   hardcoded duplicates (INV-23); ASCII-only, no BOM, no exceptions
   (INV-24).
2. docs/DATA_FORMATS.md - not needed for code this gate, but do not
   contradict it.
3. docs/PLAN.md - Gate 01 entry: exact file list and acceptance ctest
   names.

STRICT RULES
1. Do NOT modify anything under v2_handoff/ or .loop/.
2. Pure ASCII only in every file you create or edit (bytes 0x09, 0x0A,
   0x0D, and 0x20-0x7E only). No BOM, no smart quotes, no em dashes,
   no emojis.
3. Do NOT run git commit, git push, git tag, or gh release commands.
   The external PowerShell runner owns all git and GitHub Release
   publishing.
4. NO GPU code, NO Win32/windowing code, NO network code, NO
   third-party libraries. core_geo is pure std C++20. No exceptions:
   error signalling is bool + status/out-parameters.
5. CMake: multi-config generator (Visual Studio), -A x64, C++20,
   /W4 /permissive- /WX on every target (zero warnings is a build
   error). Never use per-target --clean-first. ctest must be enabled.
6. Every executable and test binary exits cleanly (code 0). This gate
   has no threads; keep it that way.
7. Never invent unverified numbers. Design constants you introduce
   must be named and commented; do not quote v1 figures as facts.

DELIVERABLES

1. CMakeLists.txt (root)
   - project(polanaearth), C++20, multi-config VS generator assumed.
   - Options: BUILD_TESTING on; strict flags applied globally to all
     targets: /W4 /permissive- /WX (MSVC).
   - Targets: core_geo (static lib), repo_ascii_scan (exe, ctest name
     repo_ascii), test_core_geo (exe registering the four dotted ctest
     entries core_geo.math / core_geo.geodetic / core_geo.enu /
     core_geo.conventions).
   - No install rules, no external deps, no fetch-content.

2. src/core_geo/ (namespace polanaearth::geo, header + cpp as
   appropriate)
   - version.hpp: kGateVersion (int, = 1) and kGeneratorVersion
     (string "v2-gate01"); single source for both, per ARCHITECTURE
     Q8/Q9.
   - earth.hpp: kEarthMeanRadiusM = 6371000.0 with a comment stating
     it is a MEAN SPHERE radius, never a WGS84 ellipsoid radius (C1);
     degrees<->radians; no other planetary constants.
   - geodetic.hpp / ecef.hpp: spherical geodetic (lon_deg, lat_deg)
     <-> ECEF double conversion on the mean sphere; clamping rules
     documented (reject non-finite; behavior at |lat| > 89.9 defined
     and tested - outputs untouched on failure, the v1 pattern).
   - enu.hpp: ENU tangent frame construction from a geodetic point;
     local ENU vector <-> world delta conversions in double.
   - cube_sphere.hpp: cube-sphere face basis (face ids, per-face UV
     mapping helpers) on the mean sphere; direction <-> face/UV
     round-trip helpers.
   - math.hpp: double vec2/vec3/vec4, mat3/mat4, quaternion basics
     (rotate, look-direction build). No allocation-policy surprises:
     plain structs and inline math, no heap in the hot paths.
   - conventions.hpp: the ONE pitch/heading convention (pitch 0 =
     horizon, -89 nadir, +89 zenith; yaw = heading) plus a
     legacy-input conversion helper used exactly once at input
     boundaries (INV-21); derived-constant cross-check helpers where
     applicable (INV-23, e.g. meters-per-degree from the mean radius).

3. tests/test_core_geo.cpp (one self-checking main, exit 0 on pass;
   default run executes every registered suite)
   - ctest registrations (dotted suite.check names, EXACTLY as pinned
     in docs/PLAN.md Gate 01; do not invent other names):
     core_geo.math, core_geo.geodetic, core_geo.enu, core_geo.conventions
   - Suite contents (each content group registers under exactly one of
     the four names above; no fifth suite):
     - core_geo.math: vec2/vec3/vec4, mat3/mat4, quaternion basics;
       cube-sphere direction <-> face/UV round-trip over sampled
       directions plus pole and face-edge boundary cases (exact
       multiples, the ULP-boundary class); derived-constant
       cross-checks against the mean radius (INV-23).
     - core_geo.geodetic: geodetic -> ECEF -> geodetic error bounds at
       global scale (target: sub-millimeter on the mean sphere; state
       the bound as a named constant) and long-flight drift over an
       integrated great-circle path (INV-01); non-finite and
       |lat| > 89.9 rejection leaves outputs untouched.
     - core_geo.enu: basis orthonormality and east/north/up sanity at
       several latitudes including near-pole (|lat| <= 89.9).
     - core_geo.conventions: pitch/heading round-trip with the legacy
       conversion applied exactly once (INV-21); pole rejection leaves
       outputs untouched.
   - NEVER memcmp struct padding; compare fields (INV-13 discipline).

4. tools/repo_ascii_scan/ (ctest name: repo_ascii, INV-24)
   - Scans every tracked text file in the repo (skip .git, build/,
     runs/, and binary extensions): bytes must be 0x09, 0x0A, 0x0D,
     or 0x20-0x7E; no UTF-8 BOM (EF BB BF) at file start; report the
     offending file and byte offset; exit 0 when clean.
   - Must pass on the repo as it stands after this gate (all docs are
     ASCII; verify, do not assume).

5. docs/PROGRESS.md - append a concise Gate 01 entry: what was built,
   any deviations from this prompt, test results.

6. state.json - update before exiting:
   - schema_version: 1, status: "CONTINUE" (no human checkpoint
     defined for Gate 01), current_step_id: "gate01_core_geo",
     current_step_title: "Gate 01: CMake scaffold and core_geo pure
     math", release_tag: "v0.1.0-gate01",
     release_title: "Gate 01: CMake scaffold and core_geo pure math",
     is_prerelease: true, needs_human_checkpoint: false,
     human_checkpoint_id: "", human_checkpoint_notes: "",
     next_step_id: "gate02_data_layer_codecs", next_step_title:
     "Gate 02: data_layer codecs and golden round-trips",
     next_prompt_file: "docs/next_step.md", summary_file:
     "docs/PROGRESS.md". Write the Gate 02 prompt (overwrite
     docs/next_step.md) per the Gate 02 entry in docs/PLAN.md,
     self-contained, with the same rule/contract structure as this
     file; Gate 02 must resolve the [VERIFY-IN-GATE-02] items listed
     in docs/DATA_FORMATS.md section 7.

ACCEPTANCE (all must pass before you report done)
- cmake -S . -B build -A x64 && cmake --build build --config Debug
  && cmake --build build --config Release: zero warnings (/WX), zero
  errors.
- ctest --test-dir build -C Debug and -C Release: core_geo.math,
  core_geo.geodetic, core_geo.enu, core_geo.conventions, and
  repo_ascii all pass (5 tests per config, 10 total); every test
  binary exits 0. Names must match docs/PLAN.md Gate 01 exactly.
- All new files pure ASCII, no BOM.

RUNNER CONTRACT (MANDATORY)
- Expected current_step_id in state.json: gate01_core_geo.
- Do NOT run git commit, git push, git tag, or gh release commands.
  The PowerShell runner verifies ASCII/BOM, builds Debug+Release,
  runs ctest Debug+Release, executes an independent read-only audit,
  commits, tags, pushes, and publishes GitHub Release bundles.
- Keep all tracked files strictly pure ASCII (no BOM, no emojis).
- Never modify files inside v2_handoff/ or .loop/.
- This step produces no visual captures; do not create
  runs/phase0_arch/release_shots/ or any image files.
- Before exiting, update docs/PROGRESS.md, write the prompt for the
  next gate into docs/next_step.md (Gate 02, per PLAN.md), and update
  state.json with a UNIQUE release_tag and status (CONTINUE,
  HUMAN_CHECKPOINT, COMPLETE, or BLOCKED).