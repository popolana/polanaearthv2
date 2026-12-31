// test_dem_snapshots.cpp - self-checking tests for the immutable
// shared snapshot interface (Gate 03, ARCHITECTURE.md 1.2 / INV-13
// discipline).
//
// One binary, one registered suite (ctest name pinned in
// docs/PLAN.md Gate 03): dem_snapshots.immutable. Run with the suite
// name argument, or with no argument, to run the suite. Exit code 0
// on pass. No threads.
//
// Usage: test_dem_snapshots [suite-name] [--repo-root <path>]
//
// Proves: one snapshot per build/burst (repeated builds over the same
// inputs see the SAME immutable snapshot handle; a new burst
// publishes a new snapshot); tiles are SHARED via the handles, never
// copied; mutation of a published snapshot is impossible by
// construction (const handles) and asserted field-wise (INV-13
// discipline: compare fields, never memcmp over padding); the ladder
// consumes snapshot handles handed in by callers.
//
// Gate 03 suites are fully synthetic: no real assets are read (data/
// is read-only for this gate and is NOT touched); --repo-root is
// accepted for runner/pattern consistency with the Gate 02 binaries.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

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
// Synthetic helpers
// ---------------------------------------------------------------------------

static constexpr std::uint32_t kColWidth = 2;
static constexpr std::uint32_t kColHeight = 2;
static constexpr std::size_t kColSamples = kColWidth * kColHeight;

