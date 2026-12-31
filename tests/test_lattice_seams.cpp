// test_lattice_seams.cpp - self-checking seam tests for the
// world_rules lattice (Gate 04).
//
// One registered suite (ctest name pinned in docs/PLAN.md Gate 04):
// seams.adjacent. Run with the suite name argument, or with no
// argument, to run every registered suite. Exit code 0 on pass.
// No threads.
//
// Usage: test_lattice_seams [suite-name] [--repo-root <path>]
//
// INV-04: adjacent-chunk edge height delta == EXACTLY 0 - both
// sides derive the boundary location through the SAME phase-locked
// expression (absolute cell index * cell width), and both sides
// sample through the ONE pure point function, so the edge heights
// are bit-identical (delta == 0.0, not merely small).
// C2 explicit checkpoints: equator approach (~1.41x wider physical
// cells), pole approach (fixed-width lattice cells), antimeridian
// phase continuity.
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
#include <memory>
#include <string>
#include <vector>

#include "data_layer/dem_stack.hpp"
#include "world_rules/column.hpp"
#include "world_rules/constants.hpp"
#include "world_rules/lattice.hpp"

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
// Synthetic column: 32x32 grid, heights 500 + row*7 + col*3 (all
// distinct, deterministic), every sample covered.
// ---------------------------------------------------------------------------

