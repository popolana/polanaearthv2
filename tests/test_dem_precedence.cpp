// test_dem_precedence.cpp - self-checking tests for the C3 DEM
// precedence ladder (Gate 03, INV-06 / INV-07).
//
// One binary, two registered suites (ctest names pinned in
// docs/PLAN.md Gate 03): dem_precedence.ladder and
// dem_precedence.holes. Run with a suite name argument, or with no
// argument, to run every registered suite. Exit code 0 on pass.
// No threads.
//
// Usage: test_dem_precedence [suite-name] [--repo-root <path>]
//
// Gate 03 suites are fully synthetic: no real assets are read (data/
// is read-only for this gate and is NOT touched); --repo-root is
// accepted for runner/pattern consistency with the Gate 02 binaries.
//
// INV-06: every sample resolves to EXACTLY ONE source in the C3
// order - no max() across sources, no inter-zoom feathering.
// INV-07: uncovered samples carry an explicit coverage bit and
// degrade LOUDLY (counted); ground is NEVER fabricated (no zero
// fills, no synthesized parents).
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <vector>

#include "data_layer/cache_caps.hpp"  // raw_tile_key_to_name (name-form source)
#include "data_layer/dem_live.hpp"
#include "data_layer/dem_sparse.hpp"
#include "data_layer/dem_stack.hpp"

using namespace polanaearth::data;

// ---------------------------------------------------------------------------
// Tiny check framework (same pattern as the Gate 02 tests)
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
// Synthetic column builders
// ---------------------------------------------------------------------------

// Grid geometry for the synthetic scenarios: 4x4 = 16 samples,
// row-major, row 0 = north (DATA_FORMATS.md section 4).
static constexpr std::uint32_t kGridWidth = 4;
static constexpr std::uint32_t kGridHeight = 4;
static constexpr std::size_t kGridSamples = kGridWidth * kGridHeight;

// Builds a synthetic column: heights[i] = base + i for every sample;
// covered_indices mark coverage-bit-1 samples; nodata_indices mark
// samples that are covered (bit 1) but carry the nodata sentinel
// (the -32768.0 m encoding floor, DATA_FORMATS.md section 4).
static std::shared_ptr<const DemColumn> make_synthetic_column(
    double base, const std::vector<int>& covered_indices,
    const std::vector<int>& nodata_indices) {
  std::vector<double> heights(kGridSamples);
  std::vector<std::uint8_t> covered(kGridSamples, 0);
  for (std::size_t i = 0; i < kGridSamples; ++i) {
    heights[i] = base + static_cast<double>(i);
  }
  for (int idx : covered_indices) {
    if (idx >= 0 && static_cast<std::size_t>(idx) < kGridSamples) {
      covered[static_cast<std::size_t>(idx)] = 1;
    }
  }
  for (int idx : nodata_indices) {
    if (idx >= 0 && static_cast<std::size_t>(idx) < kGridSamples) {
      covered[static_cast<std::size_t>(idx)] = 1;
      heights[static_cast<std::size_t>(idx)] = kDemNodataSentinelM;
    }
  }
  DemColumn column;
  const DemColumnStatus status =
      make_dem_column(kGridWidth, kGridHeight, heights, covered, column);
  if (status.has_error()) {
    std::printf("FAIL [%s] synthetic column construction rejected\n", g_suite);
    ++g_failures;
    return nullptr;
  }
  return std::make_shared<DemColumn>(std::move(column));
}

static DemNamedColumn named_source(const char* name, DemSourceKind kind,
                                   std::uint32_t zoom,
                                   std::shared_ptr<const DemColumn> column) {
  DemNamedColumn source;
  source.name = name;
  source.kind = kind;
  source.zoom = zoom;
  source.column = std::move(column);
  return source;
}

