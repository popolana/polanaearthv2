// test_constants.cpp - self-checking constant cross-check tests for
// world_rules (Gate 04, INV-23).
//
// One registered suite (ctest name pinned in docs/PLAN.md Gate 04):
// constants.crosscheck. Run with the suite name argument, or with no
// argument, to run every registered suite. Exit code 0 on pass.
// No threads.
//
// Usage: test_constants [suite-name] [--repo-root <path>]
//
// INV-23: derived constants are cross-checked against the mean
// radius and the core_geo sources - NEVER against hardcoded
// duplicates: jump impulse from gravity/height, cell widths, bedrock
// bands. The pinned constants (rule 8) are verified against their
// quoted doc values; the three latitude limits are verified
// distinct (never conflated).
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

#include "core_geo/conventions.hpp"
#include "core_geo/earth.hpp"
#include "world_rules/caves.hpp"
#include "world_rules/constants.hpp"
#include "world_rules/decor.hpp"
#include "world_rules/lattice.hpp"
#include "world_rules/tiers.hpp"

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

static void check_rel(double a, double b, double rel_tol, const char* expr,
                      const char* file, int line) {
  ++g_checks;
  const double scale = std::fabs(a) > std::fabs(b) ? std::fabs(a)
                                                   : std::fabs(b);
  if (!(std::fabs(a - b) <= rel_tol * scale)) {
    ++g_failures;
    std::printf("FAIL [%s] %s (%s:%d) a=%.17g b=%.17g\n", g_suite, expr,
                file, line, a, b);
  }
}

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
// Suite: constants.crosscheck (INV-23)
// ---------------------------------------------------------------------------

