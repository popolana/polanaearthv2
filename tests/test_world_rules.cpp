// test_world_rules.cpp - self-checking tests for the world_rules
// lattice, tier rule, and expression identity (Gate 04).
//
// One binary, four registered suites (ctest names pinned in
// docs/PLAN.md Gate 04): lattice.quantize, lattice.phase,
// lattice.tier_rule, lattice.expr_identity. Run with a suite name
// argument, or with no argument, to run every registered suite.
// Exit code 0 on pass. No threads.
//
// Usage: test_world_rules [suite-name] [--repo-root <path>]
//
// Gate 04 suites are fully synthetic: no real assets are read (data/
// is read-only for this gate and is NOT touched); --repo-root is
// accepted for runner/pattern consistency with the earlier gate
// binaries.
//
// INV-02 (this file, lattice.expr_identity): the query path
// re-derives the SAME expression trees as the builder - verbatim
// expression trees over dense boundary grids.
// INV-04 (lattice.quantize): absolute-MSL gz quantization is
// deterministic and context-free (floor semantics, never trunc).
// INV-05 (lattice.phase): one reference cos - zero per-row longitude
// drift.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <vector>

#include "data_layer/dem_stack.hpp"
#include "world_rules/caves.hpp"
#include "world_rules/column.hpp"
#include "world_rules/constants.hpp"
#include "world_rules/decor.hpp"
#include "world_rules/lattice.hpp"
#include "world_rules/tiers.hpp"

using namespace polanaearth::world;
namespace geo = polanaearth::geo;
namespace data = polanaearth::data;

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

// Relative comparison: |a - b| <= rel_tol * max(|a|, |b|).
static void check_rel(double a, double b, double rel_tol,
                      const char* expr, const char* file, int line) {
  ++g_checks;
  const double scale = std::fabs(a) > std::fabs(b) ? std::fabs(a)
                                                   : std::fabs(b);
  if (!(std::fabs(a - b) <= rel_tol * scale)) {
    ++g_failures;
    std::printf("FAIL [%s] %s (%s:%d) a=%.17g b=%.17g\n", g_suite, expr,
                file, line, a, b);
  }
}

#define CHECK_REL(a, b) check_rel((a), (b), 1e-12, #a " ~ " #b, __FILE__, __LINE__)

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
// Synthetic column helper (column.hpp consumption contract: the
// DemColumn currency is handed in by callers; extents are caller-
// owned ColumnGridDesc values). All extents below use dyadic values
// so the bin arithmetic is exact.
// ---------------------------------------------------------------------------

static std::shared_ptr<const data::DemColumn> make_synthetic_column(
    double base_height, std::uint32_t width, std::uint32_t height) {
  const std::size_t count =
      static_cast<std::size_t>(width) * height;
  std::vector<double> heights(count);
  std::vector<std::uint8_t> covered(count, 1);
  for (std::size_t i = 0; i < count; ++i) {
    heights[i] = base_height + static_cast<double>(i);
  }
  data::DemColumn column;
  const data::DemColumnStatus status =
      data::make_dem_column(width, height, heights, covered, column);
  if (status.has_error()) {
    std::printf("FAIL [%s] synthetic column construction rejected\n",
                g_suite);
    ++g_failures;
    return nullptr;
  }
  return std::make_shared<data::DemColumn>(std::move(column));
}

static ColumnGridDesc make_desc(std::uint32_t width, std::uint32_t height,
                                double lon_min, double lon_max,
                                double lat_min, double lat_max) {
  ColumnGridDesc desc;
  desc.width = width;
  desc.height = height;
  desc.lon_min_deg = lon_min;
  desc.lon_max_deg = lon_max;
  desc.lat_min_deg = lat_min;
  desc.lat_max_deg = lat_max;
  return desc;
}

// ---------------------------------------------------------------------------
// Suite: lattice.quantize (INV-04 absolute-MSL quantization
// determinism)
// ---------------------------------------------------------------------------