// The six-source synthetic scenario, input order DELIBERATELY shuffled
// (atlas first, live last) to prove the resolver enforces the C3 order
// itself. Coverage map (sample index = row*4 + col, row 0 = north):
//
//   live z13   (idx 4): covers {0..5},  NODATA at 3,  values 600+i
//   live z10   (idx 1): covers {0,1,2,3},             values 500+i
//   sparse z12 (idx 5): covers {4..9},                 values 300+i
//   sparse z9  (idx 2): covers {8..11},                values 400+i
//   overlay_b  (idx 3): covers {12,13,14},             values 200+i
//   atlas      (idx 0): covers all,                    values 100+i
//
// Ladder consultation order: z13, z10, z12, z9, overlay_b, atlas.
//
// The holes variant changes only the bottom band: atlas excludes
// {14, 15} and overlay_b is NODATA at 14, producing two holes.
struct Scenario {
  std::vector<DemNamedColumn> sources;
};

static Scenario make_scenario(bool holes_variant) {
  Scenario scenario;
  std::vector<int> all;
  for (int i = 0; i < static_cast<int>(kGridSamples); ++i) all.push_back(i);

  std::vector<int> atlas_covered;
  for (int i = 0; i < static_cast<int>(kGridSamples); ++i) {
    if (holes_variant && (i == 14 || i == 15)) continue;
    atlas_covered.push_back(i);
  }
  std::vector<int> overlay_nodata;
  if (holes_variant) overlay_nodata.push_back(14);

  scenario.sources.push_back(named_source(
      "atlas_base", DemSourceKind::BaseAtlas, 0,
      make_synthetic_column(100.0, atlas_covered, {})));
  scenario.sources.push_back(named_source(
      "live/z10_x0_y0", DemSourceKind::Live, 10,
      make_synthetic_column(500.0, {0, 1, 2, 3}, {})));
  scenario.sources.push_back(named_source(
      "z9_x1_y1.png", DemSourceKind::RawSparse, 9,
      make_synthetic_column(400.0, {8, 9, 10, 11}, {})));
  scenario.sources.push_back(named_source(
      "overlay_b", DemSourceKind::FrozenOverlay, 0,
      make_synthetic_column(200.0, {12, 13, 14}, overlay_nodata)));
  scenario.sources.push_back(named_source(
      "live/z13_x0_y0", DemSourceKind::Live, 13,
      make_synthetic_column(600.0, {0, 1, 2, 3, 4, 5}, {3})));
  scenario.sources.push_back(named_source(
      "z12_x2_y2.png", DemSourceKind::RawSparse, 12,
      make_synthetic_column(300.0, {4, 5, 6, 7, 8, 9}, {})));
  return scenario;
}

// Expected winner index per sample for the ladder (non-holes)
// scenario, in the input order above:
//   i=0,1,2: live z13 (idx 4);  i=3: nodata fall-through to live z10
//   (idx 1); i=4,5: live z13 beats sparse z12 (highest covering zoom
//   wins, exact value, no feather); i=6,7: sparse z12 (idx 5);
//   i=8,9: sparse z12 (idx 5) beats sparse z9 (finest-first, NOT
//   max: 300+ beats 400+); i=10,11: sparse z9 (idx 2);
//   i=12,13,14: overlay_b (idx 3); i=15: atlas (idx 0).
static const int kLadderExpectedWinners[16] = {
    4, 4, 4, 1, 4, 4, 5, 5, 5, 5, 2, 2, 3, 3, 3, 0};

// ---------------------------------------------------------------------------
// Suite: dem_precedence.ladder
// ---------------------------------------------------------------------------

