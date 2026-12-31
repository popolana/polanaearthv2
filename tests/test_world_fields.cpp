// test_world_fields.cpp - self-checking purity tests for the
// world_rules cave/world-field predicate (Gate 04, INV-19 / INV-14).
//
// One registered suite (ctest name pinned in docs/PLAN.md Gate 04):
// world_fields.purity. Run with the suite name argument, or with no
// argument, to run every registered suite. Exit code 0 on pass.
// No threads.
//
// Usage: test_world_fields [suite-name] [--repo-root <path>]
//
// INV-19 proofs:
//   - ECEF-only inputs: the field is a pure function of the ECEF
//     world position; the geodetic convenience path and the direct
//     ECEF path are bit-identical (the SAME expression tree).
//   - 1-vs-16 identity: one batched evaluation vs 16 partitioned
//     evaluations (including reversed batch order) is bit-identical;
//     a point evaluated alone equals the point evaluated in batch.
//   - pole/antimeridian isotropy: spatially adjacent points across
//     the antimeridian and near the pole wall have field values
//     within the analytic noise-gradient bound (no coordinate
//     singularity); lon-wrap representations of the same point are
//     bit-identical (core_geo normalizes lon inside the ECEF
//     conversion).
//   - permutation-table value noise: the table is a bijection on
//     0..255; the noise is deterministic and range-bounded.
// INV-14: caves default OFF; with the flag OFF the field is
// uniformly solid (flag-OFF parity shape, measured at Gate 13).
// Q7 budget shape: the band-skip and resolution-block helpers are
// pinned-constant arithmetic (measured by polana_bench at Gate 13).
//
// Gate 04 suites are fully synthetic: no real assets are read (data/
// is read-only for this gate and is NOT touched); --repo-root is
// accepted for runner/pattern consistency with the earlier gate
// binaries.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

#include "core_geo/ecef.hpp"
#include "core_geo/math.hpp"
#include "world_rules/caves.hpp"
#include "world_rules/constants.hpp"

using namespace polanaearth::world;
namespace geo = polanaearth::geo;

// ---------------------------------------------------------------------------
// Tiny check framework (same pattern as the Gate 02/03 tests)
// ---------------------------------------------------------------------------

static int g_failures = 0;
static int g_checks = 0;
static const char* g_suite = "?";

static void check_true(bool cond, const char* expr, const char* file,
                       int line) {
  ++g_checks;
  if (!cond) {
    ++g_failures;
    std::printf("FAIL [%s] %s (%s:%d)\n", g_suite, expr, file, line);
  }
}

#define CHECK(cond) check_true((cond), #cond, __FILE__, __LINE__)

// ---------------------------------------------------------------------------
// Argument helpers
// ---------------------------------------------------------------------------

struct TestArgs {
  std::string suite;
  std::string repo_root;
};

static bool parse_args(int argc, char** argv, TestArgs& out) {
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--repo-root") == 0 && i + 1 < argc) {
      out.repo_root = argv[++i];
    } else if (argv[i][0] == '-') {
      std::printf("unknown argument: %s\n", argv[i]);
      return false;
    } else if (out.suite.empty()) {
      out.suite = argv[i];
    } else {
      std::printf("unexpected extra argument: %s\n", argv[i]);
      return false;
    }
  }
  return true;
}

// ---------------------------------------------------------------------------
// Test-local DESIGN constant: the isotropy gradient bound.
// Derivation (caves.hpp noise shape): two octaves, base scale
// 1/512 per meter, amplitudes 1 and 0.5 normalized by 1.5; the
// trilinear value-noise slope per axis is at most the octave
// frequency per meter, so the gradient magnitude is at most
// sqrt(3) * (1*(1/512) + 0.5*(2/512)) / 1.5 ~= 0.00454 per meter.
// 0.01 per meter is a safe loose bound (test-local, named per
// rule 8; the module itself never uses it).
// ---------------------------------------------------------------------------
static constexpr double kFieldIsotropyBoundPerM = 0.01;

// Builds the ECEF position of a geodetic point at an absolute-MSL
// height (the SAME expression tree as the builder, INV-02).
static geo::EcefPoint make_ecef(double lon_deg, double lat_deg,
                                double height_m) {
  const geo::GeodeticPoint g = {lon_deg, lat_deg};
  geo::EcefPoint ecef;
  const bool ok = geo::ecef_from_geodetic(
      g, geo::kEarthMeanRadiusM + height_m, ecef);
  if (!ok) {
    std::printf("FAIL [%s] ecef construction rejected\n", g_suite);
    ++g_failures;
  }
  return ecef;
}