static void suite_quantize(const TestArgs& args) {
  g_suite = "lattice.quantize";
  (void)args;

  // --- determinism: same height -> same gz, bit-exact, every call ---
  const double heights[] = {0.0,
                            1.0,
                            -1.0,
                            100.5,
                            -400.25,
                            8848.86,
                            32767.996,
                            -32768.0,
                            -0.5,
                            0.5};
  for (double h : heights) {
    std::int32_t gz1 = 12345;
    std::int32_t gz2 = 54321;
    CHECK(lattice_gz_from_height_m(h, gz1).ok);
    CHECK(lattice_gz_from_height_m(h, gz2).ok);
    CHECK(gz1 == gz2);  // bit-exact determinism
  }

  // --- floor semantics (NEVER trunc): voxel k spans
  // [k * kVoxelSizeM, (k + 1) * kVoxelSizeM) ---
  CHECK(kVoxelSizeM == 1.0);  // design constant (Gate 04)
  {
    std::int32_t gz = 0;
    CHECK(lattice_gz_from_height_m(5.0, gz).ok && gz == 5);
    CHECK(lattice_gz_from_height_m(std::nextafter(5.0, -1.0), gz).ok &&
          gz == 4);  // just below 5 -> voxel 4
    CHECK(lattice_gz_from_height_m(std::nextafter(5.0, 6.0), gz).ok &&
          gz == 5);  // just above 5 -> voxel 5
    CHECK(lattice_gz_from_height_m(-5.0, gz).ok && gz == -5);
    CHECK(lattice_gz_from_height_m(std::nextafter(-5.0, -6.0), gz).ok &&
          gz == -6);  // just below -5 -> voxel -6
    CHECK(lattice_gz_from_height_m(std::nextafter(-5.0, -1.0), gz).ok &&
          gz == -5);  // just above -5 -> voxel -5
    // Negative MSL (Dead Sea class): floor, not trunc.
    CHECK(lattice_gz_from_height_m(-0.5, gz).ok && gz == -1);
    CHECK(gz != 0);  // trunc(-0.5) would be 0 - the asymmetry bug class
    CHECK(lattice_gz_from_height_m(-1.5, gz).ok && gz == -2);
  }

  // --- domain rejection: corrupt inputs rejected loudly, out
  // untouched, never silently accepted ---
  {
    std::int32_t gz = 12345;
    const LatticeStatus nan_status =
        lattice_gz_from_height_m(std::nan(""), gz);
    CHECK(nan_status.has_error());
    CHECK(nan_status.error == LatticeError::NonFiniteInput);
    CHECK(gz == 12345);  // out untouched
    const LatticeStatus inf_status =
        lattice_gz_from_height_m(std::numeric_limits<double>::infinity(),
                                 gz);
    CHECK(inf_status.error == LatticeError::NonFiniteInput);
    CHECK(gz == 12345);
    const LatticeStatus low_status =
        lattice_gz_from_height_m(-32768.1, gz);
    CHECK(low_status.error == LatticeError::HeightOutOfRange);
    CHECK(gz == 12345);
    const LatticeStatus high_status =
        lattice_gz_from_height_m(32768.0, gz);
    CHECK(high_status.error == LatticeError::HeightOutOfRange);
    CHECK(gz == 12345);
    // The sentinel itself is INSIDE the decode domain and quantizes
    // (sentinel HEIGHTS are holes by coverage discipline, never by
    // quantization - DATA_FORMATS.md section 4).
    CHECK(lattice_gz_from_height_m(-32768.0, gz).ok);
    CHECK(gz == -32768);
  }

  // --- inverse range: half-open voxel height ranges ---
  {
    double lo = 0.0, hi = 0.0;
    CHECK(lattice_gz_height_range_m(5, lo, hi).ok);
    CHECK(lo == 5.0 && hi == 6.0);
    CHECK(lattice_gz_height_range_m(-32768, lo, hi).ok);
    CHECK(lo == -32768.0 && hi == -32767.0);
    CHECK(lattice_gz_height_range_m(32767, lo, hi).ok);
    CHECK(lo == 32767.0 && hi == 32768.0);
    CHECK(lattice_gz_height_range_m(32768, lo, hi).error ==
          LatticeError::HeightOutOfRange);
    CHECK(lattice_gz_height_range_m(-32769, lo, hi).error ==
          LatticeError::HeightOutOfRange);
  }

  // --- INV-04 absolute MSL: the SAME absolute height quantizes to
  // the SAME gz from two different columns at two different places
  // (no per-chunk relative offsets anywhere) ---
  {
    const auto column_a = make_synthetic_column(500.0, 4, 4);
    const auto column_b = make_synthetic_column(500.0, 4, 4);
    CHECK(column_a != nullptr && column_b != nullptr);
    if (column_a == nullptr || column_b == nullptr) {
      return;
    }
    // Dyadic extents: lon [0, 1], lat [0, 1] vs lon [8, 9],
    // lat [-4, -3]; all bin arithmetic below is exact.
    const ColumnGridDesc desc_a = make_desc(4, 4, 0.0, 1.0, 0.0, 1.0);
    const ColumnGridDesc desc_b = make_desc(4, 4, 8.0, 9.0, -4.0, -3.0);
    ColumnSurfaceSample sample_a;
    ColumnSurfaceSample sample_b;
    ColumnSurfaceStats stats_a;
    ColumnSurfaceStats stats_b;
    const ColumnStatus status_a = column_surface_at_lonlat(
        desc_a, *column_a, 0.375, 0.625, sample_a, stats_a);
    const ColumnStatus status_b = column_surface_at_lonlat(
        desc_b, *column_b, 8.375, -3.375, sample_b, stats_b);
    CHECK(status_a.ok);
    CHECK(status_b.ok);
    if (!status_a.ok || !status_b.ok) {
      return;
    }
    // Same relative bin (col 1, row 1) -> sample index 5 -> 505.0.
    CHECK(sample_a.sample_col == 1 && sample_a.sample_row == 1);
    CHECK(sample_b.sample_col == 1 && sample_b.sample_row == 1);
    CHECK(sample_a.height_m == 505.0);
    CHECK(sample_b.height_m == 505.0);
    // Absolute-MSL gz: context-free, the ONE lattice expression.
    CHECK(sample_a.gz == sample_b.gz);
    std::int32_t direct_gz = 0;
    CHECK(lattice_gz_from_height_m(505.0, direct_gz).ok);
    CHECK(sample_a.gz == direct_gz);
    CHECK(sample_a.gz == 505);
  }

  // --- sentinel height under a covered bit degrades LOUDLY
  // (INV-07 currency: counted, never fabricated) ---
  {
    auto column = make_synthetic_column(500.0, 4, 4);
    CHECK(column != nullptr);
    if (column == nullptr) {
      return;
    }
    auto corrupt = std::make_shared<data::DemColumn>(*column);
    corrupt->heights[0] = data::kDemNodataSentinelM;  // covered, sentinel
    const ColumnGridDesc desc = make_desc(4, 4, 0.0, 1.0, 0.0, 1.0);
    ColumnSurfaceSample sample;
    ColumnSurfaceStats stats;
    const ColumnStatus status =
        column_surface_at_lonlat(desc, *corrupt, 0.125, 0.875, sample,
                                 stats);
    CHECK(status.has_error());
    CHECK(status.error == ColumnError::NodataSample);
    CHECK(stats.probes == 1);
    CHECK(stats.nodata == 1);
    CHECK(stats.covered == 0);  // never fabricated
  }

  // --- degenerate descs are rejected loudly BEFORE any probe
  // arithmetic (audit fix, INV-07 / strict rule 4): a zero lat
  // extent or a zero lon span must never reach the bin divisions -
  // dlat/dlon == 0 would yield NaN/Inf floor casts that silently
  // fabricate a sample from index 0 ---
  {
    auto column = make_synthetic_column(500.0, 4, 4);
    CHECK(column != nullptr);
    if (column == nullptr) {
      return;
    }
    // Zero lat extent: lat_min == lat_max (the lat-side counterpart
    // of the zero lon extent check).
    const ColumnGridDesc zero_lat = make_desc(4, 4, 0.0, 1.0, 5.0, 5.0);
    CHECK(column_desc_is_valid(zero_lat, *column).error ==
          ColumnError::InvalidDesc);
    ColumnSurfaceSample sample;
    ColumnSurfaceStats stats;
    const ColumnStatus status =
        column_surface_at_lonlat(zero_lat, *column, 0.5, 5.0, sample,
                                 stats);
    CHECK(status.has_error());
    CHECK(status.error == ColumnError::InvalidDesc);
    CHECK(stats.probes == 0);  // rejected before any probe
    CHECK(!sample.covered);    // out_sample untouched
    CHECK(sample.height_m == 0.0);
    // Full wrap: lon_min = 180, lon_max = -180 - the wrap extent
    // whose lon_span computes to 360 - 360 = 0.
    auto column32 = make_synthetic_column(100.0, 32, 32);
    CHECK(column32 != nullptr);
    if (column32 == nullptr) {
      return;
    }
    const ColumnGridDesc full_wrap =
        make_desc(32, 32, 180.0, -180.0, 10.0, 10.32);
    CHECK(column_desc_is_valid(full_wrap, *column32).error ==
          ColumnError::InvalidDesc);
    ColumnSurfaceSample sample2;
    ColumnSurfaceStats stats2;
    // Probe at lon 180: inside the degenerate [180, 180] extent -
    // the unfixed code divided by dlon == 0 right here.
    const ColumnStatus status2 =
        column_surface_at_lonlat(full_wrap, *column32, 180.0, 10.16,
                                 sample2, stats2);
    CHECK(status2.has_error());
    CHECK(status2.error == ColumnError::InvalidDesc);
    CHECK(stats2.probes == 0);
    CHECK(!sample2.covered);
    CHECK(sample2.height_m == 0.0);
    // Regression guard: the near-wrap extent (the seams-test class)
    // still validates ok - only the zero-span case is rejected.
    const ColumnGridDesc near_wrap =
        make_desc(32, 32, 179.9, -179.9, 10.0, 10.32);
    CHECK(column_desc_is_valid(near_wrap, *column32).ok);
  }

  // --- denormal-rounded bin widths are rejected loudly BEFORE any
  // probe arithmetic (audit fix, INV-07 / strict rule 4): a positive
  // span with nonzero dims does NOT imply a positive bin width - a
  // denormal-scale extent divided by width/height >= 2 rounds to 0.0
  // (round-half-to-even between 0 and the smallest denormal), so the
  // span > 0 guard alone is not enough; the dlat/dlon > 0 guard in
  // column_validate must reject the class before the bin divisions
  // can yield NaN/Inf floor casts that fabricate index-0 samples ---
  {
    // Language-defined value (== DBL_TRUE_MIN), not a design constant.
    const double denorm_min =
        std::numeric_limits<double>::denorm_min();
    // Lon case: width = 2, denormal lon extent -> dlon =
    // denorm_min / 2 rounds to 0.0 (dlat = 0.5 / 1 = 0.5 > 0).
    auto column21 = make_synthetic_column(500.0, 2, 1);
    CHECK(column21 != nullptr);
    if (column21 == nullptr) {
      return;
    }
    const ColumnGridDesc denorm_lon =
        make_desc(2, 1, 0.0, denorm_min, 10.0, 10.5);
    CHECK(column_desc_is_valid(denorm_lon, *column21).error ==
          ColumnError::InvalidDesc);
    ColumnSurfaceSample sample;
    ColumnSurfaceStats stats;
    // Interior probe (lon 0.0 is the west edge; with denorm_min the
    // only representable lons inside the extent are 0.0 and
    // denorm_min): the unfixed code divided by dlon == 0 right here.
    const ColumnStatus status = column_surface_at_lonlat(
        denorm_lon, *column21, 0.0, 10.5, sample, stats);
    CHECK(status.has_error());
    CHECK(status.error == ColumnError::InvalidDesc);
    CHECK(stats.probes == 0);  // rejected before any probe
    CHECK(!sample.covered);    // out_sample untouched
    CHECK(sample.height_m == 0.0);
    // Lat case: height = 2, denormal lat extent -> dlat =
    // denorm_min / 2 rounds to 0.0 (dlon = 1.0 / 1 > 0).
    auto column12 = make_synthetic_column(500.0, 1, 2);
    CHECK(column12 != nullptr);
    if (column12 == nullptr) {
      return;
    }
    const ColumnGridDesc denorm_lat =
        make_desc(1, 2, 0.0, 1.0, 0.0, denorm_min);
    CHECK(column_desc_is_valid(denorm_lat, *column12).error ==
          ColumnError::InvalidDesc);
    ColumnSurfaceSample sample2;
    ColumnSurfaceStats stats2;
    // Interior probe (lat 0.0 is the south edge; the only
    // representable lats are 0.0 and denorm_min): the unfixed code
    // divided by dlat == 0 right here.
    const ColumnStatus status2 = column_surface_at_lonlat(
        denorm_lat, *column12, 0.5, 0.0, sample2, stats2);
    CHECK(status2.has_error());
    CHECK(status2.error == ColumnError::InvalidDesc);
    CHECK(stats2.probes == 0);
    CHECK(!sample2.covered);
    CHECK(sample2.height_m == 0.0);
  }
}