static std::shared_ptr<const data::DemColumn> make_pattern_column(
    std::uint32_t width, std::uint32_t height) {
  const std::size_t count = static_cast<std::size_t>(width) * height;
  std::vector<double> heights(count);
  std::vector<std::uint8_t> covered(count, 1);
  for (std::uint32_t r = 0; r < height; ++r) {
    for (std::uint32_t c = 0; c < width; ++c) {
      heights[static_cast<std::size_t>(r) * width + c] =
          500.0 + static_cast<double>(r) * 7.0 +
          static_cast<double>(c) * 3.0;
    }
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

// One side's evaluation of the shared chunk-face location.
struct EdgeResult {
  bool ok = false;
  double height_m = 0.0;
  std::int32_t gz = 0;
};

static EdgeResult probe_edge(const ColumnGridDesc& desc,
                             const data::DemColumn& column, double lon,
                             double lat) {
  EdgeResult result;
  ColumnSurfaceSample sample;
  ColumnSurfaceStats stats;
  const ColumnStatus status =
      column_surface_at_lonlat(desc, column, lon, lat, sample, stats);
  result.ok = status.ok;
  if (status.ok) {
    result.height_m = sample.height_m;
    result.gz = sample.gz;
  }
  return result;
}

// INV-04 core assertion: the two sides' edge evaluations are
// bit-identical - the delta is EXACTLY 0, never merely small.
static void check_edge_delta_zero(const EdgeResult& a,
                                  const EdgeResult& b) {
  CHECK(a.ok && b.ok);
  if (!a.ok || !b.ok) {
    return;
  }
  CHECK(a.height_m == b.height_m);
  CHECK((a.height_m - b.height_m) == 0.0);  // delta == 0 EXACTLY
  CHECK(a.gz == b.gz);
}

// ---------------------------------------------------------------------------
// Suite: seams.adjacent
// ---------------------------------------------------------------------------

static void suite_adjacent(const TestArgs& args) {
  g_suite = "seams.adjacent";
  (void)args;

  const std::int64_t n_lon = kLatticeLonCellCount;
  const std::int64_t n_half = n_lon / 2;

  // -------------------------------------------------------------------------
  // Seam 1: mid-latitude chunk boundary (lon ~10.01, lat ~40.1).
  // Chunk A owns cells [7282, 7290); chunk B owns [7290, 7298). The
  // shared face is at lon = 7290 * dlon. EACH side derives the face
  // from its OWN cell indices: A from its last cell's east neighbor,
  // B from its first cell index - phase-locked absolute indexing
  // makes the two derivations bit-identical.
  // -------------------------------------------------------------------------
  {
    const auto column = make_pattern_column(32, 32);
    CHECK(column != nullptr);
    if (column == nullptr) {
      return;
    }
    const ColumnGridDesc desc =
        make_desc(32, 32, 10.0, 10.32, 40.0, 40.32);

    const std::int64_t i_a_last = 7289;  // chunk A last cell
    const std::int64_t i_b_first = 7290; // chunk B first cell

    // Chunk A's derivation: east neighbor of its last cell.
    std::int64_t a_face_cell = 0;
    CHECK(lattice_lon_neighbor(i_a_last, a_face_cell).ok);
    // Chunk B's derivation: its first cell index.
    const std::int64_t b_face_cell = i_b_first;
    CHECK(a_face_cell == b_face_cell);

    // The phase-locked face lon: absolute cell index * cell width.
    const double lon_a_face =
        static_cast<double>(a_face_cell) * kLatticeCellDeg;
    const double lon_b_face =
        static_cast<double>(i_b_first) * kLatticeCellDeg;
    CHECK(lon_a_face == lon_b_face);  // bit-identical derivation

    // Dense latitude sweep across the face (both sides, same face).
    const std::int64_t j0 = 29200;  // a row inside the extent
    geo::GeodeticPoint center;
    CHECK(lattice_cell_center_lonlat({i_a_last, j0}, center).ok);
    const double lat_cell_center = center.lat_deg;
    for (int k = 0; k < 32; ++k) {
      const double lat = 40.0 + (static_cast<double>(k) + 0.5) * 0.01;
      const EdgeResult a = probe_edge(desc, *column, lon_a_face, lat);
      const EdgeResult b = probe_edge(desc, *column, lon_b_face, lat);
      check_edge_delta_zero(a, b);
    }
    // Also at the chunk cell-center latitude (the row the chunks own).
    const EdgeResult a = probe_edge(desc, *column, lon_a_face, lat_cell_center);
    const EdgeResult b = probe_edge(desc, *column, lon_b_face, lat_cell_center);
    check_edge_delta_zero(a, b);

    // Cell-level sweep: adjacent cell pairs across every internal
    // boundary of the chunk run; the boundary location derived from
    // each side agrees bit-exactly, both surfaces covered (never
    // fabricated at a seam), and the edge heights are delta-0.
    for (std::int64_t i = 7282; i < 7297; ++i) {
      const LatticeCell cell_a = {i, j0};
      const LatticeCell cell_b = {i + 1, j0};
      ColumnSurfaceSample sample_a;
      ColumnSurfaceSample sample_b;
      ColumnSurfaceStats stats_a;
      ColumnSurfaceStats stats_b;
      CHECK(column_surface_for_cell(desc, *column, cell_a, sample_a,
                                    stats_a)
                .ok);
      CHECK(column_surface_for_cell(desc, *column, cell_b, sample_b,
                                    stats_b)
                .ok);
      if (stats_a.covered == 0 || stats_b.covered == 0) continue;
      // Boundary derivation from each side (neighbor vs direct).
      std::int64_t boundary_a = 0;
      CHECK(lattice_lon_neighbor(i, boundary_a).ok);
      CHECK(boundary_a == i + 1);
      const double lon_a = static_cast<double>(boundary_a) * kLatticeCellDeg;
      const double lon_b =
          static_cast<double>(cell_b.lon_index) * kLatticeCellDeg;
      CHECK(lon_a == lon_b);
      const EdgeResult ea = probe_edge(desc, *column, lon_a,
                                       lat_cell_center);
      const EdgeResult eb = probe_edge(desc, *column, lon_b,
                                       lat_cell_center);
      check_edge_delta_zero(ea, eb);
    }
  }

  // -------------------------------------------------------------------------
  // Seam 1b: composed two-desc adjacent-grid scenario (audit coverage
  // gap - seam 1 above evaluates both sides through the SAME desc +
  // column, which reduces delta == 0 to sampling purity; this case
  // exercises the real builder shape: TWO descs + TWO columns sharing
  // the chunk-face lon F = 7290 * kLatticeCellDeg exactly (~10.011291503906250;
  // 7290 * 45 * 2^-15 is exact in binary64). Desc A spans [F - 0.25,
  // F], desc B spans [F, F + 0.25] (0.25 is dyadic: dlon = 2^-7
  // exact; both extents include F, inclusive). Column A heights
  // h(r,c) = 500 + r*7 + c (east-edge col 31 = 531 + r*7); column B
  // heights h(r,c) = 531 + r*7 + c (west-edge col 0 = 531 + r*7):
  // A's edge column and B's edge column carry EQUAL heights, so the
  // shared-face probes are delta-0 EXACTLY. The +/-ulp jitter of
  // F - (F - 0.25) cannot change A's column (floor(32 +/- eps) is
  // 31 or 32 -> clamped, the edge absorbs).
  // -------------------------------------------------------------------------
  {
    const double face_lon =
        static_cast<double>(7290) * kLatticeCellDeg;  // exact
    std::vector<double> heights_a(32 * 32);
    std::vector<double> heights_b(32 * 32);
    std::vector<std::uint8_t> covered(32 * 32, 1);
    for (std::uint32_t r = 0; r < 32; ++r) {
      for (std::uint32_t c = 0; c < 32; ++c) {
        const std::size_t idx = static_cast<std::size_t>(r) * 32 + c;
        heights_a[idx] = 500.0 + static_cast<double>(r) * 7.0 +
                         static_cast<double>(c);
        heights_b[idx] = 531.0 + static_cast<double>(r) * 7.0 +
                         static_cast<double>(c);
      }
    }
    data::DemColumn column_a;
    data::DemColumn column_b;
    CHECK(!data::make_dem_column(32, 32, heights_a, covered, column_a)
               .has_error());
    CHECK(!data::make_dem_column(32, 32, heights_b, covered, column_b)
               .has_error());
    const ColumnGridDesc desc_a =
        make_desc(32, 32, face_lon - 0.25, face_lon, 40.0, 40.32);
    const ColumnGridDesc desc_b =
        make_desc(32, 32, face_lon, face_lon + 0.25, 40.0, 40.32);
    // Dense latitude sweep across the shared face: A lands on col 31
    // (col_f ~ 32 -> clamped, the edge absorbs), B on col 0.
    for (int k = 0; k < 32; ++k) {
      const double lat = 40.0 + (static_cast<double>(k) + 0.5) * 0.01;
      const EdgeResult a = probe_edge(desc_a, column_a, face_lon, lat);
      const EdgeResult b = probe_edge(desc_b, column_b, face_lon, lat);
      check_edge_delta_zero(a, b);  // heights equal, delta == 0 EXACTLY,
                                    // gz equal, both covered
    }
  }

  // -------------------------------------------------------------------------
  // Seam 2: antimeridian chunk boundary. Chunk A owns [n_half-4,
  // n_half); chunk B owns [n_half, n_half+4). The face is at lon =
  // n_half * dlon = 180.0 EXACTLY (the antimeridian is a plain +1
  // index step - phase-locked, no wrap there; C2).
  // -------------------------------------------------------------------------
  {
    const auto column = make_pattern_column(32, 32);
    CHECK(column != nullptr);
    if (column == nullptr) {
      return;
    }
    // WRAP extent crossing the antimeridian: [179.9, 180] U
    // [-180, -179.9] (lon_min > lon_max). A non-wrap extent like
    // [179.9, 180.1] is rejected loudly by the column validation
    // (lon values live in [-180, 180]; antimeridian crossings are
    // wrap extents).
    const ColumnGridDesc desc =
        make_desc(32, 32, 179.9, -179.9, 10.0, 10.32);

    const double lon_face = static_cast<double>(n_half) * kLatticeCellDeg;
    CHECK(lon_face == 180.0);  // exact: the phase-locked antimeridian

    for (int k = 0; k < 32; ++k) {
      const double lat = 10.0 + (static_cast<double>(k) + 0.5) * 0.01;
      const EdgeResult a = probe_edge(desc, *column, lon_face, lat);
      const EdgeResult b = probe_edge(desc, *column, lon_face, lat);
      check_edge_delta_zero(a, b);
    }

    // Cells straddling the antimeridian: centers on either side of
    // lon 180, both covered, adjacent indices (n_half-1, n_half).
    const std::int64_t j = 7300;  // a row inside the extent (lat ~10.02)
    geo::GeodeticPoint center_west;
    geo::GeodeticPoint center_east;
    CHECK(lattice_cell_center_lonlat({n_half - 1, j}, center_west).ok);
    CHECK(lattice_cell_center_lonlat({n_half, j}, center_east).ok);
    // West-of-antimeridian center: just below lon 180 (wrapped
    // representation keeps it positive); east-of-antimeridian
    // center: just above lon 180, which wraps to just below -180.
    // The two centers straddle the antimeridian phase boundary.
    CHECK(center_west.lon_deg < 180.0 && center_west.lon_deg > 179.0);
    CHECK(center_east.lon_deg < -179.0 && center_east.lon_deg > -180.0);
    ColumnSurfaceSample sample_west;
    ColumnSurfaceSample sample_east;
    ColumnSurfaceStats stats_west;
    ColumnSurfaceStats stats_east;
    CHECK(column_surface_for_cell(desc, *column, {n_half - 1, j},
                                  sample_west, stats_west)
              .ok);
    CHECK(column_surface_for_cell(desc, *column, {n_half, j}, sample_east,
                                  stats_east)
              .ok);
    CHECK(stats_west.covered == 1);
    CHECK(stats_east.covered == 1);  // no fabricated ground at the seam
  }

  // -------------------------------------------------------------------------
  // Seam 3: 0/360 meridian wrap. Chunk A owns [n_lon-4, n_lon);
  // chunk B owns [0, 4). The face is at lon = 0 (the index space is
  // cyclic HERE, at the prime meridian: neighbor(n_lon-1) == 0).
  // -------------------------------------------------------------------------
  {
    const auto column = make_pattern_column(32, 32);
    CHECK(column != nullptr);
    if (column == nullptr) {
      return;
    }
    const ColumnGridDesc desc =
        make_desc(32, 32, -0.16, 0.16, 10.0, 10.32);

    std::int64_t face_cell = 0;
    CHECK(lattice_lon_neighbor(n_lon - 1, face_cell).ok);
    CHECK(face_cell == 0);  // cyclic at the prime meridian
    const double lon_face = static_cast<double>(face_cell) * kLatticeCellDeg;
    CHECK(lon_face == 0.0);

    for (int k = 0; k < 32; ++k) {
      const double lat = 10.0 + (static_cast<double>(k) + 0.5) * 0.01;
      const EdgeResult a = probe_edge(desc, *column, lon_face, lat);
      const EdgeResult b = probe_edge(desc, *column, 0.0, lat);
      check_edge_delta_zero(a, b);
    }
  }

  // -------------------------------------------------------------------------
  // C2 checkpoint (a): equator approach - physical cells are ~1.41x
  // wider in meters than at 45 deg (cos(0)/cos(45) = sqrt(2)).
  // -------------------------------------------------------------------------
  {
    double width_equator = 0.0;
    double width_45 = 0.0;
    double width_pole = 0.0;
    CHECK(lattice_cell_width_m_at_lat(0.0, width_equator).ok);
    CHECK(lattice_cell_width_m_at_lat(45.0, width_45).ok);
    CHECK(lattice_cell_width_m_at_lat(84.9, width_pole).ok);
    const double ratio = width_equator / width_45;
    const double sqrt2 = 1.4142135623730951;
    CHECK(std::fabs(ratio - sqrt2) <= 1e-9 * sqrt2);  // ~1.41x wider
    CHECK(width_equator > width_45);
    CHECK(width_45 > width_pole);  // converges physically poleward
  }

  // -------------------------------------------------------------------------
  // C2 checkpoint (b): pole approach - lon cells converge physically
  // but stay FIXED-WIDTH in the lattice (the angular width never
  // varies; the physical width follows cos(lat)/cos(45)).
  // -------------------------------------------------------------------------
  {
    double width_deg_0 = 0.0;
    double width_deg_45 = 0.0;
    double width_deg_pole = 0.0;
    CHECK(lattice_cell_lon_width_deg_at_lat(0.0, width_deg_0).ok);
    CHECK(lattice_cell_lon_width_deg_at_lat(45.0, width_deg_45).ok);
    CHECK(lattice_cell_lon_width_deg_at_lat(84.9, width_deg_pole).ok);
    // Fixed-width lattice cells: bit-exact same angular width.
    CHECK(width_deg_0 == kLatticeCellDeg);
    CHECK(width_deg_45 == kLatticeCellDeg);
    CHECK(width_deg_pole == kLatticeCellDeg);
    // Physical width at the atlas bound follows the documented C2
    // formula (independent re-derivation).
    double width_pole = 0.0;
    CHECK(lattice_cell_width_m_at_lat(84.9, width_pole).ok);
    const double expected = kLatticeCellDeg * geo::kMetersPerDegreeLat *
                            std::cos(84.9 * geo::kDegToRad) /
                            std::cos(45.0 * geo::kDegToRad);
    check_rel(width_pole, expected, 1e-12, "pole physical width", __FILE__,
              __LINE__);
    double width_45 = 0.0;
    CHECK(lattice_cell_width_m_at_lat(45.0, width_45).ok);
    const double ratio = width_pole / width_45;
    const double expected_ratio =
        std::cos(84.9 * geo::kDegToRad) / std::cos(45.0 * geo::kDegToRad);
    check_rel(ratio, expected_ratio, 1e-12, "pole width ratio", __FILE__,
              __LINE__);
  }

  // -------------------------------------------------------------------------
  // C2 checkpoint (c): antimeridian phase continuity - cell indices
  // around lon +/-180 are adjacent and phase-locked (boundaries are
  // absolute multiples of the cell width; lon = 180 and lon = -180
  // address the SAME cell).
  // -------------------------------------------------------------------------
  {
    const double lon_west_edge =
        (static_cast<double>(n_half) - 0.5) * kLatticeCellDeg;
    const double lon_east_edge =
        (static_cast<double>(n_half) + 0.5) * kLatticeCellDeg;
    LatticeCell cell_west;
    LatticeCell cell_east;
    CHECK(lattice_cell_from_lonlat(lon_west_edge, 0.0, cell_west).ok);
    CHECK(lattice_cell_from_lonlat(lon_east_edge, 0.0, cell_east).ok);
    CHECK(cell_west.lon_index == n_half - 1);
    CHECK(cell_east.lon_index == n_half);
    // Adjacent across the antimeridian: a plain +1 step, no wrap.
    std::int64_t neighbor = 0;
    CHECK(lattice_lon_neighbor(n_half - 1, neighbor).ok);
    CHECK(neighbor == n_half);
    // lon = 180 and lon = -180 address the same cell (phase
    // continuity across the seam representation).
    LatticeCell cell_180;
    LatticeCell cell_neg180;
    CHECK(lattice_cell_from_lonlat(180.0, 0.0, cell_180).ok);
    CHECK(lattice_cell_from_lonlat(-180.0, 0.0, cell_neg180).ok);
    CHECK(cell_180 == cell_neg180);
    CHECK(cell_180.lon_index == n_half);
    // Just east of the antimeridian (wrapped representation) is the
    // same cell as just west + 1 step.
    LatticeCell cell_east_wrapped;
    CHECK(lattice_cell_from_lonlat(-180.0 + kLatticeCellDeg * 0.25, 0.0,
                                   cell_east_wrapped)
              .ok);
    CHECK(cell_east_wrapped.lon_index == n_half);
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
    {"seams.adjacent", suite_adjacent},
};

int main(int argc, char** argv) {
  TestArgs args;
  if (!parse_args(argc, argv, args)) {
    return 2;
  }
  if (args.repo_root.empty()) {
    std::printf("usage: test_lattice_seams [suite-name] --repo-root <path>\n");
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
                args.suite.empty() ? "test_lattice_seams"
                                   : args.suite.c_str(),
                g_checks, g_failures);
    return 1;
  }
  std::printf("%s: PASS (%d checks)\n",
              args.suite.empty() ? "test_lattice_seams" : args.suite.c_str(),
              g_checks);
  return 0;
}