static std::shared_ptr<const DemColumn> make_col(double base,
                                                 const std::vector<int>& covered) {
  std::vector<double> heights(kColSamples);
  std::vector<std::uint8_t> cov(kColSamples, 0);
  for (std::size_t i = 0; i < kColSamples; ++i) {
    heights[i] = base + static_cast<double>(i);
  }
  for (int idx : covered) {
    if (idx >= 0 && static_cast<std::size_t>(idx) < kColSamples) {
      cov[static_cast<std::size_t>(idx)] = 1;
    }
  }
  DemColumn column;
  if (!make_dem_column(kColWidth, kColHeight, heights, cov, column).ok) {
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

// INV-13 discipline: field-wise snapshot comparison, never memcmp over
// struct padding. Tile CONTENT is compared field-wise as well.
static bool snapshots_field_wise_equal(const DemSnapshot& a,
                                       const DemSnapshot& b) {
  if (a.columns().size() != b.columns().size()) {
    return false;
  }
  for (std::size_t i = 0; i < a.columns().size(); ++i) {
    const DemNamedColumn& ca = a.columns()[i];
    const DemNamedColumn& cb = b.columns()[i];
    if (ca.name != cb.name || ca.kind != cb.kind || ca.zoom != cb.zoom) {
      return false;
    }
    if (ca.column.get() != cb.column.get()) {
      return false;
    }
    if (!ca.column || !cb.column) {
      continue;
    }
    if (ca.column->width != cb.column->width ||
        ca.column->height != cb.column->height) {
      return false;
    }
    if (ca.column->heights != cb.column->heights) {
      return false;
    }
    if (ca.column->covered != cb.column->covered) {
      return false;
    }
  }
  return true;
}

// ---------------------------------------------------------------------------
// Suite: dem_snapshots.immutable
// ---------------------------------------------------------------------------

static void suite_immutable(const TestArgs& args) {
  g_suite = "dem_snapshots.immutable";
  (void)args;

  auto col_a = make_col(10.0, {0, 1, 2});
  auto col_b = make_col(50.0, {0, 1, 2, 3});
  if (!col_a || !col_b) {
    return;
  }

  // --- tiles are SHARED, never copied across the snapshot interface ---
  DemSnapshotPublisher publisher;
  std::vector<DemNamedColumn> inputs = {
      named_source("live/z13_x0_y0", DemSourceKind::Live, 13, col_a),
      named_source("atlas_base", DemSourceKind::BaseAtlas, 0, col_b),
  };
  const DemSnapshotHandle handle = publisher.publish(inputs);
  CHECK(handle != nullptr);
  if (!handle) {
    return;
  }
  CHECK(handle->columns().size() == 2);
  // The snapshot's tile handles ARE the input handles (pointer
  // identity: shared, never copied).
  CHECK(handle->columns()[0].column.get() == col_a.get());
  CHECK(handle->columns()[1].column.get() == col_b.get());
  CHECK(col_a.use_count() >= 2);
  CHECK(col_b.use_count() >= 2);
  // Metadata order and identity preserved.
  CHECK(handle->columns()[0].name == "live/z13_x0_y0");
  CHECK(handle->columns()[0].kind == DemSourceKind::Live);
  CHECK(handle->columns()[0].zoom == 13);
  CHECK(handle->columns()[1].kind == DemSourceKind::BaseAtlas);

  // The snapshot owns its metadata vector: clearing the caller's
  // input vector cannot mutate the published snapshot.
  inputs.clear();
  CHECK(handle->columns().size() == 2);

  // --- one snapshot per build/burst: repeated builds over the same
  // inputs see the SAME immutable snapshot handle ---
  for (int burst = 0; burst < 5; ++burst) {
    const std::vector<DemNamedColumn> rebuild = {
        named_source("live/z13_x0_y0", DemSourceKind::Live, 13, col_a),
        named_source("atlas_base", DemSourceKind::BaseAtlas, 0, col_b),
    };
    const DemSnapshotHandle again = publisher.publish(rebuild);
    CHECK(again.get() == handle.get());  // pointer-equal: same snapshot
  }

  // --- a new burst publishes a new snapshot (input change) ---
  const std::vector<DemNamedColumn> changed = {
      named_source("live/z13_x0_y0", DemSourceKind::Live, 13, col_a),
      named_source("atlas_base", DemSourceKind::BaseAtlas, 0, col_b),
  };
  // Same inputs as the cached burst -> still the same handle.
  CHECK(publisher.publish(changed).get() == handle.get());
  // A changed zoom is a new burst -> a new handle.
  const std::vector<DemNamedColumn> new_burst = {
      named_source("live/z13_x0_y0", DemSourceKind::Live, 12, col_a),
      named_source("atlas_base", DemSourceKind::BaseAtlas, 0, col_b),
  };
  const DemSnapshotHandle next = publisher.publish(new_burst);
  CHECK(next.get() != handle.get());
  // The old snapshot remains valid and immutable for its burst: its
  // fields are unchanged (field-wise, never memcmp).
  CHECK(handle->columns()[0].zoom == 13);
  CHECK(handle->columns()[0].column.get() == col_a.get());
  CHECK(handle->columns()[1].column.get() == col_b.get());
  // The new snapshot carries the new burst's inputs.
  CHECK(next->columns()[0].zoom == 12);

  // --- burst semantics: only the most recent input set is cached;
  // republishing an older input set publishes a fresh snapshot ---
  const DemSnapshotHandle back_to_old = publisher.publish(
      {named_source("live/z13_x0_y0", DemSourceKind::Live, 13, col_a),
       named_source("atlas_base", DemSourceKind::BaseAtlas, 0, col_b)});
  CHECK(back_to_old.get() != handle.get());
  CHECK(back_to_old.get() != next.get());

  // --- input identity is tile-handle pointer identity: a NEW
  // DemColumn object with equal content is a new burst ---
  auto col_a_copy = make_col(10.0, {0, 1, 2});
  CHECK(col_a_copy.get() != col_a.get());  // distinct object, equal content
  const DemSnapshotHandle copied_tile_burst = publisher.publish(
      {named_source("live/z13_x0_y0", DemSourceKind::Live, 13, col_a_copy),
       named_source("atlas_base", DemSourceKind::BaseAtlas, 0, col_b)});
  CHECK(copied_tile_burst.get() != back_to_old.get());
  // The field-wise comparator (INV-13 discipline) sees the tile-handle
  // pointer difference: equal metadata with different tile handles is
  // NOT the same snapshot, and the publisher republished.
  CHECK(snapshots_field_wise_equal(*back_to_old, *copied_tile_burst) == false);

  // --- two independent publishers with equal inputs produce
  // field-wise identical snapshots (immutability by construction:
  // the only handle type is shared_ptr<const DemSnapshot>) ---
  DemSnapshotPublisher publisher_two;
  const DemSnapshotHandle handle_two = publisher_two.publish(
      {named_source("live/z13_x0_y0", DemSourceKind::Live, 13, col_a),
       named_source("atlas_base", DemSourceKind::BaseAtlas, 0, col_b)});
  CHECK(handle_two.get() != handle.get());  // distinct publisher
  CHECK(snapshots_field_wise_equal(*handle, *handle_two));
  // Const-handle immutability: repeated field reads are stable (no
  // mutation path exists through a const handle; the column vector
  // is private with a const accessor).
  const DemSnapshot* const snap = handle.get();
  CHECK(snap->columns().size() == 2);
  // Field-wise stability across reads.
  CHECK(snapshots_field_wise_equal(*snap, *handle));

  // --- the ladder consumes snapshot handles handed in by callers ---
  {
    std::vector<DemNamedColumn> ladder_inputs = {
        named_source("atlas_base", DemSourceKind::BaseAtlas, 0,
                     make_col(100.0, {0, 1, 2, 3})),
        named_source("live/z13_x0_y0", DemSourceKind::Live, 13,
                     make_col(600.0, {0, 1, 2})),
    };
    DemSnapshotPublisher ladder_publisher;
    const DemSnapshotHandle ladder_snapshot =
        ladder_publisher.publish(ladder_inputs);
    CHECK(ladder_snapshot != nullptr);

    DemResolvedColumn from_snapshot;
    DemLadderStats stats_from_snapshot;
    CHECK(resolve_dem_ladder(ladder_snapshot->columns(), from_snapshot,
                             stats_from_snapshot)
              .ok);
    DemResolvedColumn from_inputs;
    DemLadderStats stats_from_inputs;
    CHECK(resolve_dem_ladder(ladder_inputs, from_inputs, stats_from_inputs).ok);

    // Field-wise identical results (never memcmp over padding).
    CHECK(from_snapshot.width == from_inputs.width);
    CHECK(from_snapshot.height == from_inputs.height);
    CHECK(from_snapshot.heights == from_inputs.heights);
    CHECK(from_snapshot.covered == from_inputs.covered);
    CHECK(from_snapshot.winners == from_inputs.winners);
    // C3 order enforced through the snapshot: live wins 0..2, the
    // atlas (last) wins sample 3.
    CHECK(from_snapshot.winners.size() == 4);
    if (from_snapshot.winners.size() == 4) {
      CHECK(from_snapshot.winners[0] == 1);
      CHECK(from_snapshot.winners[1] == 1);
      CHECK(from_snapshot.winners[2] == 1);
      CHECK(from_snapshot.winners[3] == 0);
    }
    CHECK(stats_from_snapshot.total_samples == 4);
    CHECK(stats_from_snapshot.uncovered_samples == 0);
  }

  // --- empty publish: a valid (empty) snapshot; republishing the
  // empty input set reuses the same handle ---
  {
    DemSnapshotPublisher empty_publisher;
    const DemSnapshotHandle empty_one = empty_publisher.publish({});
    const DemSnapshotHandle empty_two = empty_publisher.publish({});
    CHECK(empty_one != nullptr);
    CHECK(empty_one.get() == empty_two.get());
    CHECK(empty_one->columns().empty());
    // The ladder rejects an empty source set loudly.
    DemResolvedColumn res;
    DemLadderStats stats;
    CHECK(resolve_dem_ladder(empty_one->columns(), res, stats).error ==
          DemLadderError::EmptySources);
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
    {"dem_snapshots.immutable", suite_immutable},
};

int main(int argc, char** argv) {
  TestArgs args;
  if (!parse_args(argc, argv, args)) {
    return 2;
  }
  if (args.repo_root.empty()) {
    std::printf("usage: test_dem_snapshots [suite-name] --repo-root <path>\n");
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
                args.suite.empty() ? "test_dem_snapshots" : args.suite.c_str(),
                g_checks, g_failures);
    return 1;
  }
  std::printf("%s: PASS (%d checks)\n",
              args.suite.empty() ? "test_dem_snapshots" : args.suite.c_str(),
              g_checks);
  return 0;
}