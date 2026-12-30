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
endif()