static void suite_ladder(const TestArgs& args) {
  g_suite = "dem_precedence.ladder";
  (void)args;

  // --- pinned nodata sentinel (DATA_FORMATS.md section 4) ---
  CHECK(kDemNodataSentinelM == -32768.0);
  CHECK(is_dem_nodata(kDemNodataSentinelM));
  CHECK(!is_dem_nodata(-32767.996));
  CHECK(!is_dem_nodata(0.0));

  // --- C3 overlay edge-feather parameter (C3; distinct from
  // inter-zoom feathering, which the ladder never does) ---
  CHECK(kOverlayEdgeFeatherDefault == 0.05);
  CHECK(clamp_overlay_edge_feather(0.05) == 0.05);
  CHECK(clamp_overlay_edge_feather(-1.0) == kOverlayEdgeFeatherClampMin);
  CHECK(clamp_overlay_edge_feather(1.0) == kOverlayEdgeFeatherClampMax);
  CHECK(kOverlayEdgeFeatherClampMin == 0.0);
  CHECK(kOverlayEdgeFeatherClampMax == 0.25);

  // --- full ladder resolution over the shuffled six-source input ---
  const Scenario scenario = make_scenario(false);
  DemResolvedColumn resolved;
  DemLadderStats stats;
  const DemLadderStatus status =
      resolve_dem_ladder(scenario.sources, resolved, stats);
  CHECK(status.ok);
  if (!status.ok) {
    return;
  }

  CHECK(resolved.width == kGridWidth);
  CHECK(resolved.height == kGridHeight);
  CHECK(stats.total_samples == kGridSamples);
  CHECK(stats.covered_samples == kGridSamples);
  CHECK(stats.uncovered_samples == 0);

  // Per-sample single-source selection in exact C3 order (INV-06).
  for (std::size_t i = 0; i < kGridSamples; ++i) {
    CHECK(resolved.covered[i] == 1);
    CHECK(resolved.winners[i] == kLadderExpectedWinners[i]);
    // The resolved value is the winning source's value EXACTLY: no
    // max(), no inter-zoom feather, no blending.
    const DemNamedColumn& winner = scenario.sources[resolved.winners[i]];
    CHECK(resolved.heights[i] == winner.column->heights[i]);
    // Never a hole value on a covered sample.
    CHECK(!is_dem_nodata(resolved.heights[i]));
  }

  // Loud accounting (INV-07 discipline applies to every resolution).
  // nodata fall-throughs: sample 3 (live z13 sentinel) only.
  CHECK(stats.nodata_fallthroughs == 1);
  // Uncovered fall-through probes (hand-counted from the coverage
  // map above): i6,i7,i8,i9: 2 each; i10,i11: 3 each; i12,i13,i14: 4
  // each; i15: 5. Total 31.
  CHECK(stats.uncovered_fallthroughs == 31);
  // Per-input-source winner counts: atlas 1, live z10 1, sparse z9 2,
  // overlay_b 3, live z13 5, sparse z12 4; sum == total samples.
  CHECK(stats.winner_samples_per_source.size() == scenario.sources.size());
  if (stats.winner_samples_per_source.size() == scenario.sources.size()) {
    CHECK(stats.winner_samples_per_source[0] == 1);  // atlas
    CHECK(stats.winner_samples_per_source[1] == 1);  // live z10
    CHECK(stats.winner_samples_per_source[2] == 2);  // sparse z9
    CHECK(stats.winner_samples_per_source[3] == 3);  // overlay_b
    CHECK(stats.winner_samples_per_source[4] == 5);  // live z13
    CHECK(stats.winner_samples_per_source[5] == 4);  // sparse z12
    std::size_t sum = 0;
    for (std::size_t count : stats.winner_samples_per_source) sum += count;
    CHECK(sum == kGridSamples);
  }

  // --- INV-06 spot checks: no max(), no inter-zoom feather ---
  // Sample 4: live z13 (604) and sparse z12 (304) both cover; the
  // highest covering zoom wins with the EXACT z13 value.
  CHECK(resolved.winners[4] == 4);
  CHECK(resolved.heights[4] == 604.0);
  CHECK(resolved.heights[4] != 304.0);
  CHECK(resolved.heights[4] != (604.0 + 304.0) / 2.0);  // no feather blend
  // Sample 8: sparse z12 (308) and sparse z9 (408) both cover;
  // finest-first picks z12 (308), NOT the max (408), NOT a blend.
  CHECK(resolved.winners[8] == 5);
  CHECK(resolved.heights[8] == 308.0);
  CHECK(resolved.heights[8] != 408.0);
  // Sample 3: live z13 nodata falls through to live z10 (503),
  // exactly - no blend with the sentinel.
  CHECK(resolved.winners[3] == 1);
  CHECK(resolved.heights[3] == 503.0);

  // --- row 0 = north preserved through resolution (DATA_FORMATS.md
  // section 4): a 1x2 column with row 0 north resolves in order. ---
  {
    std::vector<double> heights = {900.0, 950.0};
    std::vector<std::uint8_t> covered = {1, 1};
    DemColumn column;
    CHECK(make_dem_column(1, 2, heights, covered, column).ok);
    std::vector<DemNamedColumn> sources = {
        named_source("north_first", DemSourceKind::BaseAtlas, 0,
                     std::make_shared<DemColumn>(std::move(column)))};
    DemResolvedColumn r;
    DemLadderStats s;
    CHECK(resolve_dem_ladder(sources, r, s).ok);
    CHECK(r.heights.size() == 2);
    if (r.heights.size() == 2) {
      CHECK(r.heights[0] == 900.0);  // row 0 = north stays first
      CHECK(r.heights[1] == 950.0);
    }
  }

  // --- live set exposes ladder-order sources (highest zoom first) ---
  {
    DemLiveSet live;
    CHECK(live.add_tile(10, 0, 0, make_synthetic_column(500.0, {0}, {})).ok);
    CHECK(live.add_tile(13, 0, 0, make_synthetic_column(600.0, {0}, {})).ok);
    CHECK(live.add_tile(8, 0, 0, make_synthetic_column(400.0, {0}, {})).ok);
    CHECK(live.tile_count() == 3);
    const std::vector<DemNamedColumn> ordered = live.ordered_columns();
    CHECK(ordered.size() == 3);
    if (ordered.size() == 3) {
      CHECK(ordered[0].zoom == 13);  // highest covering zoom wins
      CHECK(ordered[1].zoom == 10);
      CHECK(ordered[2].zoom == 8);
      CHECK(ordered[0].kind == DemSourceKind::Live);
      CHECK(ordered[0].name == "live/z13_x0_y0");
    }
    CHECK(live.get_tile(13, 0, 0) != nullptr);
    CHECK(live.get_tile(12, 0, 0) == nullptr);
    // Invalid zoom / extent rejection is loud.
    CHECK(live.add_tile(0, 0, 0, make_synthetic_column(1.0, {0}, {})).has_error());
    CHECK(live.add_tile(13, 8192, 0, make_synthetic_column(1.0, {0}, {})).has_error());
    CHECK(live.add_tile(13, -1, 0, make_synthetic_column(1.0, {0}, {})).has_error());
  }

  // --- sparse set finest-first order and strict names ---
  {
    DemSparseSet sparse;
    CHECK(sparse.add_tile("z13_x100_y200.png", make_synthetic_column(1.0, {0}, {})).ok);
    CHECK(sparse.add_tile("z9_x10_y20.png", make_synthetic_column(2.0, {0}, {})).ok);
    CHECK(sparse.add_tile("z12_x50_y100.png", make_synthetic_column(3.0, {0}, {})).ok);
    CHECK(sparse.tile_count() == 3);
    const std::vector<RawTileKey> order = sparse.finest_first_order();
    CHECK(order.size() == 3);
    if (order.size() == 3) {
      CHECK(order[0].zoom == 13);  // finest-first (mpp order, z-descending)
      CHECK(order[1].zoom == 12);
      CHECK(order[2].zoom == 9);
    }
    const std::vector<DemNamedColumn> sources = sparse.to_ladder_sources();
    CHECK(sources.size() == 3);
    if (sources.size() == 3) {
      CHECK(sources[0].kind == DemSourceKind::RawSparse);
      CHECK(sources[0].name == "z13_x100_y200.png");
      CHECK(sources[0].zoom == 13);
    }
  }

  // --- Terrarium decode formula (DATA_FORMATS.md section 4, pinned) ---
  {
    // elevation_m = R * 256 + G + B / 256 - 32768.
    CHECK(terrarium_rgb_decode_m(128, 64, 128) == 64.5);
    CHECK(terrarium_rgb_decode_m(0, 0, 0) == -32768.0);  // the sentinel floor
    CHECK(terrarium_rgb_decode_m(255, 255, 255) == 255.0 * 256.0 + 255.0 + 255.0 / 256.0 - 32768.0);
    CHECK(is_dem_nodata(terrarium_rgb_decode_m(0, 0, 0)));
  }
}

