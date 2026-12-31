// test_cache_caps.cpp - self-checking tests for the cache cap +
// deterministic eviction-order primitives (Gate 02, INV-09).
//
// One binary, one registered suite (ctest name pinned in
// docs/PLAN.md Gate 02): cache_caps.order. Run with the suite name
// argument, or with no argument, to run the suite. Exit code 0 on
// pass. No threads.
//
// Usage: test_cache_caps [--repo-root <path>]
//
// Covers: the named 2048 cap constant (C3), deterministic and
// reproducible eviction order at the cap boundary, the documented
// equal-age tie-break (ascending lexicographic on-disk name),
// protected classes surviving eviction (zoom <= 5 and active-window
// tiles), and the file-only disk-scan comparison helper (INV-18:
// directory entries are never counted). All files live in a scratch
// directory under the system temp path.
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "data_layer/cache_caps.hpp"

using namespace polanaearth::data;

namespace fs = std::filesystem;

// ---------------------------------------------------------------------------
// Tiny check framework (same pattern as tests/test_core_geo.cpp)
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

static fs::path make_scratch_dir() {
  fs::path dir = fs::temp_directory_path() /
                 "polanaearth_v2_gate02_test_cache_caps";
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(dir, ec);
  return dir;
}

static bool touch_file(const fs::path& path) {
  std::ofstream file(path, std::ios::out | std::ios::binary);
  if (!file.is_open()) {
    return false;
  }
  file.put('x');
  file.close();
  return file.good();
}

static RawTileKey make_key(std::uint32_t zoom, std::int32_t x,
                           std::int32_t y) {
  return RawTileKey{zoom, x, y};
}

// ---------------------------------------------------------------------------
// Suite: cache_caps.order
// ---------------------------------------------------------------------------