// ---------------------------------------------------------------------------
// Suite: lattice.phase (INV-05 one reference cos - zero per-row
// longitude drift)
// ---------------------------------------------------------------------------

static void suite_phase(const TestArgs& args) {
  g_suite = "lattice.phase";
  (void)args;

  const std::int64_t n_lon = kLatticeLonCellCount;

  // --- cell-width derivation: ONE reference (C2). The angular width
  // is the SAME at every latitude (no per-row cos exists anywhere). ---
  const double latitudes[] = {-89.9, -84.9, -45.0, -0.001, 0.0, 0.001,
                              45.0,  84.9,  89.9};
  for (double lat : latitudes) {
    double width_deg = 0.0;
    CHECK(lattice_cell_lon_width_deg_at_lat(lat, width_deg).ok);
    CHECK(width_deg == kLatticeCellDeg);  // bit-exact: zero drift
  }

  // --- zero per-row longitude drift: the lon index of a point does
  // not depend on its latitude, bit-exactly, over a dense grid ---
  {
    const double lon_spread = 1024.0;  // design constant (test spread)
    for (int k = 0; k < 256; ++k) {
      const double lon =
          k * kLatticeCellDeg * lon_spread + kLatticeCellDeg * 0.25;
      LatticeCell cell_ref;
      CHECK(lattice_cell_from_lonlat(lon, 0.0, cell_ref).ok);
      for (double lat : latitudes) {
        LatticeCell cell;
        CHECK(lattice_cell_from_lonlat(lon, lat, cell).ok);
        CHECK(cell.lon_index == cell_ref.lon_index);  // bit-exact
      }
    }
  }

  // --- phase origin: cell boundaries are absolute multiples of the
  // cell width; cell k spans [k * dlon, (k + 1) * dlon) ---
  {
    const std::int64_t boundary_ks[] = {0,
                                        1,
                                        7,
                                        100,
                                        1000,
                                        65535,
                                        131071,
                                        131072,
                                        200000,
                                        262143};
    for (std::int64_t k : boundary_ks) {
      const double lon = static_cast<double>(k) * kLatticeCellDeg;
      LatticeCell cell;
      CHECK(lattice_cell_from_lonlat(lon, 0.0, cell).ok);
      CHECK(cell.lon_index == k);  // boundary belongs to cell k
      // ULP edges: just above the boundary stays in cell k; just
      // below lands in cell k - 1 (floor semantics, exact products).
      LatticeCell cell_up;
      CHECK(lattice_cell_from_lonlat(std::nextafter(lon, lon + 1.0), 0.0,
                                     cell_up)
                .ok);
      CHECK(cell_up.lon_index == k);
      if (k > 0) {
        LatticeCell cell_down;
        CHECK(lattice_cell_from_lonlat(
                  std::nextafter(lon, lon - 1.0), 0.0, cell_down)
                  .ok);
        CHECK(cell_down.lon_index == k - 1);
      }
    }
    // Lat rows: same phase discipline from the equator. Row indices
    // stay inside the soft pole wall (|lat| <= 89.9 -> |k| <= 65463).
    const std::int64_t row_ks[] = {-65463, -1000, -1, 0, 1, 1000, 65463};
    for (std::int64_t k : row_ks) {
      const double lat = static_cast<double>(k) * kLatticeCellDeg;
      LatticeCell cell;
      CHECK(lattice_cell_from_lonlat(0.0, lat, cell).ok);
      CHECK(cell.lat_index == k);
    }
  }

  // --- C2 width checkpoints (independent re-derivation of the
  // documented formula: width = dlon * kMetersPerDegreeLat *
  // cos(lat)/cos(45 deg)) ---
  {
    double width_ref = 0.0;
    CHECK(lattice_cell_width_m_at_lat(45.0, width_ref).ok);
    CHECK_REL(width_ref, kLatticeCellWidthRefM);
    for (double lat : latitudes) {
      double width = 0.0;
      CHECK(lattice_cell_width_m_at_lat(lat, width).ok);
      const double expected = kLatticeCellDeg * geo::kMetersPerDegreeLat *
                              std::cos(lat * geo::kDegToRad) /
                              std::cos(45.0 * geo::kDegToRad);
      check_rel(width, expected, 1e-12, "lattice_cell_width_m_at_lat",
                __FILE__, __LINE__);
      // Single source: the module composes the core_geo C2 form.
      double composed = 0.0;
      CHECK(lattice_cell_width_m_at_lat(lat, composed).ok);
      CHECK(composed ==
            kLatticeCellDeg * geo::meters_per_degree_lon_at_lat(lat));
    }
    // Invalid latitudes are rejected loudly (no silent per-row width).
    CHECK(lattice_cell_width_m_at_lat(90.0, width_ref).error ==
          LatticeError::PoleWallExceeded);
    CHECK(lattice_cell_width_m_at_lat(std::nan(""), width_ref).error ==
          LatticeError::NonFiniteInput);
  }

  // --- derived-constant identities (INV-23) ---
  CHECK_REL(kLatticeCellDeg * static_cast<double>(kLatticeLonCellCount),
            360.0);
  CHECK_REL(kLatticeCellDeg * static_cast<double>(kLatticeLatRowCount),
            180.0);
  CHECK_REL(kLatticeCellDeg, 360.0 / 262144.0);

  // --- pole wall and atlas bound are distinct predicates (never
  // conflated; ARCHITECTURE.md section 7) ---
  CHECK(lattice_lonlat_is_valid(0.0, 89.9));
  CHECK(!lattice_lonlat_is_valid(0.0, 89.91));
  CHECK(!lattice_lonlat_within_atlas_bound(0.0, 89.9));   // bound is 84.9
  CHECK(lattice_lonlat_within_atlas_bound(0.0, 84.9));
  CHECK(!lattice_lonlat_within_atlas_bound(0.0, 84.91));
  CHECK(!lattice_lonlat_is_valid(std::nan(""), 0.0));
  CHECK(kLatticeAtlasBoundLatDeg < kMercatorDemClampLatDeg);
  CHECK(kMercatorDemClampLatDeg < geo::kPoleSoftLimitDeg);

  // --- lattice cell addressing at the extremes ---
  {
    LatticeCell cell;
    // |lat| = 89.9 (the soft wall) still addresses; beyond it, loud.
    CHECK(lattice_cell_from_lonlat(0.0, 89.9, cell).ok);
    CHECK(lattice_cell_from_lonlat(0.0, -89.9, cell).ok);
    CHECK(lattice_cell_from_lonlat(0.0, 89.91, cell).error ==
          LatticeError::PoleWallExceeded);
    // lon wrap consistency: lon and lon + 360 address the same cell.
    LatticeCell cell_a;
    LatticeCell cell_b;
    CHECK(lattice_cell_from_lonlat(10.0, 1.0, cell_a).ok);
    CHECK(lattice_cell_from_lonlat(370.0, 1.0, cell_b).ok);
    CHECK(cell_a == cell_b);
    CHECK(lattice_cell_from_lonlat(-350.0, 1.0, cell_b).ok);
    CHECK(cell_a == cell_b);
    // Hand-built invalid indices are rejected by the validity check.
    CHECK(!lattice_cell_is_valid({-1, 0}));
    CHECK(!lattice_cell_is_valid({n_lon, 0}));
    CHECK(!lattice_cell_is_valid({0, -(kLatticeLatRowCount / 2) - 1}));
    CHECK(lattice_cell_is_valid({0, -(kLatticeLatRowCount / 2)}));
    CHECK(lattice_cell_is_valid({0, (kLatticeLatRowCount / 2) - 1}));
    // Neighbor indices: cyclic at the 0/360 meridian.
    std::int64_t neighbor = 0;
    CHECK(lattice_lon_neighbor(n_lon - 1, neighbor).ok);
    CHECK(neighbor == 0);
    CHECK(lattice_lon_neighbor(n_lon, neighbor).error ==
          LatticeError::CellIndexOutOfRange);
  }

  // --- center expression: valid cells yield centers; cells whose
  // center passes the soft wall are rejected loudly ---
  {
    geo::GeodeticPoint center;
    // j = 65462: center lat 89.8990... < 89.9 (valid).
    CHECK(lattice_cell_center_lonlat({100, 65462}, center).ok);
    CHECK(center.lat_deg < 89.9);
    // j = 65463: center lat 89.9004... > 89.9 (rejected: the cell
    // exists as an address, but its center passes the soft wall).
    CHECK(lattice_cell_center_lonlat({100, 65463}, center).error ==
          LatticeError::PoleWallExceeded);
    CHECK(lattice_cell_center_lonlat({n_lon, 0}, center).error ==
          LatticeError::CellIndexOutOfRange);
  }
}

