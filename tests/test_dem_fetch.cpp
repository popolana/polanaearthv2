// test_dem_fetch.cpp - self-checking tests for the fetch-worker seam
// (Gate 03, INV-15) and the C3 parent-chain backfill.
//
// One binary, two registered suites (ctest names pinned in
// docs/PLAN.md Gate 03): dem_fetch.fake and dem_fetch.parent_backfill.
// Run with a suite name argument, or with no argument, to run every
// registered suite. Exit code 0 on pass.
//
// Usage: test_dem_fetch [suite-name] [--repo-root <path>]
//
// Threads: this binary may use std::thread ONLY through the dem_fetch
// worker seam (rule: only the dem_fetch worker seam and its tests).
// Every test is deterministic: the fake fetcher and fake clock are
// injected, the worker is either driven manually (pump_all, no
// thread) or bounded by an explicit quiescence poll, and every thread
// is joined (stop()) before the binary exits 0.
//
// Gate 03 suites are fully synthetic: no real assets are read (data/
// is read-only for this gate and is NOT touched); --repo-root is
// accepted for runner/pattern consistency with the Gate 02 binaries.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "data_layer/cache_caps.hpp"  // RawTileKey
#include "data_layer/dem_fetch.hpp"
#include "data_layer/dem_stack.hpp"   // ladder cross-check for coverage bits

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
// Injected fakes (the seam accepts an INJECTED fetcher; the real
// WinHTTP worker is Gate 11 - this binary contains NO network code)
// ---------------------------------------------------------------------------

static RawTileKey tile_key(std::uint32_t zoom, std::int32_t x,
                           std::int32_t y) {
  return RawTileKey{zoom, x, y};
}

// Deterministic fake fetcher: succeeds with a one-byte synthetic
// payload (the zoom) unless the key was marked to fail. Records call
// count and call order for the determinism assertions.
class FakeFetcher : public IDemFetcher {
 public:
  bool fetch(const RawTileKey& key, FetchResult& out) override {
    ++calls_;
    order_.push_back(key);
    if (failures_.count(key) != 0) {
      return false;  // payload meaningless on failure
    }
    out.bytes.assign(1, static_cast<std::uint8_t>(key.zoom));
    return true;
  }

  void fail_key(const RawTileKey& key) { failures_.insert(key); }
  [[nodiscard]] std::size_t calls() const { return calls_; }
  [[nodiscard]] const std::vector<RawTileKey>& order() const { return order_; }

 private:
  std::size_t calls_ = 0;
  std::vector<RawTileKey> order_;
  std::set<RawTileKey> failures_;
};

// Deterministic fake clock (monotonic, settable by the test).
class FakeClock : public IDemClock {
 public:
  std::uint64_t now_ms() const override { return now_ms_; }
  void set(std::uint64_t ms) { now_ms_ = ms; }

 private:
  std::uint64_t now_ms_ = 0;
};

// Bounded quiescence poll budget for threaded tests (test design
// constant, generous: the fake fetcher is instantaneous, so the poll
// converges in a handful of iterations; the bound only guarantees
// termination). Repeated runs yield identical final state because the
// fake fetcher is deterministic and every accepted request
// terminates (completion or counted failure).
static constexpr int kQuiescencePolls = 1000000;

// ---------------------------------------------------------------------------
// Suite: dem_fetch.fake
// ---------------------------------------------------------------------------

