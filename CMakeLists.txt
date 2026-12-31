cmake_minimum_required(VERSION 3.21)

project(polanaearth VERSION 0.1.0 LANGUAGES CXX)

# Build baseline (docs/ARCHITECTURE.md section 2):
# Windows x64 MSVC, multi-config generator assumed (-A x64), C++20,
# strict flags on EVERY target. Zero warnings is a build error.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BUILD_TESTING "Build unit tests and register ctest entries" ON)

if(MSVC)
  # /W4 warnings as errors, strict conformant mode, on every target.
  add_compile_options(/W4 /permissive- /WX)
endif()

# ---------------------------------------------------------------------------
# core_geo: pure headless math library (no GPU, no I/O, no threads).
# ---------------------------------------------------------------------------
add_library(core_geo STATIC
  src/core_geo/version.cpp
  src/core_geo/earth.cpp
  src/core_geo/geodetic.cpp
  src/core_geo/ecef.cpp
  src/core_geo/enu.cpp
  src/core_geo/cube_sphere.cpp
  src/core_geo/math.cpp
  src/core_geo/conventions.cpp
  src/core_geo/ephemeris.cpp
)
target_include_directories(core_geo PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)

# ---------------------------------------------------------------------------
# data_layer: .plc1/.plb1 codecs, manifest, atomic writer, cache caps
# (Gate 02), and the DEM truth pipeline: precedence ladder, live/raw
# tile sets, fetch-worker seam, immutable snapshots (Gate 03). Gate 02
# is pure file I/O; Gate 03 adds pure resolution plus the ONE fetch
# worker seam (the only std::thread in this module, joined before
# exit). No GPU, no windowing, no network, no third-party dependency.
# Links core_geo for the single-source GENERATOR_VERSION constant
# (core_geo/version.hpp, Q8/Q9).
# ---------------------------------------------------------------------------
add_library(data_layer STATIC
  src/data_layer/plc1.cpp
  src/data_layer/plb1.cpp
  src/data_layer/manifest.cpp
  src/data_layer/atomic_file.cpp
  src/data_layer/cache_caps.cpp
  src/data_layer/dem_stack.cpp
  src/data_layer/dem_live.cpp
  src/data_layer/dem_sparse.cpp
  src/data_layer/dem_fetch.cpp
)
target_link_libraries(data_layer PUBLIC core_geo)

# ---------------------------------------------------------------------------
# world_rules: the pure world rules module (Gate 04). World-fixed
# phase-locked lattice, player-anchored tier bands, absolute-MSL gz
# quantization, one-reference-cos phase, column surface rules, decor
# scatter primitives, and the pure cave/world-field predicate. PURE:
# no I/O, no GPU, no windowing, no network, no threads, no
# third-party dependency. Links data_layer ONLY for the public
# immutable snapshot currency (data_layer/dem_stack.hpp: DemColumn /
# DemSnapshotHandle - the DEM currency world_rules consumes; NEVER
# data_layer internals) and core_geo for the single-source Earth
# constants (C1) and the INV-23 helpers.
# ---------------------------------------------------------------------------
add_library(world_rules STATIC
  src/world_rules/lattice.cpp
  src/world_rules/tiers.cpp
  src/world_rules/column.cpp
  src/world_rules/decor.cpp
  src/world_rules/caves.cpp
  src/world_rules/constants.cpp
)
target_link_libraries(world_rules PUBLIC data_layer core_geo)