// ---------------------------------------------------------------------------
// Suite: lattice.tier_rule (the band-intersection tier rule, Q1)
// ---------------------------------------------------------------------------

static void suite_tier_rule(const TestArgs& args) {
  g_suite = "lattice.tier_rule";
  (void)args;

  // --- anchor validity: the player anchor obeys the soft wall; the
  // wall itself is reachable ---
  CHECK(tier_anchor_is_valid({0.0, 0.0}));
  CHECK(tier_anchor_is_valid({0.0, 89.9}));
  CHECK(!tier_anchor_is_valid({0.0, 89.91}));
  CHECK(!tier_anchor_is_valid({std::nan(""), 0.0}));
  CHECK(!tier_anchor_is_valid({0.0, std::numeric_limits<double>::infinity()}));

  // --- band-index helper: half-open intervals (distance exactly
  // k * width -> band k), clamped to [0, kTierCount - 1] ---
  {
    std::int32_t band = -1;
    CHECK(tier_band_index(0.0, band).ok && band == 0);
    CHECK(tier_band_index(kTierBandWidthM, band).ok && band == 1);
    CHECK(tier_band_index(2.0 * kTierBandWidthM, band).ok && band == 2);
    CHECK(tier_band_index(kTierBandWidthM - 1e-9, band).ok && band == 0);
    CHECK(tier_band_index(100000.0, band).ok &&
          band == kTierCount - 1);  // clamped
    band = -1;
    CHECK(tier_band_index(-1.0, band).error == TierError::InvalidDistance);
    CHECK(band == -1);  // out untouched on rejection
    CHECK(tier_band_index(std::nan(""), band).error ==
          TierError::InvalidDistance);
    CHECK(band == -1);  // out untouched on rejection
  }

  // --- band correctness over a dense equatorial cell run: the test
  // re-derives the expected band independently (great-circle meters
  // from the anchor to the cell center, C2) ---
  {
    const PlayerAnchor anchor = {0.0, 0.0};
    const geo::GeodeticPoint anchor_point = {0.0, 0.0};
    for (std::int64_t i = 0; i <= 40; ++i) {
      const LatticeCell cell = {i, 0};
      TierAssignment assignment;
      const TierStatus status = tier_of_cell(anchor, cell, assignment);
      CHECK(status.ok);
      if (!status.ok) {
        continue;
      }
      geo::GeodeticPoint center;
      CHECK(lattice_cell_center_lonlat(cell, center).ok);
      double dist_m = 0.0;
      CHECK(geo::geodetic_great_circle_m(anchor_point, center, dist_m));
      std::int64_t expected_band =
          static_cast<std::int64_t>(std::floor(dist_m / kTierBandWidthM));
      if (expected_band > kTierCount - 1) {
        expected_band = kTierCount - 1;
      }
      CHECK(assignment.band == static_cast<std::int32_t>(expected_band));
      CHECK(assignment.tier == assignment.band);  // identity mapping
      // Determinism: same (anchor, cell) -> same assignment.
      TierAssignment again;
      CHECK(tier_of_cell(anchor, cell, again).ok);
      CHECK(again == assignment);
    }
    // Anchor at a cell center -> band 0 (distance 0).
    geo::GeodeticPoint center;
    CHECK(lattice_cell_center_lonlat({13, 0}, center).ok);
    const PlayerAnchor at_center = {center.lon_deg, center.lat_deg};
    TierAssignment assignment;
    CHECK(tier_of_cell(at_center, {13, 0}, assignment).ok);
    CHECK(assignment.band == 0);
  }

  // --- anchor sensitivity: moving the player recomputes bands
  // deterministically (purity: per-anchor, frame-boundary discipline
  // is caller-side, INV-22) ---
  {
    const PlayerAnchor anchor_a = {0.0, 0.0};
    const PlayerAnchor anchor_b = {0.05, 0.05};
    const LatticeCell cell = {13, 0};
    TierAssignment assignment_a;
    TierAssignment assignment_b;
    CHECK(tier_of_cell(anchor_a, cell, assignment_a).ok);
    CHECK(tier_of_cell(anchor_b, cell, assignment_b).ok);
    TierAssignment repeat_a;
    CHECK(tier_of_cell(anchor_a, cell, repeat_a).ok);
    CHECK(repeat_a == assignment_a);  // per-anchor determinism
  }

  // --- pole wall: cells whose center passes the soft wall are
  // rejected loudly (never silently assigned) ---
  {
    const PlayerAnchor anchor = {0.0, 0.0};
    TierAssignment assignment;
    // j = 65462: center 89.8990... < 89.9 (valid).
    CHECK(tier_of_cell(anchor, {0, 65462}, assignment).ok);
    // j = 65463: center 89.9004... > 89.9 (rejected).
    CHECK(tier_of_cell(anchor, {0, 65463}, assignment).error ==
          TierError::PoleWallExceeded);
    // Invalid anchors and cells are rejected loudly.
    CHECK(tier_of_cell({0.0, 90.0}, {0, 0}, assignment).error ==
          TierError::InvalidAnchor);
    CHECK(tier_of_cell(anchor, {-1, 0}, assignment).error ==
          TierError::InvalidCell);
    CHECK(tier_of_cell(anchor, {kLatticeLonCellCount, 0}, assignment)
              .error == TierError::InvalidCell);
  }

  // --- tier subdivision: phase-locked power-of-two cells ---
  {
    LatticeCell tier_cell;
    CHECK(tier_cell_of(0, {5, -3}, tier_cell).ok);
    CHECK(tier_cell.lon_index == 5 && tier_cell.lat_index == -3);
    CHECK(tier_cell_of(1, {5, -3}, tier_cell).ok);
    CHECK(tier_cell.lon_index == 2);              // floor(5 / 2)
    CHECK(tier_cell.lat_index == -2);             // floor(-3 / 2)
    CHECK(tier_cell_of(2, {7, 7}, tier_cell).ok);
    CHECK(tier_cell.lon_index == 1 && tier_cell.lat_index == 1);
    CHECK(tier_cell_of(kTierCount, {0, 0}, tier_cell).error ==
          TierError::InvalidTier);
    CHECK(tier_cell_of(-1, {0, 0}, tier_cell).error ==
          TierError::InvalidTier);
    CHECK(tier_cell_of(1, {-1, 0}, tier_cell).error ==
          TierError::InvalidCell);
    // Widths: tier-t width = dlon * 2^t (bit-exact, phase-locked).
    double width = 0.0;
    for (std::int32_t t = 0; t < kTierCount; ++t) {
      CHECK(tier_cell_width_deg(t, width).ok);
      CHECK(width == kLatticeCellDeg *
                        static_cast<double>(1LL << t));  // bit-exact
    }
    CHECK(tier_cell_width_deg(kTierCount, width).error ==
          TierError::InvalidTier);
    CHECK(tier_cell_width_deg(-1, width).error == TierError::InvalidTier);
  }

  // --- tier count envelope: every tier subdivision stays an exact
  // integer count (phase-locked global wrap) ---
  CHECK((kLatticeLonCellCount % (1LL << kTierCount)) == 0);
  CHECK((kLatticeLatRowCount % (1LL << kTierCount)) == 0);
}