// ---------------------------------------------------------------------------
// Suite: world_fields.purity
// ---------------------------------------------------------------------------

static void suite_purity(const TestArgs& args) {
  g_suite = "world_fields.purity";
  (void)args;

  WorldFieldParams params;  // defaults: caves OFF (INV-14)
  params.caves_enabled = true;

  // --- INV-14 default OFF: the parameter type defaults to OFF, and
  // with the flag OFF the field is uniformly solid (no carving). ---
  {
    WorldFieldParams default_params;
    CHECK(!default_params.caves_enabled);  // default OFF
    for (int k = 0; k < 16; ++k) {
      const geo::EcefPoint ecef =
          make_ecef(10.0 + k * 0.05, 40.0 + (k % 4) * 0.05, 100.0);
      bool solid = false;
      CHECK(world_field_is_solid(default_params, ecef, solid).ok);
      CHECK(solid);  // uniformly solid with caves OFF
    }
    // With the flag ON the field carves: over a 64-point sweep both
    // classes appear (the carve fraction is a design parameter, not
    // a universal constant; the sweep is deterministic).
    bool saw_air = false;
    bool saw_solid = false;
    for (int k = 0; k < 64; ++k) {
      const geo::EcefPoint ecef = make_ecef(10.0 + (k % 8) * 0.05,
                                            40.0 + (k / 8) * 0.05,
                                            100.0 + k);
      bool solid = false;
      CHECK(world_field_is_solid(params, ecef, solid).ok);
      saw_air = saw_air || !solid;
      saw_solid = saw_solid || solid;
    }
    CHECK(saw_air && saw_solid);
  }

  // --- permutation-table value noise: the table is a bijection on
  // 0..255 (the design-constant generation rule is sound), and the
  // noise is deterministic and range-bounded. ---
  {
    bool seen[256] = {false};
    for (std::uint32_t i = 0; i < 256; ++i) {
      const std::uint8_t v = kPermTable[i];
      CHECK(!seen[v]);
      seen[v] = true;
    }
    for (std::uint32_t v = 0; v < 256; ++v) {
      CHECK(seen[v]);
    }
    // Determinism + range.
    for (int k = 0; k < 64; ++k) {
      const double x = static_cast<double>(k) * 0.37;
      const double y = static_cast<double>(k) * -0.61;
      const double z = static_cast<double>(k % 7) * 1.13;
      const double v1 = cave_value_noise_3d(x, y, z);
      const double v2 = cave_value_noise_3d(x, y, z);
      CHECK(v1 == v2);  // bit-exact determinism
      CHECK(v1 >= 0.0 && v1 <= 1.0);
    }
    // Negative lattice coordinates: deterministic two's-complement
    // masking, no seam at zero.
    CHECK(cave_value_noise_3d(-0.5, -0.5, -0.5) >= 0.0);
    CHECK(cave_value_noise_3d(-0.5, -0.5, -0.5) <= 1.0);
  }

  // --- ECEF-only inputs: the geodetic convenience path and the
  // direct ECEF path are bit-identical (the SAME expression tree,
  // INV-02). ---
  {
    for (int k = 0; k < 32; ++k) {
      const double lon = -179.0 + k * 11.0;  // wraps across the seam
      const double lat = -80.0 + (k % 17) * 9.0;
      const double height = 50.0 + k * 25.0;
      const geo::GeodeticPoint g = {lon, lat};
      const geo::EcefPoint ecef = make_ecef(lon, lat, height);
      bool air_geo = false;
      bool air_ecef = false;
      CHECK(cave_field_is_air_geodetic(params, g, height, air_geo).ok);
      CHECK(cave_field_is_air_ecef(params, ecef, air_ecef).ok);
      CHECK(air_geo == air_ecef);  // bit-identical predicate result
      double noise_ecef = 0.0;
      // Noise through the ECEF path directly (the geodetic path has
      // no noise entry point; the identity is proven on the shared
      // ECEF input).
      CHECK(cave_field_noise_ecef(params, ecef, noise_ecef).ok);
      CHECK(noise_ecef >= 0.0 && noise_ecef <= 1.0);
    }
  }

  // --- invalid inputs are rejected loudly, out untouched ---
  {
    const geo::EcefPoint valid = make_ecef(10.0, 40.0, 100.0);
    bool air = true;
    geo::EcefPoint nan_ecef = {std::nan(""), 0.0, 0.0};
    CHECK(cave_field_is_air_ecef(params, nan_ecef, air).error ==
          WorldFieldError::NonFiniteInput);
    CHECK(air);  // out untouched
    const geo::EcefPoint zero_ecef = {0.0, 0.0, 0.0};
    CHECK(cave_field_is_air_ecef(params, zero_ecef, air).error ==
          WorldFieldError::DegenerateRadius);
    CHECK(air);
    WorldFieldParams bad_params = params;
    bad_params.noise_scale_inv_m = 0.0;
    CHECK(cave_field_is_air_ecef(bad_params, valid, air).error ==
          WorldFieldError::InvalidParams);
    CHECK(air);
    bad_params = params;
    bad_params.cave_air_fraction = 1.5;
    CHECK(cave_field_is_air_ecef(bad_params, valid, air).error ==
          WorldFieldError::InvalidParams);
    bad_params = params;
    bad_params.noise_octaves = 0;
    CHECK(cave_field_is_air_ecef(bad_params, valid, air).error ==
          WorldFieldError::InvalidParams);
    bad_params = params;
    bad_params.noise_octaves = 5;
    CHECK(cave_field_is_air_ecef(bad_params, valid, air).error ==
          WorldFieldError::InvalidParams);
    // Coordinate-envelope guard: a huge scale pushes the octave
    // frequencies beyond the 2^52 floor-cast envelope -> loud
    // rejection (out untouched).
    bad_params = params;
    bad_params.noise_scale_inv_m = 1e300;
    CHECK(cave_field_is_air_ecef(bad_params, valid, air).error ==
          WorldFieldError::InvalidParams);
    CHECK(air);  // out untouched
    // Geodetic path: invalid point and out-of-domain height.
    const geo::GeodeticPoint bad_lat = {0.0, 90.5};
    CHECK(cave_field_is_air_geodetic(params, bad_lat, 100.0, air).error ==
          WorldFieldError::GeodeticInvalid);
    CHECK(air);
    CHECK(cave_field_is_air_geodetic(params, {0.0, 40.0}, -40000.0, air)
              .error == WorldFieldError::HeightOutOfRange);
    CHECK(air);
  }

  // --- absolute-MSL bedrock floor (Gate 13): below the bedrock top
  // the field is solid bedrock (seam-free radial form) ---
  {
    bool air = true;
    // Height -2000 m is below kBedrockTopMslM (-1500): solid.
    const geo::EcefPoint deep = make_ecef(10.0, 40.0, -2000.0);
    CHECK(cave_field_is_air_ecef(params, deep, air).ok);
    CHECK(!air);  // solid bedrock
    // Height 0 m is above the bedrock top: noise path (range check
    // only; the carve decision is data, not asserted here).
    const geo::EcefPoint surface = make_ecef(10.0, 40.0, 0.0);
    CHECK(cave_field_is_air_ecef(params, surface, air).ok);
    CHECK(kBedrockTopMslM == -1500.0);  // design constant (Gate 04)
  }

  // --- 1-vs-16 identity: one batched evaluation vs 16 partitioned
  // evaluations (and reversed batch order) is bit-identical; a point
  // evaluated alone equals the point evaluated in batch. ---
  {
    std::vector<geo::EcefPoint> points;
    points.reserve(64);
    for (int iy = 0; iy < 8; ++iy) {
      for (int ix = 0; ix < 8; ++ix) {
        points.push_back(make_ecef(10.0 + (ix + 0.5) * 0.0625,
                                   40.0 + (iy + 0.5) * 0.0625,
                                   100.0 + ix * 10.0 + iy));
      }
    }
    CHECK(points.size() == 64);
    // One batch.
    std::vector<double> noise_batch(points.size());
    std::vector<bool> air_batch(points.size());
    for (std::size_t i = 0; i < points.size(); ++i) {
      bool air_val = false;  // vector<bool> proxy: use a real bool
      CHECK(cave_field_noise_ecef(params, points[i], noise_batch[i]).ok);
      CHECK(cave_field_is_air_ecef(params, points[i], air_val).ok);
      air_batch[i] = air_val;
    }
    // 16 batches of 4, in order.
    std::vector<double> noise_16(points.size(), -1.0);
    std::vector<bool> air_16(points.size(), false);
    for (int batch = 0; batch < 16; ++batch) {
      for (std::size_t j = 0; j < 4; ++j) {
        const std::size_t i =
            static_cast<std::size_t>(batch) * 4 + j;
        bool air_val = false;
        CHECK(cave_field_noise_ecef(params, points[i], noise_16[i]).ok);
        CHECK(cave_field_is_air_ecef(params, points[i], air_val).ok);
        air_16[i] = air_val;
      }
    }
    for (std::size_t i = 0; i < points.size(); ++i) {
      CHECK(noise_batch[i] == noise_16[i]);  // bit-exact
      CHECK(air_batch[i] == air_16[i]);
    }
    // 16 batches in REVERSED order: still bit-identical (purity: no
    // order dependence, no state).
    std::vector<double> noise_rev(points.size(), -1.0);
    std::vector<bool> air_rev(points.size(), false);
    for (int batch = 15; batch >= 0; --batch) {
      for (std::size_t j = 0; j < 4; ++j) {
        const std::size_t i =
            static_cast<std::size_t>(batch) * 4 + j;
        bool air_val = false;
        CHECK(cave_field_noise_ecef(params, points[i], noise_rev[i]).ok);
        CHECK(cave_field_is_air_ecef(params, points[i], air_val).ok);
        air_rev[i] = air_val;
      }
    }
    for (std::size_t i = 0; i < points.size(); ++i) {
      CHECK(noise_rev[i] == noise_batch[i]);
      CHECK(air_rev[i] == air_batch[i]);
    }
    // Single-point isolation: every point evaluated alone equals its
    // batch value.
    for (std::size_t i = 0; i < points.size(); ++i) {
      double alone = -1.0;
      bool alone_air = false;
      CHECK(cave_field_noise_ecef(params, points[i], alone).ok);
      CHECK(cave_field_is_air_ecef(params, points[i], alone_air).ok);
      CHECK(alone == noise_batch[i]);
      CHECK(alone_air == air_batch[i]);
    }
  }

  // --- antimeridian isotropy: points physically adjacent across the
  // seam have field noise within the gradient bound; lon-wrap
  // representations of the same point are bit-identical. ---
  {
    const geo::EcefPoint p1 = make_ecef(179.99995, 10.0, 100.0);
    const geo::EcefPoint p2 = make_ecef(-179.99995, 10.0, 100.0);
    const double dist_m = geo::ecef_distance_m(p1, p2);
    CHECK(dist_m > 0.0 && dist_m < 100.0);  // physically adjacent
    double n1 = 0.0;
    double n2 = 0.0;
    CHECK(cave_field_noise_ecef(params, p1, n1).ok);
    CHECK(cave_field_noise_ecef(params, p2, n2).ok);
    const double delta = std::fabs(n1 - n2);
    CHECK(delta <= kFieldIsotropyBoundPerM * dist_m);
    // Representation invariance: lon and lon - 360 are the same
    // point (core_geo normalizes inside the ECEF conversion) ->
    // bit-identical field values.
    const geo::EcefPoint p3 = make_ecef(179.99995 - 360.0, 10.0, 100.0);
    CHECK(p3.x == p1.x && p3.y == p1.y && p3.z == p1.z);
    double n3 = 0.0;
    CHECK(cave_field_noise_ecef(params, p3, n3).ok);
    CHECK(n3 == n1);  // bit-identical
    bool air1 = false;
    bool air3 = false;
    CHECK(cave_field_is_air_ecef(params, p1, air1).ok);
    CHECK(cave_field_is_air_ecef(params, p3, air3).ok);
    CHECK(air1 == air3);
  }

  // --- pole isotropy: meridian approach to the soft pole wall has
  // no coordinate singularity (field within the gradient bound);
  // lon-wrap near the pole is bit-identical. ---
  {
    const geo::EcefPoint p1 = make_ecef(0.0, 89.89999, 100.0);
    const geo::EcefPoint p2 = make_ecef(0.0, 89.9, 100.0);
    const double dist_m = geo::ecef_distance_m(p1, p2);
    CHECK(dist_m > 0.0 && dist_m < 10.0);  // meter-scale approach
    double n1 = 0.0;
    double n2 = 0.0;
    CHECK(cave_field_noise_ecef(params, p1, n1).ok);
    CHECK(cave_field_noise_ecef(params, p2, n2).ok);
    const double delta = std::fabs(n1 - n2);
    CHECK(delta <= kFieldIsotropyBoundPerM * dist_m);
    // Beyond the wall: rejected loudly (the soft wall bounds the
    // navigable region; the field never sees it).
    const geo::GeodeticPoint beyond = {0.0, 89.91};
    bool air = false;
    CHECK(cave_field_is_air_geodetic(params, beyond, 100.0, air).error ==
          WorldFieldError::GeodeticInvalid);
    // Lon-wrap near the pole: bit-identical.
    const geo::EcefPoint p4 = make_ecef(45.0, 89.8999999, 100.0);
    const geo::EcefPoint p5 = make_ecef(405.0, 89.8999999, 100.0);
    CHECK(p4.x == p5.x && p4.y == p5.y && p4.z == p5.z);
    double n4 = 0.0;
    double n5 = 0.0;
    CHECK(cave_field_noise_ecef(params, p4, n4).ok);
    CHECK(cave_field_noise_ecef(params, p5, n5).ok);
    CHECK(n4 == n5);
  }

  // --- Q7 budget shape: the band-skip and resolution-block helpers
  // are pinned-constant arithmetic (the budgets themselves are
  // measured by polana_bench at Gate 13). ---
  {
    CHECK(kWorldFieldTargetMsPerChunk == 8.0);
    CHECK(kWorldFieldHardCeilingMsPerChunk == 16.0);
    CHECK(kChunkBuildCavesOnTargetMsPerChunk == 14.0);
    CHECK(kChunkBuildCavesOnHardCeilingMsPerChunk == 20.0);
    CHECK(kCaveBandSkipVoxels == 8);
    CHECK(kCaveResolutionReductionBlock == 2);  // 2x2x2 blocks
    // Band skipping: evaluate only at or below surface - 8 voxels.
    CHECK(cave_band_skip_gz(100) == 92);
    CHECK(cave_should_evaluate(92, 100));
    CHECK(cave_should_evaluate(91, 100));
    CHECK(!cave_should_evaluate(93, 100));
    CHECK(cave_band_skip_gz(-100) == -108);  // negative MSL gz
    CHECK(cave_should_evaluate(-108, -100));
    CHECK(!cave_should_evaluate(-107, -100));
    // Resolution-reduction blocks: floor division, sign-correct.
    CHECK(cave_resolution_block_base_gz(0) == 0);
    CHECK(cave_resolution_block_base_gz(1) == 0);
    CHECK(cave_resolution_block_base_gz(4) == 4);
    CHECK(cave_resolution_block_base_gz(5) == 4);
    CHECK(cave_resolution_block_base_gz(-1) == -2);
    CHECK(cave_resolution_block_base_gz(-2) == -2);
    CHECK(cave_resolution_block_base_gz(-3) == -4);
  }
}