# ---------------------------------------------------------------------------
# Tests and tools (Gate 01 ctest names are pinned in docs/PLAN.md:
# core_geo.math, core_geo.geodetic, core_geo.enu, core_geo.conventions,
# repo_ascii). Do not rename; PLAN.md is the authority on test names.
# ---------------------------------------------------------------------------
if(BUILD_TESTING)
  enable_testing()

  add_executable(test_core_geo tests/test_core_geo.cpp)
  target_link_libraries(test_core_geo PRIVATE core_geo)

  # One binary, four dotted suite.check entries; with no argument the
  # binary runs every registered suite.
  foreach(_suite IN ITEMS core_geo.math core_geo.geodetic core_geo.enu core_geo.conventions)
    add_test(NAME ${_suite} COMMAND test_core_geo ${_suite})
  endforeach()

  add_executable(repo_ascii_scan tools/repo_ascii_scan/main.cpp)
  # --include-untracked: scan newly created gate files before git commit.
  add_test(NAME repo_ascii
    COMMAND repo_ascii_scan --repo-root ${CMAKE_CURRENT_SOURCE_DIR} --include-untracked)

  # -----------------------------------------------------------------------
  # Gate 02: data_layer codecs. ctest names are pinned in docs/PLAN.md
  # Gate 02; do not invent other names. Each binary runs the named suite
  # (or every suite with no argument) against the real read-only assets
  # under data/, located via --repo-root.
  # -----------------------------------------------------------------------
  add_executable(test_plc1 tests/test_plc1.cpp)
  target_link_libraries(test_plc1 PRIVATE data_layer)
  add_test(NAME plc1.golden COMMAND test_plc1 plc1.golden --repo-root ${CMAKE_CURRENT_SOURCE_DIR})
  add_test(NAME plc1.roundtrip COMMAND test_plc1 plc1.roundtrip --repo-root ${CMAKE_CURRENT_SOURCE_DIR})

  add_executable(test_plb1 tests/test_plb1.cpp)
  target_link_libraries(test_plb1 PRIVATE data_layer)
  add_test(NAME plb1.roundtrip COMMAND test_plb1 plb1.roundtrip --repo-root ${CMAKE_CURRENT_SOURCE_DIR})
  add_test(NAME plb1.layout COMMAND test_plb1 plb1.layout --repo-root ${CMAKE_CURRENT_SOURCE_DIR})

  add_executable(test_manifest tests/test_manifest.cpp)
  target_link_libraries(test_manifest PRIVATE data_layer)
  add_test(NAME manifest.parse COMMAND test_manifest manifest.parse --repo-root ${CMAKE_CURRENT_SOURCE_DIR})

  # atomic_io.torn is the ONLY Gate 02 binary allowed to use
  # std::thread (concurrent reader during replace, INV-08).
  add_executable(test_atomic_io tests/test_atomic_io.cpp)
  target_link_libraries(test_atomic_io PRIVATE data_layer)
  add_test(NAME atomic_io.torn COMMAND test_atomic_io atomic_io.torn --repo-root ${CMAKE_CURRENT_SOURCE_DIR})

  add_executable(test_cache_caps tests/test_cache_caps.cpp)
  target_link_libraries(test_cache_caps PRIVATE data_layer)
  add_test(NAME cache_caps.order COMMAND test_cache_caps cache_caps.order --repo-root ${CMAKE_CURRENT_SOURCE_DIR})

  # -----------------------------------------------------------------------
  # Gate 03: DEM truth pipeline. ctest names are pinned in docs/PLAN.md
  # Gate 03; do not invent other names. Suites are fully synthetic (no
  # real assets are read; data/ is read-only for this gate).
  # dem_fetch.fake is the ONLY Gate 03 binary allowed to use
  # std::thread (the dem_fetch worker seam, INV-15).
  # -----------------------------------------------------------------------
  add_executable(test_dem_precedence tests/test_dem_precedence.cpp)
  target_link_libraries(test_dem_precedence PRIVATE data_layer)
  add_test(NAME dem_precedence.ladder COMMAND test_dem_precedence dem_precedence.ladder --repo-root ${CMAKE_CURRENT_SOURCE_DIR})
  add_test(NAME dem_precedence.holes COMMAND test_dem_precedence dem_precedence.holes --repo-root ${CMAKE_CURRENT_SOURCE_DIR})

  add_executable(test_dem_fetch tests/test_dem_fetch.cpp)
  target_link_libraries(test_dem_fetch PRIVATE data_layer)
  add_test(NAME dem_fetch.fake COMMAND test_dem_fetch dem_fetch.fake --repo-root ${CMAKE_CURRENT_SOURCE_DIR})
  add_test(NAME dem_fetch.parent_backfill COMMAND test_dem_fetch dem_fetch.parent_backfill --repo-root ${CMAKE_CURRENT_SOURCE_DIR})

  add_executable(test_dem_snapshots tests/test_dem_snapshots.cpp)
  target_link_libraries(test_dem_snapshots PRIVATE data_layer)
  add_test(NAME dem_snapshots.immutable COMMAND test_dem_snapshots dem_snapshots.immutable --repo-root ${CMAKE_CURRENT_SOURCE_DIR})

  # -----------------------------------------------------------------------
  # Gate 04: world_rules. ctest names are pinned in docs/PLAN.md Gate 04;
  # do not invent other names. Suites are fully synthetic (no real assets
  # are read; data/ is read-only for this gate). No std::thread in any
  # Gate 04 binary (world_rules is pure).
  # -----------------------------------------------------------------------
  add_executable(test_world_rules tests/test_world_rules.cpp)
  target_link_libraries(test_world_rules PRIVATE world_rules)
  add_test(NAME lattice.quantize COMMAND test_world_rules lattice.quantize --repo-root ${CMAKE_CURRENT_SOURCE_DIR})
  add_test(NAME lattice.phase COMMAND test_world_rules lattice.phase --repo-root ${CMAKE_CURRENT_SOURCE_DIR})
  add_test(NAME lattice.tier_rule COMMAND test_world_rules lattice.tier_rule --repo-root ${CMAKE_CURRENT_SOURCE_DIR})
  add_test(NAME lattice.expr_identity COMMAND test_world_rules lattice.expr_identity --repo-root ${CMAKE_CURRENT_SOURCE_DIR})

  add_executable(test_lattice_seams tests/test_lattice_seams.cpp)
  target_link_libraries(test_lattice_seams PRIVATE world_rules)
  add_test(NAME seams.adjacent COMMAND test_lattice_seams seams.adjacent --repo-root ${CMAKE_CURRENT_SOURCE_DIR})

  add_executable(test_world_fields tests/test_world_fields.cpp)
  target_link_libraries(test_world_fields PRIVATE world_rules)
  add_test(NAME world_fields.purity COMMAND test_world_fields world_fields.purity --repo-root ${CMAKE_CURRENT_SOURCE_DIR})

  add_executable(test_constants tests/test_constants.cpp)
  target_link_libraries(test_constants PRIVATE world_rules)
  add_test(NAME constants.crosscheck COMMAND test_constants constants.crosscheck --repo-root ${CMAKE_CURRENT_SOURCE_DIR})
endif()