static void suite_crosscheck(const TestArgs& args) {
  g_suite = "constants.crosscheck";
  (void)args;

  // --- the mean sphere radius is the single source (C1): every
  // world_rules derivation composes from it, never a duplicate ---
  CHECK(geo::kEarthMeanRadiusM == 6371000.0);

  // --- meters per degree of latitude: derived from the mean radius
  // (core_geo source), cross-checked via the core_geo helper (the
  // single INV-23 helper, never forked) ---
  {
    const double derived = 2.0 * geo::kPi * geo::kEarthMeanRadiusM / 360.0;
    check_rel(geo::kMetersPerDegreeLat, derived, 1e-15,
              "kMetersPerDegreeLat ~ 2*pi*R/360", __FILE__, __LINE__);
    double abs_err = 0.0;
    CHECK(geo::crosscheck_meters_per_degree(geo::kMetersPerDegreeLat,
                                            1e-12, abs_err));
    CHECK(crosscheck_meters_per_deg(geo::kMetersPerDegreeLat, 1e-12,
                                    abs_err));
    // A wrong quote fails loudly (never silently accepted).
    CHECK(!crosscheck_meters_per_deg(111194.0, 1e-6, abs_err));
  }

  // --- lattice cell width: derived from the phase-locked counts,
  // cross-checked both ways (360/dlon and 180/dlat identities) ---
  {
    double abs_err = 0.0;
    CHECK(crosscheck_lattice_cell_deg(kLatticeCellDeg, 1e-12, abs_err));
    CHECK(abs_err == 0.0);
    // A wrong quote fails.
    CHECK(!crosscheck_lattice_cell_deg(0.001373, 1e-6, abs_err));
    // Power-of-two counts (phase-locked wrap; binary64 exactness).
    CHECK((kLatticeLonCellCount & (kLatticeLonCellCount - 1)) == 0);
    CHECK((kLatticeLatRowCount & (kLatticeLatRowCount - 1)) == 0);
    check_rel(kLatticeCellDeg * static_cast<double>(kLatticeLonCellCount),
              360.0, 1e-12, "dlon * lon_count ~ 360", __FILE__, __LINE__);
    check_rel(kLatticeCellDeg * static_cast<double>(kLatticeLatRowCount),
              180.0, 1e-12, "dlon * lat_count ~ 180", __FILE__, __LINE__);
    CHECK(kLatticeCellDeg == 360.0 / 262144.0);  // exact dyadic value
    CHECK(kLatticeCellDeg == 0.001373291015625);
  }

  // --- reference cell width: derived (dlon * kMetersPerDegreeLat),
  // cross-checked against the derivation, never a hardcoded
  // duplicate ---
  {
    double abs_err = 0.0;
    CHECK(crosscheck_cell_width_ref_m(kLatticeCellWidthRefM, 1e-12,
                                      abs_err));
    CHECK(abs_err == 0.0);
    check_rel(kLatticeCellWidthRefM,
              kLatticeCellDeg * geo::kMetersPerDegreeLat, 1e-15,
              "width_ref ~ dlon * mppd", __FILE__, __LINE__);
    CHECK(kLatticeCellWidthRefM > 0.0);
    CHECK(kLatticeCellWidthRefM < 1000.0);  // sanity envelope
    // A wrong quote fails.
    CHECK(!crosscheck_cell_width_ref_m(150.0, 1e-3, abs_err));
  }

  // --- jump impulse: derived from gravity and jump height
  // (INV-23), cross-checked as v^2 = 2*g*h ---
  {
    double abs_err = 0.0;
    CHECK(crosscheck_jump_impulse(kJumpImpulseMPerS, 1e-12, abs_err));
    CHECK(abs_err == 0.0);
    check_rel(kJumpImpulseMPerS * kJumpImpulseMPerS,
              2.0 * kGravityMPerS2 * kJumpHeightM, 1e-12,
              "impulse^2 ~ 2*g*h", __FILE__, __LINE__);
    CHECK(kJumpImpulseMPerS > 0.0);
    CHECK(kJumpImpulseMPerS < 100.0);  // sanity envelope
    // A wrong quote fails.
    CHECK(!crosscheck_jump_impulse(5.0, 1e-3, abs_err));
  }

  // --- bedrock bands: the bedrock-top gz is the ONE lattice gz
  // expression evaluated at the bedrock ceiling (INV-04 + INV-23) ---
  {
    std::int32_t abs_err = 0;
    CHECK(crosscheck_bedrock_top_gz(-1500, abs_err));
    CHECK(abs_err == 0);
    std::int32_t derived_gz = 0;
    CHECK(lattice_gz_from_height_m(kBedrockTopMslM, derived_gz).ok);
    CHECK(derived_gz == -1500);  // floor(-1500 / 1) = -1500
    // A wrong quote fails, with the measured error surfaced.
    CHECK(!crosscheck_bedrock_top_gz(0, abs_err));
    CHECK(abs_err == 1500);
  }

  // --- the three latitude limits are DISTINCT and never conflated
  // (ARCHITECTURE.md section 7) ---
  {
    CHECK(kMercatorDemClampLatDeg == 85.05112878);
    CHECK(kLatticeAtlasBoundLatDeg == 84.9);
    CHECK(geo::kPoleSoftLimitDeg == 89.9);  // core_geo single source
    CHECK(kLatticeAtlasBoundLatDeg < kMercatorDemClampLatDeg);
    CHECK(kMercatorDemClampLatDeg < geo::kPoleSoftLimitDeg);
    // The lattice bound is the operative bound for lattice coverage;
    // the DEM clamp and the soft wall are distinct domains.
    CHECK(lattice_lonlat_within_atlas_bound(0.0, 84.9));
    CHECK(!lattice_lonlat_within_atlas_bound(0.0, 85.0));
    CHECK(lattice_lonlat_is_valid(0.0, 85.05112878));
    CHECK(!lattice_lonlat_is_valid(0.0, 89.91));
  }

  // --- Q7 pinned budget constants (ARCHITECTURE.md Q7; rule 8:
  // quoted, named, never re-derived; measured at Gate 13) ---
  {
    CHECK(kWorldFieldTargetMsPerChunk == 8.0);
    CHECK(kWorldFieldHardCeilingMsPerChunk == 16.0);
    CHECK(kChunkBuildCavesOnTargetMsPerChunk == 14.0);
    CHECK(kChunkBuildCavesOnHardCeilingMsPerChunk == 20.0);
    CHECK(kCaveBandSkipVoxels == 8);
    CHECK(kCaveResolutionReductionBlock == 2);
    // Target strictly below the hard ceiling (budget shape).
    CHECK(kWorldFieldTargetMsPerChunk < kWorldFieldHardCeilingMsPerChunk);
    CHECK(kChunkBuildCavesOnTargetMsPerChunk <
          kChunkBuildCavesOnHardCeilingMsPerChunk);
  }

  // --- voxel / bedrock / tier design constants exist as named
  // values (Gate 04 design constants, rule 8) ---
  {
    CHECK(kVoxelSizeM == 1.0);
    CHECK(kBedrockTopMslM == -1500.0);
    CHECK(kTierBandWidthM == 2048.0);
    CHECK(kTierCount == 8);
    // Tier subdivision envelope: exact integer counts at every tier
    // (phase-locked global wrap).
    CHECK((kLatticeLonCellCount % (1LL << kTierCount)) == 0);
    CHECK((kLatticeLatRowCount % (1LL << kTierCount)) == 0);
  }

  // --- decor hash design constants ---
  {
    CHECK(kDecorUniformScale == 1.0 / 9007199254740992.0);
    CHECK(kDecorUniformShift == 11);
    CHECK(decor_hash_uniform(0) == 0.0);
    const double max_u =
        decor_hash_uniform(std::numeric_limits<std::uint64_t>::max());
    CHECK(max_u > 0.0 && max_u < 1.0);
    CHECK(kPermTableSeed == 20261231);
  }

  // --- helper rejection discipline: non-finite quotes and
  // non-positive tolerances are rejected loudly (out = NaN error) ---
  {
    double abs_err = 0.0;
    CHECK(!crosscheck_lattice_cell_deg(std::nan(""), 1e-12, abs_err));
    CHECK(std::isnan(abs_err));
    CHECK(!crosscheck_cell_width_ref_m(100.0, 0.0, abs_err));
    CHECK(std::isnan(abs_err));
    CHECK(!crosscheck_jump_impulse(4.85, -1.0, abs_err));
    CHECK(std::isnan(abs_err));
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
    {"constants.crosscheck", suite_crosscheck},
};

int main(int argc, char** argv) {
  TestArgs args;
  if (!parse_args(argc, argv, args)) {
    return 2;
  }
  if (args.repo_root.empty()) {
    std::printf("usage: test_constants [suite-name] --repo-root <path>\n");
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
                args.suite.empty() ? "test_constants" : args.suite.c_str(),
                g_checks, g_failures);
    return 1;
  }
  std::printf("%s: PASS (%d checks)\n",
              args.suite.empty() ? "test_constants" : args.suite.c_str(),
              g_checks);
  return 0;
}