static void suite_fake(const TestArgs& args) {
  g_suite = "dem_fetch.fake";
  (void)args;

  // --- pinned inherited contracts (ARCHITECTURE.md Q3; never
  // re-derived) ---
  CHECK(kDemRequestQueueCapacity == 64);
  CHECK(kDemCompletionQueueCapacity == 64);
  CHECK(kDemFailureCooldownMs == 45000);
  CHECK(kDemRequestWindowSize == 5);
  CHECK(kDemMergeFlushIntervalMs == 250);
  CHECK(kDemDecodeBudgetTilesPerFrame == 3);

  // --- request queue 64 with drops counted (Q3) ---
  {
    FakeClock clock;
    FakeFetcher fetcher;
    DemFetchWorker worker(fetcher, clock);

    std::vector<RawTileKey> keys;
    for (int i = 0; i < 64; ++i) keys.push_back(tile_key(13, i, 0));
    for (const RawTileKey& key : keys) {
      CHECK(worker.enqueue(key) == DemEnqueueResult::Accepted);
    }
    CHECK(worker.queue_depth() == 64);
    // The 65th request is rejected and the drop is counted (never
    // silent, never drop-oldest on the REQUEST side either).
    CHECK(worker.enqueue(tile_key(13, 64, 0)) ==
          DemEnqueueResult::RejectedQueueFull);
    CHECK(worker.drops_queue_full() == 1);
    CHECK(worker.queue_depth() == 64);

    // Drain: all 64 complete, in FIFO request order.
    worker.pump_all();
    CHECK(fetcher.calls() == 64);
    CHECK(worker.completion_depth() == 64);
    CHECK(worker.queue_depth() == 0);
    FetchCompletion completion;
    for (int i = 0; i < 64; ++i) {
      CHECK(worker.take_completion(completion));
      CHECK(completion.key == keys[static_cast<std::size_t>(i)]);
      CHECK(completion.bytes.size() == 1);
      if (completion.bytes.size() == 1) {
        CHECK(completion.bytes[0] == 13);  // synthetic payload: the zoom
      }
    }
    CHECK(!worker.take_completion(completion));
  }

  // --- completion queue 64: backpressure, never drop-oldest (Q3) ---
  {
    FakeClock clock;
    FakeFetcher fetcher;
    DemFetchWorker worker(fetcher, clock);

    // Phase 1: fill the completion queue to its pinned capacity.
    std::vector<RawTileKey> first_batch;
    for (int i = 0; i < 64; ++i) first_batch.push_back(tile_key(12, i, 0));
    for (const RawTileKey& key : first_batch) {
      CHECK(worker.enqueue(key) == DemEnqueueResult::Accepted);
    }
    worker.pump_all();
    CHECK(worker.completion_depth() == 64);
    CHECK(fetcher.calls() == 64);
    CHECK(worker.backpressure_stalls() == 0);

    // Phase 2: with the completion queue full, further requests STALL
    // the pump (backpressure); the stall is counted once, the
    // completion queue never exceeds capacity, and the requests wait
    // (never dropped).
    std::vector<RawTileKey> second_batch;
    for (int i = 0; i < 5; ++i) second_batch.push_back(tile_key(12, 100 + i, 0));
    for (const RawTileKey& key : second_batch) {
      CHECK(worker.enqueue(key) == DemEnqueueResult::Accepted);
    }
    worker.pump_all();
    CHECK(worker.backpressure_stalls() == 1);
    CHECK(worker.completion_depth() == 64);  // capacity held
    CHECK(worker.queue_depth() == 5);        // requests wait, not dropped

    // Phase 3: the consumer drains 10; the next pump resumes.
    FetchCompletion completion;
    for (int i = 0; i < 10; ++i) CHECK(worker.take_completion(completion));
    worker.pump_all();
    CHECK(worker.completion_depth() == 59);
    CHECK(worker.queue_depth() == 0);
    CHECK(worker.backpressure_stalls() == 1);  // no new stall episode

    // Never drop-oldest: every produced completion is observed.
    // Phase 3 drained completions 0..9 (first batch keys 0..9); the
    // remaining queue holds batch-1 keys 10..63 followed by the five
    // batch-2 keys, in production order.
    std::vector<RawTileKey> drained;
    while (worker.take_completion(completion)) drained.push_back(completion.key);
    CHECK(drained.size() == 59);
    const std::size_t total_produced = 64 + 5;
    CHECK(drained.size() + 10 == total_produced);  // 10 + 59 observed
    // FIFO order preserved across the whole run (single producer).
    std::vector<RawTileKey> expected = first_batch;
    expected.insert(expected.end(), second_batch.begin(), second_batch.end());
    for (std::size_t i = 0; i < drained.size(); ++i) {
      const std::size_t expected_index = (i < 54) ? (10 + i) : (64 + (i - 54));
      CHECK(drained[i] == expected[expected_index]);
    }
  }

  // --- 45 s per-tile failure cooldown (Q3), deterministic clock ---
  {
    FakeClock clock;
    clock.set(0);
    FakeFetcher fetcher;
    const RawTileKey failing = tile_key(13, 7, 7);
    const RawTileKey other = tile_key(13, 8, 7);
    fetcher.fail_key(failing);
    DemFetchWorker worker(fetcher, clock);

    CHECK(worker.enqueue(failing) == DemEnqueueResult::Accepted);
    worker.pump_all();
    CHECK(worker.failure_count() == 1);
    CHECK(worker.completion_depth() == 0);

    // Within the 45 s window the tile is rejected (counted).
    CHECK(worker.enqueue(failing) == DemEnqueueResult::RejectedCooldownActive);
    clock.set(44999);
    CHECK(worker.enqueue(failing) == DemEnqueueResult::RejectedCooldownActive);
    CHECK(worker.cooldown_rejects() == 2);

    // Boundary: at failed_at + 45000 ms the tile may be enqueued.
    clock.set(45000);
    CHECK(worker.enqueue(failing) == DemEnqueueResult::Accepted);
    CHECK(worker.cooldown_rejects() == 2);

    // Per-tile: an unaffected tile enqueues at any time.
    CHECK(worker.enqueue(other) == DemEnqueueResult::Accepted);
    worker.pump_all();
    CHECK(worker.completion_depth() == 1);  // only `other` completed
    CHECK(worker.failure_count() == 2);     // `failing` failed again at 45000

    // The second failure resets the cooldown window.
    clock.set(89999);
    CHECK(worker.enqueue(failing) == DemEnqueueResult::RejectedCooldownActive);
    clock.set(90000);
    CHECK(worker.enqueue(failing) == DemEnqueueResult::Accepted);
  }

  // --- INV-15 bench-inertness + single-worker invariant (Q3/section
  // 5): the bench/headless path NEVER starts the worker; an unstarted
  // worker is inert no matter what is enqueued. ---
  {
    FakeClock clock;
    FakeFetcher fetcher;
    DemFetchWorker worker(fetcher, clock);

    // Bench path: enqueue without start is inert.
    const RawTileKey k1 = tile_key(13, 1, 0);
    const RawTileKey k2 = tile_key(13, 2, 0);
    const RawTileKey k3 = tile_key(13, 3, 0);
    CHECK(worker.enqueue(k1) == DemEnqueueResult::Accepted);
    CHECK(worker.enqueue(k2) == DemEnqueueResult::Accepted);
    CHECK(worker.enqueue(k3) == DemEnqueueResult::Accepted);
    CHECK(!worker.is_running());
    CHECK(worker.thread_count() == 0);  // zero threads until explicit start
    CHECK(fetcher.calls() == 0);        // zero fetch activity
    CHECK(worker.completion_depth() == 0);

    // Single worker: one start; a second start is refused while the
    // ONE worker runs (Q3: ONE background fetch worker).
    CHECK(worker.start());
    CHECK(!worker.start());
    CHECK(worker.is_running());
    CHECK(worker.thread_count() == 1);

    // Bounded quiescence: deterministic fake, every accepted request
    // terminates; bounded polling yields an identical final state.
    bool quiescent = false;
    for (int i = 0; i < kQuiescencePolls && !quiescent; ++i) {
      if (worker.completion_depth() == 3) {
        quiescent = true;
      } else {
        std::this_thread::yield();
      }
    }
    CHECK(quiescent);
    CHECK(fetcher.calls() == 3);

    // stop() joins the ONE worker thread before returning.
    worker.stop();
    CHECK(!worker.is_running());
    CHECK(worker.thread_count() == 0);  // joined, no leaked thread

    // Drain: FIFO == enqueue order; payloads carried through.
    FetchCompletion completion;
    std::vector<RawTileKey> drained;
    while (worker.take_completion(completion)) drained.push_back(completion.key);
    CHECK(drained.size() == 3);
    if (drained.size() == 3) {
      CHECK(drained[0] == k1);
      CHECK(drained[1] == k2);
      CHECK(drained[2] == k3);
    }
    CHECK(fetcher.order().size() == 3);
    if (fetcher.order().size() == 3) {
      CHECK(fetcher.order()[0] == k1);
      CHECK(fetcher.order()[1] == k2);
      CHECK(fetcher.order()[2] == k3);
    }

    // Restart after stop: the same single-worker seam, a fresh thread
    // (still at most one).
    CHECK(worker.start());
    CHECK(worker.thread_count() == 1);
    worker.stop();
    CHECK(worker.thread_count() == 0);
  }

  // --- threaded determinism: 50 distinct keys complete exactly once
  // each, in request order (single worker, bounded quiescence) ---
  {
    FakeClock clock;
    FakeFetcher fetcher;
    DemFetchWorker worker(fetcher, clock);
    std::vector<RawTileKey> keys;
    for (int i = 0; i < 50; ++i) keys.push_back(tile_key(11, i, 0));
    for (const RawTileKey& key : keys) {
      CHECK(worker.enqueue(key) == DemEnqueueResult::Accepted);
    }
    CHECK(worker.start());
    bool quiescent = false;
    for (int i = 0; i < kQuiescencePolls && !quiescent; ++i) {
      if (worker.completion_depth() == 50) {
        quiescent = true;
      } else {
        std::this_thread::yield();
      }
    }
    worker.stop();  // joined
    CHECK(quiescent);
    CHECK(fetcher.calls() == 50);
    CHECK(fetcher.order() == keys);  // request order preserved exactly
    FetchCompletion completion;
    std::vector<RawTileKey> drained;
    while (worker.take_completion(completion)) drained.push_back(completion.key);
    CHECK(drained == keys);
  }
}