static void suite_order(const TestArgs& args) {
  g_suite = "cache_caps.order";
  (void)args;

  // --- named cap constant (C3) ---
  CHECK(kRawTerrariumDiskCapFiles == 2048);
  CHECK(kProtectedZoomMax == 5);

  // --- strict on-disk name form ---
  CHECK(raw_tile_key_to_name(make_key(13, 4095, 2730)) ==
        "z13_x4095_y2730.png");

  // --- deterministic, reproducible eviction order ---
  // AccessIndex assigns monotonic sequences in call order; the
  // eviction order must be a pure function of the records (no
  // clocks, no mtimes), so repeated computation over equal inputs
  // yields equal orders (INV-09).
  const std::vector<RawTileKey> access_order = {
      make_key(13, 100, 200), make_key(8, 10, 20),  make_key(13, 101, 200),
      make_key(9, 30, 40),   make_key(13, 102, 201), make_key(6, 5, 5),
  };
  AccessIndex index;
  for (const RawTileKey& key : access_order) {
    index.record_access(key);
  }
  CHECK(index.sequence_of(make_key(13, 100, 200)) == 1);
  CHECK(index.sequence_of(make_key(6, 5, 5)) == 6);
  CHECK(index.sequence_of(make_key(1, 1, 1)) == 0);  // never accessed

  std::vector<AccessRecord> resident;
  for (const RawTileKey& key : access_order) {
    resident.push_back(AccessRecord{key, index.sequence_of(key)});
  }

  EvictionPolicy policy;  // default cap 2048, protected zoom <= 5
  const std::vector<RawTileKey> order1 = compute_eviction_order(resident, policy);
  const std::vector<RawTileKey> order2 = compute_eviction_order(resident, policy);
  CHECK(order1 == order2);  // reproducible across repeated runs

  // Expected order (ascending sequence; no access in this set has
  // zoom <= 5, so every record is a candidate; zoom 6 is NOT
  // protected because the rule protects zoom <= 5 only):
  //   seq 1: z13_x100_y200
  //   seq 2: z8_x10_y20
  //   seq 3: z13_x101_y200
  //   seq 4: z9_x30_y40
  //   seq 5: z13_x102_y201
  //   seq 6: z6_x5_y5
  CHECK(order1.size() == 6);
  if (order1.size() == 6) {
    CHECK(order1[0] == make_key(13, 100, 200));
    CHECK(order1[1] == make_key(8, 10, 20));
    CHECK(order1[2] == make_key(13, 101, 200));
    CHECK(order1[3] == make_key(9, 30, 40));
    CHECK(order1[4] == make_key(13, 102, 201));
    CHECK(order1[5] == make_key(6, 5, 5));
  }

  // --- protected classes never evicted ---
  {
    std::vector<AccessRecord> prot;
    const RawTileKey zoom3 = make_key(3, 1, 1);    // zoom <= 5
    const RawTileKey zoom5 = make_key(5, 2, 2);    // zoom <= 5
    const RawTileKey window = make_key(13, 500, 600);  // active window
    const RawTileKey unprotected = make_key(13, 501, 600);
    prot.push_back(AccessRecord{zoom3, 1});
    prot.push_back(AccessRecord{zoom5, 2});
    prot.push_back(AccessRecord{window, 3});
    prot.push_back(AccessRecord{unprotected, 4});

    EvictionPolicy prot_policy;
    prot_policy.active_window = {window};
    const std::vector<RawTileKey> order =
        compute_eviction_order(prot, prot_policy);
    CHECK(order.size() == 1);
    if (order.size() == 1) {
      CHECK(order[0] == unprotected);
    }
    CHECK(is_protected_tile(zoom3, prot_policy));
    CHECK(is_protected_tile(zoom5, prot_policy));
    CHECK(is_protected_tile(window, prot_policy));
    CHECK(!is_protected_tile(unprotected, prot_policy));
  }

  // --- equal-age tie-break: ascending lexicographic on-disk name ---
  {
    // Two unprotected records sharing one access sequence (equal
    // age). Names: z13_x10_y0 vs z13_x2_y1; lexicographically
    // "z13_x10_y0.png" < "z13_x2_y1.png" ('1' < '2'), so the x10
    // entry evicts first even though its x index is larger.
    std::vector<AccessRecord> tied;
    const RawTileKey a = make_key(13, 2, 1);
    const RawTileKey b = make_key(13, 10, 0);
    tied.push_back(AccessRecord{a, 7});
    tied.push_back(AccessRecord{b, 7});
    const std::vector<RawTileKey> order = compute_eviction_order(tied, EvictionPolicy{});
    CHECK(order.size() == 2);
    if (order.size() == 2) {
      CHECK(order[0] == b);  // z13_x10_y0.png sorts first
      CHECK(order[1] == a);
    }
  }

  // --- cap-boundary scenario: evicting from the front of the order
  // brings the resident set back under the cap; the order is
  // identical across repeated runs. ---
  {
    const std::size_t cap = 100;
    std::vector<AccessRecord> big;
    for (std::uint32_t i = 0; i < 110; ++i) {
      big.push_back(AccessRecord{make_key(13, static_cast<std::int32_t>(i), 0),
                                 i + 1});
    }
    EvictionPolicy big_policy;
    big_policy.cap_files = cap;
    const std::vector<RawTileKey> order_a =
        compute_eviction_order(big, big_policy);
    const std::vector<AccessRecord> big_copy = big;
    const std::vector<RawTileKey> order_b =
        compute_eviction_order(big_copy, big_policy);
    CHECK(order_a == order_b);
    CHECK(order_a.size() == 110);  // all unprotected candidates
    if (order_a.size() == 110) {
      // Oldest first: with 110 resident and cap 100, evicting the
      // first 10 entries of the order brings the set back to the cap.
      CHECK(order_a.front() == make_key(13, 0, 0));
      const std::size_t evictions_needed = big.size() - cap;  // 10
      CHECK(order_a[evictions_needed - 1] == make_key(13, 9, 0));
    }
  }

  // --- INV-18: file-only scan; directory entries never counted ---
  {
    const fs::path scratch = make_scratch_dir();
    // 3 top-level files + 2 subdirectories holding 2 files each:
    // file-only recursive count = 5; a count that included the 2
    // directory entries would report 7.
    CHECK(touch_file(scratch / "a.png"));
    CHECK(touch_file(scratch / "b.png"));
    CHECK(touch_file(scratch / "c.png"));
    fs::create_directories(scratch / "sub1");
    fs::create_directories(scratch / "sub2");
    CHECK(touch_file(scratch / "sub1" / "d.png"));
    CHECK(touch_file(scratch / "sub2" / "e.png"));

    std::size_t count = 0;
    CHECK(count_files_only(scratch.string(), count));
    CHECK(count == 5);

    CHECK(within_disk_cap(scratch.string(), 5, count));
    CHECK(count == 5);
    CHECK(!within_disk_cap(scratch.string(), 4, count));

    std::error_code ec;
    fs::remove_all(scratch, ec);
  }

  // --- missing directory reports failure, count untouched ---
  {
    const fs::path scratch = make_scratch_dir();
    std::size_t count = 12345;
    CHECK(!count_files_only((scratch / "no_such_dir").string(), count));
    CHECK(count == 0);
    std::error_code ec;
    fs::remove_all(scratch, ec);
  }
}

// ---------------------------------------------------------------------------

int main(int argc, char** argv) {
  TestArgs args;
  if (!parse_args(argc, argv, args)) {
    return 2;
  }
  if (args.repo_root.empty()) {
    std::printf("usage: test_cache_caps [--repo-root <path>]\n");
    return 2;
  }

  if (args.suite.empty() || args.suite == "cache_caps.order") {
    suite_order(args);
  } else {
    std::printf("unknown suite: %s\n", args.suite.c_str());
    return 2;
  }

  if (g_failures > 0) {
    std::printf("%s: FAILED (%d checks, %d failures)\n",
                args.suite.empty() ? "test_cache_caps" : args.suite.c_str(),
                g_checks, g_failures);
    return 1;
  }
  std::printf("%s: PASS (%d checks)\n",
              args.suite.empty() ? "test_cache_caps" : args.suite.c_str(),
              g_checks);
  return 0;
}