// ---------------------------------------------------------------------------
// Suite: lattice.expr_identity (INV-02: builder-style expression vs
// query-style re-derivation, verbatim expression trees, dense
// boundary grids)
// ---------------------------------------------------------------------------

// Query-style re-derivation of the cell-address expression, written
// independently of lattice.cpp (the documented formula, verbatim):
//   lon01 = lon normalized into [0, 360)
//   i = floor(lon01 / kLatticeCellDeg); j = floor(lat / kLatticeCellDeg)
static bool query_style_cell(double lon_deg, double lat_deg,
                             std::int64_t& out_i, std::int64_t& out_j) {
  if (!std::isfinite(lon_deg) || !std::isfinite(lat_deg)) {
    return false;
  }
  double lon01 = std::fmod(lon_deg, 360.0);
  if (lon01 < 0.0) {
    lon01 += 360.0;
  }
  if (lon01 >= 360.0) {
    lon01 = 0.0;
  }
  out_i = static_cast<std::int64_t>(std::floor(lon01 / kLatticeCellDeg));
  out_j = static_cast<std::int64_t>(std::floor(lat_deg / kLatticeCellDeg));
  return true;
}

static void suite_expr_identity(const TestArgs& args) {
  g_suite = "lattice.expr_identity";
  (void)args;

  // --- dense boundary grid: builder-style primitive vs query-style
  // re-derivation, bit-exact, at exact cell boundaries and their
  // ULP neighborhoods ---
  {
    const std::int64_t lon_ks[] = {0,
                                   1,
                                   2,
                                   3,
                                   15,
                                   16,
                                   255,
                                   256,
                                   1023,
                                   1024,
                                   4095,
                                   4096,
                                   16383,
                                   16384,
                                   65535,
                                   65536,
                                   131071,
                                   131072,
                                   131073,
                                   200000,
                                   262142,
                                   262143};
    const std::int64_t lat_ks[] = {-65463, -1000, -1, 0, 1, 1000, 65463};
    for (std::int64_t k : lon_ks) {
      for (std::int64_t k2 : lat_ks) {
        const double lon = static_cast<double>(k) * kLatticeCellDeg;
        const double lat = static_cast<double>(k2) * kLatticeCellDeg;
        LatticeCell builder_cell;
        CHECK(lattice_cell_from_lonlat(lon, lat, builder_cell).ok);
        std::int64_t query_i = -1;
        std::int64_t query_j = -1;
        CHECK(query_style_cell(lon, lat, query_i, query_j));
        CHECK(builder_cell.lon_index == query_i);  // bit-exact
        CHECK(builder_cell.lat_index == query_j);  // bit-exact
        // ULP neighborhoods of the boundary: both styles agree.
        LatticeCell builder_up;
        std::int64_t up_i = -1;
        std::int64_t up_j = -1;
        CHECK(lattice_cell_from_lonlat(std::nextafter(lon, lon + 1.0),
                                       std::nextafter(lat, lat + 1.0),
                                       builder_up)
                  .ok);
        CHECK(query_style_cell(std::nextafter(lon, lon + 1.0),
                               std::nextafter(lat, lat + 1.0), up_i,
                               up_j));
        CHECK(builder_up.lon_index == up_i);
        CHECK(builder_up.lat_index == up_j);
      }
    }
  }

  // --- gz expression identity: builder primitive vs the documented
  // floor expression, bit-exact ---
  {
    const double heights[] = {-32768.0, -1000.5, -1.0, -0.5, 0.0, 0.5,
                              1.0, 100.25, 8848.86, 32767.996};
    for (double h : heights) {
      std::int32_t builder_gz = -1;
      CHECK(lattice_gz_from_height_m(h, builder_gz).ok);
      const std::int32_t query_gz =
          static_cast<std::int32_t>(std::floor(h / kVoxelSizeM));
      CHECK(builder_gz == query_gz);  // bit-exact
    }
  }

  // --- center expression identity: the module center vs an
  // independent re-derivation of the documented formula ---
  {
    const std::int64_t centers[] = {0, 1, 100, 65535, 131071, 262143};
    // Row centers stay inside the soft pole wall (|center| <= 89.9).
    for (std::int64_t i : centers) {
      for (std::int64_t j : {-65463, -1, 0, 1, 65462}) {
        geo::GeodeticPoint module_center;
        CHECK(lattice_cell_center_lonlat({i, j}, module_center).ok);
        // Independent re-derivation (fmod-based, no core_geo reuse).
        const double lon_raw =
            (static_cast<double>(i) + 0.5) * kLatticeCellDeg;
        double lon01 = std::fmod(lon_raw, 360.0);
        if (lon01 < 0.0) {
          lon01 += 360.0;
        }
        if (lon01 >= 360.0) {
          lon01 = 0.0;
        }
        double expected_lon = lon01;
        if (expected_lon >= 180.0) {
          expected_lon -= 360.0;
        }
        const double expected_lat =
            (static_cast<double>(j) + 0.5) * kLatticeCellDeg;
        CHECK(module_center.lon_deg == expected_lon);  // bit-exact
        CHECK(module_center.lat_deg == expected_lat);  // bit-exact
      }
    }
  }

  // --- cross-module gz identity: the column surface gz is the ONE
  // lattice expression evaluated on the surface height (never
  // re-implemented) ---
  {
    const auto column = make_synthetic_column(100.0, 8, 8);
    CHECK(column != nullptr);
    if (column == nullptr) {
      return;
    }
    const ColumnGridDesc desc = make_desc(8, 8, 0.0, 2.0, 0.0, 2.0);
    for (std::uint32_t r = 0; r < 8; ++r) {
      for (std::uint32_t c = 0; c < 8; ++c) {
        const double lon = (static_cast<double>(c) + 0.5) * 0.25;
        const double lat = 2.0 - (static_cast<double>(r) + 0.5) * 0.25;
        ColumnSurfaceSample sample;
        ColumnSurfaceStats stats;
        const ColumnStatus status =
            column_surface_at_lonlat(desc, *column, lon, lat, sample,
                                     stats);
        CHECK(status.ok);
        if (!status.ok) {
          continue;
        }
        std::int32_t lattice_gz = -1;
        CHECK(lattice_gz_from_height_m(sample.height_m, lattice_gz).ok);
        CHECK(sample.gz == lattice_gz);  // the ONE expression
      }
    }
  }

  // --- decor scatter primitives: the world-stable hash expression
  // obeys the same verbatim-expression discipline (the full
  // Gate 12 decor.scatter suite owns the scatter policy) ---
  {
    const DecorScatterKey key = {0, 12345, -678};
    bool scattered1 = false;
    bool scattered2 = false;
    CHECK(decor_scatter_cell(key, 7, 0.5, scattered1).ok);
    CHECK(decor_scatter_cell(key, 7, 0.5, scattered2).ok);
    CHECK(scattered1 == scattered2);  // world-stable determinism
    // Global-vs-local key separation (Gate 71 class): the same
    // GLOBAL key evaluated from two call sites is identical.
    const DecorScatterKey same_key = {0, 12345, -678};
    bool scattered3 = false;
    CHECK(decor_scatter_cell(same_key, 7, 0.5, scattered3).ok);
    CHECK(scattered3 == scattered1);
    // Probability boundaries.
    CHECK(decor_scatter_cell(key, 1, 0.0, scattered1).ok);
    CHECK(!scattered1);  // p = 0: never
    CHECK(decor_scatter_cell(key, 1, 1.0, scattered1).ok);
    CHECK(scattered1);  // p = 1: always
    CHECK(decor_scatter_cell(key, 1, 1.5, scattered1).error ==
          DecorError::InvalidProbability);
    CHECK(decor_scatter_cell(key, 1, std::nan(""), scattered1).error ==
          DecorError::InvalidProbability);
    // Invalid keys are rejected loudly.
    CHECK(decor_scatter_cell({kTierCount, 0, 0}, 0, 0.5, scattered1)
              .error == DecorError::InvalidKey);
    CHECK(decor_scatter_cell({0, kLatticeLonCellCount, 0}, 0, 0.5,
                             scattered1)
              .error == DecorError::InvalidKey);
    // Jitter: deterministic, in [0, 1).
    double u1 = 0.0, v1 = 0.0, u2 = 0.0, v2 = 0.0;
    CHECK(decor_cell_jitter(key, u1, v1).ok);
    CHECK(decor_cell_jitter(key, u2, v2).ok);
    CHECK(u1 == u2 && v1 == v2);
    CHECK(u1 >= 0.0 && u1 < 1.0);
    CHECK(v1 >= 0.0 && v1 < 1.0);
    // Hash uniform range.
    CHECK(decor_hash_uniform(0) == 0.0);
    const double max_u =
        decor_hash_uniform(std::numeric_limits<std::uint64_t>::max());
    CHECK(max_u > 0.0 && max_u < 1.0);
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
    {"lattice.quantize", suite_quantize},
    {"lattice.phase", suite_phase},
    {"lattice.tier_rule", suite_tier_rule},
    {"lattice.expr_identity", suite_expr_identity},
};

int main(int argc, char** argv) {
  TestArgs args;
  if (!parse_args(argc, argv, args)) {
    return 2;
  }
  if (args.repo_root.empty()) {
    std::printf("usage: test_world_rules [suite-name] --repo-root <path>\n");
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
                args.suite.empty() ? "test_world_rules" : args.suite.c_str(),
                g_checks, g_failures);
    return 1;
  }
  std::printf("%s: PASS (%d checks)\n",
              args.suite.empty() ? "test_world_rules" : args.suite.c_str(),
              g_checks);
  return 0;
}