// ---------------------------------------------------------------------------
// Suite: dem_precedence.holes
// ---------------------------------------------------------------------------

static void suite_holes(const TestArgs& args) {
  g_suite = "dem_precedence.holes";
  (void)args;

  // --- holes variant: two samples degrade to loud counted holes ---
  const Scenario scenario = make_scenario(true);
  DemResolvedColumn resolved;
  DemLadderStats stats;
  const DemLadderStatus status =
      resolve_dem_ladder(scenario.sources, resolved, stats);
  CHECK(status.ok);
  if (!status.ok) {
    return;
  }

  CHECK(stats.total_samples == kGridSamples);
  CHECK(stats.covered_samples == 14);
  CHECK(stats.uncovered_samples == 2);  // loud hole count (INV-07)
  // nodata fall-throughs: sample 3 (live z13) and sample 14 (overlay).
  CHECK(stats.nodata_fallthroughs == 2);
  // Uncovered fall-through probes: i6..i9: 2 each; i10,i11: 3 each;
  // i12,i13: 4 each; i14: 5 (four uncovered sources + uncovered
  // atlas); i15: 6 (all sources uncovered). Total 33.
  CHECK(stats.uncovered_fallthroughs == 33);

  // The two holes: sample 14 (overlay nodata + atlas uncovered) and
  // sample 15 (nothing covers).
  CHECK(resolved.covered[14] == 0);
  CHECK(resolved.covered[15] == 0);
  CHECK(resolved.winners[14] == -1);
  CHECK(resolved.winners[15] == -1);
  // Ground is NEVER fabricated (INV-07): hole heights are the nodata
  // sentinel, never zero-filled, never synthesized.
  CHECK(resolved.heights[14] == kDemNodataSentinelM);
  CHECK(resolved.heights[15] == kDemNodataSentinelM);
  CHECK(resolved.heights[14] != 0.0);
  CHECK(resolved.heights[15] != 0.0);

  // Every covered sample still resolves single-source with the exact
  // winning value (holes never blur the INV-06 selection).
  for (std::size_t i = 0; i < kGridSamples; ++i) {
    if (resolved.covered[i] != 1) continue;
    CHECK(resolved.winners[i] >= 0);
    if (resolved.winners[i] >= 0) {
      const DemNamedColumn& winner =
          scenario.sources[static_cast<std::size_t>(resolved.winners[i])];
      CHECK(resolved.heights[i] == winner.column->heights[i]);
      CHECK(!is_dem_nodata(resolved.heights[i]));
    }
  }
  // Covered samples 12 and 13 still come from overlay_b; sample 14's
  // nodata fell through (not fabricated); sample 15 has no source.
  CHECK(resolved.winners[12] == 3);
  CHECK(resolved.heights[12] == 212.0);
  CHECK(resolved.winners[13] == 3);
  CHECK(resolved.heights[13] == 213.0);

  // --- corrupt / invalid inputs are rejected loudly (never silently
  // accepted, never thrown), out parameters left untouched ---
  {
    // Non-finite height: corrupt, rejected with an error code.
    std::vector<double> heights(4, 1.0);
    std::vector<std::uint8_t> covered(4, 1);
    DemColumn out_column;
    heights[2] = std::nan("");
    CHECK(!make_dem_column(2, 2, heights, covered, out_column).ok);
    heights[2] = std::numeric_limits<double>::infinity();
    DemColumnStatus st = make_dem_column(2, 2, heights, covered, out_column);
    CHECK(st.has_error());
    CHECK(st.error == DemColumnError::NonFiniteHeight);
    // Out untouched on rejection.
    heights[2] = 1.0;
    CHECK(make_dem_column(2, 2, heights, covered, out_column).ok);
    CHECK(out_column.width == 2 && out_column.heights.size() == 4);

    // Size mismatch, bad coverage bit, zero dims.
    std::vector<double> short_heights(3, 1.0);
    CHECK(make_dem_column(2, 2, short_heights, covered, out_column).error ==
          DemColumnError::InvalidGeometry);
    std::vector<std::uint8_t> bad_bit(4, 1);
    bad_bit[1] = 2;
    CHECK(make_dem_column(2, 2, heights, bad_bit, out_column).error ==
          DemColumnError::BadCoverageBit);
    CHECK(make_dem_column(0, 2, heights, covered, out_column).error ==
          DemColumnError::InvalidGeometry);

    // Ladder rejections: empty sources, null column, dimension
    // mismatch, corrupt coverage bit, non-finite height. On every
    // failure the out parameters are left untouched.
    DemResolvedColumn res_out;
    res_out.width = 12345;
    res_out.heights = {7.0};
    DemLadderStats stats_out;
    stats_out.total_samples = 999;

    std::vector<DemNamedColumn> empty_sources;
    CHECK(resolve_dem_ladder(empty_sources, res_out, stats_out).error ==
          DemLadderError::EmptySources);
    CHECK(res_out.width == 12345);
    CHECK(stats_out.total_samples == 999);

    std::vector<DemNamedColumn> null_column = {
        named_source("null", DemSourceKind::BaseAtlas, 0, nullptr)};
    CHECK(resolve_dem_ladder(null_column, res_out, stats_out).error ==
          DemLadderError::NullColumn);
    CHECK(res_out.width == 12345);

    // Dimension mismatch: a 2x2 grid against the 4x4 sources.
    std::vector<double> small_heights(4, 5.0);
    std::vector<std::uint8_t> small_covered(4, 1);
    DemColumn small;
    CHECK(make_dem_column(2, 2, small_heights, small_covered, small).ok);
    std::vector<DemNamedColumn> mismatched = scenario.sources;
    mismatched[0].column = std::make_shared<DemColumn>(std::move(small));
    CHECK(resolve_dem_ladder(mismatched, res_out, stats_out).error ==
          DemLadderError::DimensionMismatch);
    CHECK(res_out.width == 12345);

    // Corrupt coverage bit inside a source column (built directly,
    // bypassing make_dem_column): rejected.
    std::vector<DemNamedColumn> bad_coverage = scenario.sources;
    auto corrupt = std::make_shared<DemColumn>(*bad_coverage[0].column);
    corrupt->covered[0] = 7;
    bad_coverage[0].column = corrupt;
    CHECK(resolve_dem_ladder(bad_coverage, res_out, stats_out).error ==
          DemLadderError::BadCoverageBit);
    CHECK(res_out.width == 12345);

    // Non-finite height inside a source column: rejected.
    std::vector<DemNamedColumn> nan_column = scenario.sources;
    auto nan_tile = std::make_shared<DemColumn>(*nan_column[0].column);
    nan_tile->heights[1] = std::nan("");
    nan_column[0].column = nan_tile;
    CHECK(resolve_dem_ladder(nan_column, res_out, stats_out).error ==
          DemLadderError::NonFiniteHeight);
    CHECK(res_out.width == 12345);
    CHECK(stats_out.total_samples == 999);
  }

  // --- sparse set: wrong-form names and corrupt tiles are non-fatal
  // counted holes, never fabricated (INV-07) ---
  {
    DemSparseSet sparse;
    // Wrong-form names: uppercase extension, leading zero, wrong
    // extension, trailing garbage, sign.
    CHECK(!sparse.add_tile("z13_x100_y200.PNG", make_synthetic_column(1.0, {0}, {})).ok);
    CHECK(!sparse.add_tile("z013_x1_y1.png", make_synthetic_column(1.0, {0}, {})).ok);
    CHECK(!sparse.add_tile("z13_x1_y1.jpg", make_synthetic_column(1.0, {0}, {})).ok);
    CHECK(!sparse.add_tile("z13_x1_y1.png ", make_synthetic_column(1.0, {0}, {})).ok);
    CHECK(!sparse.add_tile("z13_x-1_y1.png", make_synthetic_column(1.0, {0}, {})).ok);
    CHECK(sparse.rejected_name_count() == 5);
    CHECK(sparse.tile_count() == 0);  // nothing fabricated

    // Corrupt tiles: null handle, zero-dimension column.
    CHECK(!sparse.add_tile("z13_x1_y1.png", nullptr).ok);
    DemColumn zero_dim;
    zero_dim.width = 0;
    zero_dim.height = 0;
    CHECK(!sparse
               .add_tile("z13_x1_y2.png", std::make_shared<DemColumn>(zero_dim))
               .ok);
    CHECK(sparse.corrupt_tile_count() == 2);
    CHECK(sparse.tile_count() == 0);

    // Valid tiles after the holes above are accepted (non-fatal).
    RawTileKey key;
    DemSparseNameStatus name_status;
    name_status = parse_raw_tile_file_name("z13_x100_y200.png", key);
    CHECK(name_status.ok);
    CHECK(key.zoom == 13 && key.x == 100 && key.y == 200);
    CHECK(parse_raw_tile_file_name("z1_x0_y0.png", key).ok);
    CHECK(key.zoom == 1 && key.x == 0 && key.y == 0);
    CHECK(parse_raw_tile_file_name("z30_x0_y0.png", key).ok);
    CHECK(key.zoom == 30);
    // Round-trip: the parsed key reproduces the strict on-disk name
    // via the cache_caps name form (the single source for the name
    // format; reused, not forked).
    CHECK(raw_tile_key_to_name(key) == "z30_x0_y0.png");
    CHECK(parse_raw_tile_file_name("z13_x100_y200.png", key).ok);
    CHECK(raw_tile_key_to_name(key) == "z13_x100_y200.png");
    CHECK(parse_raw_tile_file_name("z0_x0_y0.png", key).error ==
          DemSparseNameError::OutOfRange);
    CHECK(parse_raw_tile_file_name("z31_x0_y0.png", key).error ==
          DemSparseNameError::OutOfRange);
    CHECK(parse_raw_tile_file_name("z13_x8192_y0.png", key).error ==
          DemSparseNameError::OutOfRange);

    // Inherited 512-tile resident cap (DATA_FORMATS.md section 4):
    // the 513th distinct tile is rejected LOUDLY (counted).
    for (int i = 0; i < 512; ++i) {
      const std::string name = "z13_x" + std::to_string(i) + "_y0.png";
      CHECK(sparse.add_tile(name, make_synthetic_column(1.0, {0}, {})).ok);
    }
    CHECK(sparse.tile_count() == 512);
    const std::string overflow_name = "z13_x512_y0.png";
    CHECK(!sparse.add_tile(overflow_name, make_synthetic_column(1.0, {0}, {})).ok);
    CHECK(sparse.cap_reject_count() == 1);
    CHECK(sparse.tile_count() == 512);  // cap held; nothing fabricated
    // Same-name replacement replaces (counted), not grows.
    CHECK(sparse
              .add_tile("z13_x0_y0.png", make_synthetic_column(2.0, {0}, {}))
              .ok);
    CHECK(sparse.replacement_count() == 1);
    CHECK(sparse.tile_count() == 512);
  }

  // --- live set: inherited 128-tile cap rejects loudly ---
  {
    DemLiveSet live;
    for (int i = 0; i < 128; ++i) {
      CHECK(live.add_tile(13, i, 0, make_synthetic_column(1.0, {0}, {})).ok);
    }
    CHECK(live.tile_count() == 128);
    CHECK(!live.add_tile(13, 128, 0, make_synthetic_column(1.0, {0}, {})).ok);
    CHECK(live.rejected_count() == 1);
    CHECK(live.tile_count() == 128);  // cap held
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
    {"dem_precedence.ladder", suite_ladder},
    {"dem_precedence.holes", suite_holes},
};

int main(int argc, char** argv) {
  TestArgs args;
  if (!parse_args(argc, argv, args)) {
    return 2;
  }
  if (args.repo_root.empty()) {
    std::printf("usage: test_dem_precedence [suite-name] --repo-root <path>\n");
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
                args.suite.empty() ? "test_dem_precedence" : args.suite.c_str(),
                g_checks, g_failures);
    return 1;
  }
  std::printf("%s: PASS (%d checks)\n",
              args.suite.empty() ? "test_dem_precedence" : args.suite.c_str(),
              g_checks);
  return 0;
}