// ---------------------------------------------------------------------------
// Main: suite dispatch. No argument runs every registered suite.
// ---------------------------------------------------------------------------

struct SuiteEntry {
  const char* name;
  void (*fn)(const TestArgs&);
};

static const SuiteEntry kSuites[] = {
    {"world_fields.purity", suite_purity},
};

int main(int argc, char** argv) {
  TestArgs args;
  if (!parse_args(argc, argv, args)) {
    return 2;
  }
  if (args.repo_root.empty()) {
    std::printf("usage: test_world_fields [suite-name] --repo-root <path>\n");
    return 2;
  }

  if (args.suite.empty()) {
    for (const SuiteEntry& entry : kSuites) {
      entry.fn(args);
    }
  } else {
    bool found = false;
    for (const SuiteEntry& entry : kSuites) {
      if (args.suite == entry.name) {
        found = true;
        entry.fn(args);
        break;
      }
    }
    if (!found) {
      std::printf("unknown suite: %s\n", args.suite.c_str());
      return 2;
    }
  }

  if (g_failures > 0) {
    std::printf("%s: FAILED (%d checks, %d failures)\n",
                args.suite.empty() ? "test_world_fields" : args.suite.c_str(),
                g_checks, g_failures);
    return 1;
  }
  std::printf("%s: PASS (%d checks)\n",
              args.suite.empty() ? "test_world_fields" : args.suite.c_str(),
              g_checks);
  return 0;
}