// ---------------------------------------------------------------------------
// Suite: dem_fetch.parent_backfill
// ---------------------------------------------------------------------------

static void suite_parent_backfill(const TestArgs& args) {
  g_suite = "dem_fetch.parent_backfill";
  (void)args;

  // --- pinned C3 bound (never re-derived) ---
  CHECK(kParentBackfillMinZoom == 8);

  // --- chain math: activating z13 (100, 200) with an empty resident
  // set requests the covering chain z-1 .. 8, finest parent first ---
  std::set<RawTileKey> resident;
  std::vector<RawTileKey> keys;
  CHECK(parent_backfill_keys(13, 100, 200, resident, keys));
  CHECK(keys.size() == 5);
  if (keys.size() == 5) {
    CHECK(keys[0] == tile_key(12, 50, 100));  // 100>>1, 200>>1
    CHECK(keys[1] == tile_key(11, 25, 50));   // >>2
    CHECK(keys[2] == tile_key(10, 12, 25));   // >>3
    CHECK(keys[3] == tile_key(9, 6, 12));     // >>4
    CHECK(keys[4] == tile_key(8, 3, 6));      // >>5, the z-1..8 bound
  }

  // --- bound behavior: z=9 yields only z8; z=8 and z=1 yield none ---
  CHECK(parent_backfill_keys(9, 100, 200, resident, keys));
  CHECK(keys.size() == 1);
  if (keys.size() == 1) CHECK(keys[0] == tile_key(8, 50, 100));
  CHECK(parent_backfill_keys(8, 3, 6, resident, keys));
  CHECK(keys.empty());
  CHECK(parent_backfill_keys(1, 0, 0, resident, keys));
  CHECK(keys.empty());

  // --- validation: zoom domain and extent, negative coordinates ---
  CHECK(!parent_backfill_keys(0, 0, 0, resident, keys));
  CHECK(!parent_backfill_keys(31, 0, 0, resident, keys));
  CHECK(!parent_backfill_keys(13, 8192, 0, resident, keys));
  CHECK(!parent_backfill_keys(13, 0, 8192, resident, keys));
  CHECK(!parent_backfill_keys(13, -1, 0, resident, keys));

  // --- dedup against the resident set (C3) ---
  resident.insert(tile_key(12, 50, 100));
  CHECK(parent_backfill_keys(13, 100, 200, resident, keys));
  CHECK(keys.size() == 4);  // the resident z12 parent is skipped
  if (keys.size() == 4) {
    CHECK(keys[0] == tile_key(11, 25, 50));
    CHECK(keys[3] == tile_key(8, 3, 6));
  }
  for (const RawTileKey& parent :
       {tile_key(11, 25, 50), tile_key(10, 12, 25), tile_key(9, 6, 12),
        tile_key(8, 3, 6)}) {
    resident.insert(parent);
  }
  CHECK(parent_backfill_keys(13, 100, 200, resident, keys));
  CHECK(keys.empty());  // fully deduped: empty chain

  // --- cross-activation dedup: a neighbouring tile at the same zoom
  // shares the whole parent chain (101 >> k == 100 >> k, k = 1..5) ---
  std::set<RawTileKey> resident_two;
  std::vector<RawTileKey> chain_a;
  CHECK(parent_backfill_keys(13, 100, 200, resident_two, chain_a));
  CHECK(chain_a.size() == 5);
  for (const RawTileKey& parent : chain_a) resident_two.insert(parent);
  std::vector<RawTileKey> chain_b;
  CHECK(parent_backfill_keys(13, 101, 200, resident_two, chain_b));
  CHECK(chain_b.empty());  // per activated column, deduped

  // --- worker integration: a failed parent is a counted failure with
  // NO completion (never synthesized); the uncovered region surfaces
  // through coverage bits (INV-07 cross-check) ---
  {
    FakeClock clock;
    FakeFetcher fetcher;
    const RawTileKey activated = tile_key(13, 100, 200);
    const RawTileKey bad_parent = tile_key(8, 3, 6);
    fetcher.fail_key(bad_parent);
    DemFetchWorker worker(fetcher, clock);

    CHECK(worker.enqueue(activated) == DemEnqueueResult::Accepted);
    std::set<RawTileKey> resident_three;
    std::vector<RawTileKey> chain;
    CHECK(parent_backfill_keys(13, 100, 200, resident_three, chain));
    CHECK(chain.size() == 5);
    for (const RawTileKey& parent : chain) {
      CHECK(worker.enqueue(parent) == DemEnqueueResult::Accepted);
    }
    worker.pump_all();
    CHECK(worker.failure_count() == 1);
    CHECK(worker.completion_depth() == 5);  // activated + 4 good parents

    // No completion carries the failed parent key: uncovered results
    // are never synthesized (C3/INV-07).
    FetchCompletion completion;
    std::size_t drained = 0;
    bool saw_bad_parent = false;
    while (worker.take_completion(completion)) {
      ++drained;
      if (completion.key == bad_parent) saw_bad_parent = true;
    }
    CHECK(drained == 5);
    CHECK(!saw_bad_parent);

    // The uncovered parent region degrades through coverage bits:
    // a column that does not cover the region falls through to the
    // next source, and with nothing covering it becomes a counted
    // hole carrying the nodata sentinel - never fabricated ground.
    std::vector<double> hole_heights = {0.0};
    std::vector<std::uint8_t> hole_covered = {0};
    DemColumn parent_region;
    CHECK(make_dem_column(1, 1, hole_heights, hole_covered, parent_region).ok);
    std::vector<double> atlas_heights = {42.0};
    std::vector<std::uint8_t> atlas_covered = {1};
    DemColumn atlas;
    CHECK(make_dem_column(1, 1, atlas_heights, atlas_covered, atlas).ok);

    std::vector<DemNamedColumn> sources = {
        DemNamedColumn{"z8_x3_y6.png", DemSourceKind::RawSparse, 8,
                       std::make_shared<DemColumn>(std::move(parent_region))},
        DemNamedColumn{"atlas_base", DemSourceKind::BaseAtlas, 0,
                       std::make_shared<DemColumn>(std::move(atlas))},
    };
    DemResolvedColumn resolved;
    DemLadderStats stats;
    CHECK(resolve_dem_ladder(sources, resolved, stats).ok);
    CHECK(stats.total_samples == 1);
    CHECK(stats.covered_samples == 1);  // fell through to the atlas
    CHECK(stats.uncovered_samples == 0);
    CHECK(resolved.covered[0] == 1);
    CHECK(resolved.heights[0] == 42.0);
    CHECK(resolved.winners[0] == 1);

    // With the atlas also uncovered: a loud counted hole.
    std::vector<DemNamedColumn> uncovered = {
        DemNamedColumn{"z8_x3_y6.png", DemSourceKind::RawSparse, 8,
                       std::make_shared<DemColumn>(*sources[0].column)},
        DemNamedColumn{"atlas_base", DemSourceKind::BaseAtlas, 0,
                       std::make_shared<DemColumn>(*sources[1].column)},
    };
    DemColumn uncovered_atlas;
    std::vector<double> zero_heights = {0.0};
    std::vector<std::uint8_t> zero_covered = {0};
    CHECK(make_dem_column(1, 1, zero_heights, zero_covered, uncovered_atlas).ok);
    uncovered[1].column = std::make_shared<DemColumn>(std::move(uncovered_atlas));
    DemResolvedColumn resolved2;
    DemLadderStats stats2;
    CHECK(resolve_dem_ladder(uncovered, resolved2, stats2).ok);
    CHECK(stats2.uncovered_samples == 1);  // counted, never fabricated
    CHECK(resolved2.covered[0] == 0);
    CHECK(resolved2.heights[0] == kDemNodataSentinelM);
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
    {"dem_fetch.fake", suite_fake},
    {"dem_fetch.parent_backfill", suite_parent_backfill},
};

int main(int argc, char** argv) {
  TestArgs args;
  if (!parse_args(argc, argv, args)) {
    return 2;
  }
  if (args.repo_root.empty()) {
    std::printf("usage: test_dem_fetch [suite-name] --repo-root <path>\n");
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
                args.suite.empty() ? "test_dem_fetch" : args.suite.c_str(),
                g_checks, g_failures);
    return 1;
  }
  std::printf("%s: PASS (%d checks)\n",
              args.suite.empty() ? "test_dem_fetch" : args.suite.c_str(),
              g_checks);
  return 0;
}