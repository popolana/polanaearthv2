// test_atomic_io.cpp - self-checking tests for the atomic writer
// (Gate 02, INV-08).
//
// One binary, one registered suite (ctest name pinned in
// docs/PLAN.md Gate 02): atomic_io.torn. Run with the suite name
// argument, or with no argument, to run the suite. Exit code 0 on
// pass.
//
// Usage: test_atomic_io [--repo-root <path>]
//
// INV-08 proof: a concurrent reader loop and a replace loop run
// together; every SUCCESSFUL read yields a complete, checksum-valid
// file (never a partial); the target is intact on injected failure;
// bounded retries are exercised; all threads are joined before exit.
// This is the ONLY Gate 02 binary allowed to use std::thread (Gate 02
// rule 7). All files live in a scratch directory under the system
// temp path; data/ is never touched.
//
// Torn-detection format (test-local, named): u32 length, `length`
// payload bytes, u64 FNV-1a 64 checksum over the payload. A reader
// that observes a partial file fails length or checksum validation.
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "data_layer/atomic_file.hpp"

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
// Named design constants for this file.
// ---------------------------------------------------------------------------

// Number of alternating content replacements in the torn test.
static constexpr int kReplaceIterations = 200;
// Number of payload bytes per content variant.
static constexpr std::size_t kPayloadSize = 4096;

// Inter-read pause for the contention reader (design constant: 1 ms,
// like a frame-paced polling reader). Windows fact pinned by direct
// experiment 2026-12-31: MoveFileExW(REPLACE_EXISTING) against a
// target with any open handle fails with ERROR_ACCESS_DENIED (5)
// even when the reader handle allows FILE_SHARE_DELETE, so the
// writer's bounded retries only land between reader open/close
// cycles. A busy-loop reader holds the target open near-continuously
// and would exhaust any practical retry budget; the 1 ms pause keeps
// the reader's open-handle duty cycle near 5%, so each replace
// attempt succeeds with ~95% probability.
static constexpr int kReaderPauseMs = 1;

// Replace-retry budget for the contention phase only (design
// constant: 32 attempts; production callers keep the writer's
// default). With the duty cycle above, 32 consecutive failures have
// probability ~1e-41 per write - deterministic for any practical
// run. The bounded-retry mechanics themselves are proven by the
// injection cases below, not by this budget.
static constexpr int kContentionReplaceAttempts = 32;

// ---------------------------------------------------------------------------
// Test-local torn-detection content helpers.
// ---------------------------------------------------------------------------

static std::uint64_t fnv1a64(const std::vector<std::uint8_t>& bytes) {
  constexpr std::uint64_t kFnvOffsetBasis = 14695981039346656037ull;
  constexpr std::uint64_t kFnvPrime = 1099511628211ull;
  std::uint64_t hash = kFnvOffsetBasis;
  for (const std::uint8_t byte : bytes) {
    hash ^= byte;
    hash *= kFnvPrime;
  }
  return hash;
}

// Builds: u32 length | payload | u64 checksum.
static std::vector<std::uint8_t> build_content(std::uint8_t pattern) {
  std::vector<std::uint8_t> payload(kPayloadSize);
  for (std::size_t i = 0; i < kPayloadSize; ++i) {
    payload[i] = static_cast<std::uint8_t>(
        (pattern ^ static_cast<std::uint8_t>(i)) );
  }
  const std::uint64_t checksum = fnv1a64(payload);
  std::vector<std::uint8_t> out;
  out.reserve(4 + kPayloadSize + 8);
  for (int shift = 0; shift < 32; shift += 8) {
    out.push_back(static_cast<std::uint8_t>(
        (static_cast<std::uint32_t>(kPayloadSize) >> shift) & 0xFFu));
  }
  out.insert(out.end(), payload.begin(), payload.end());
  for (int shift = 0; shift < 64; shift += 8) {
    out.push_back(static_cast<std::uint8_t>((checksum >> shift) & 0xFFu));
  }
  return out;
}

// Returns true when `bytes` is a complete, checksum-valid file of
// either variant: u32 length == kPayloadSize, and the u64 trailing
// checksum equals FNV-1a 64 over the payload. A partial file can
// never satisfy both.
static bool content_valid(const std::vector<std::uint8_t>& bytes) {
  if (bytes.size() != 4 + kPayloadSize + 8) {
    return false;
  }
  std::uint32_t length = 0;
  for (int shift = 0; shift < 32; shift += 8) {
    length |= static_cast<std::uint32_t>(bytes[shift / 8]) << shift;
  }
  if (length != kPayloadSize) {
    return false;
  }
  const std::vector<std::uint8_t> payload(
      bytes.begin() + 4, bytes.begin() + 4 + kPayloadSize);
  std::uint64_t stored = 0;
  for (int shift = 0; shift < 64; shift += 8) {
    stored |= static_cast<std::uint64_t>(bytes[4 + kPayloadSize + shift / 8])
              << shift;
  }
  return fnv1a64(payload) == stored;
}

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
                 "polanaearth_v2_gate02_test_atomic_io";
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(dir, ec);
  return dir;
}

static std::vector<std::uint8_t> read_whole_file(const std::string& path) {
  std::ifstream file(path, std::ios::in | std::ios::binary);
  if (!file.is_open()) {
    return {};
  }
  return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(file)),
                                   std::istreambuf_iterator<char>());
}

static bool write_file_bytes(const std::string& path,
                             const std::vector<std::uint8_t>& bytes) {
  std::ofstream file(path, std::ios::out | std::ios::binary |
                              std::ios::trunc);
  if (!file.is_open()) {
    return false;
  }
  file.write(reinterpret_cast<const char*>(bytes.data()),
             static_cast<std::streamsize>(bytes.size()));
  file.close();
  return file.good();
}

// ---------------------------------------------------------------------------
// Suite: atomic_io.torn
// ---------------------------------------------------------------------------

static void suite_torn(const TestArgs& args) {
  g_suite = "atomic_io.torn";
  (void)args;

  const fs::path scratch = make_scratch_dir();
  const std::string target = (scratch / "torn_target.bin").string();

  const std::vector<std::uint8_t> content_a = build_content(0xA1);
  const std::vector<std::uint8_t> content_b = build_content(0xB2);

  // Seed the target so readers always have a file to open.
  CHECK(write_file_bytes(target, content_a));

  // --- concurrent reader + replace (INV-08 core proof) ---
  std::atomic<bool> done{false};
  std::atomic<long long> verified_reads{0};
  std::atomic<long long> torn_reads{0};
  std::atomic<long long> write_failures{0};
  std::atomic<long long> open_failures{0};

  std::thread reader([&]() {
    while (!done.load(std::memory_order_relaxed)) {
      const std::vector<std::uint8_t> bytes = read_whole_file(target);
      if (bytes.empty()) {
        ++open_failures;
      } else if (content_valid(bytes)) {
        // A completed read must be checksum-valid; a partial file
        // can never satisfy length + checksum (INV-08).
        ++verified_reads;
      } else {
        ++torn_reads;
      }
      // Frame-paced pause (kReaderPauseMs): keeps the open-handle
      // duty cycle low so the writer's bounded retries land between
      // reader open/close cycles. Without it, a busy-loop reader
      // holds the target open near-continuously and exhausts the
      // replace retry budget: Windows fact re-verified 2026-12-31
      // by direct experiment - MoveFileExW(REPLACE_EXISTING) fails
      // with ERROR_ACCESS_DENIED(5) while ANY handle to the target
      // is open, even one allowing FILE_SHARE_DELETE.
      std::this_thread::sleep_for(std::chrono::milliseconds(kReaderPauseMs));
    }
  });

  std::thread replacer([&]() {
    // Contention-phase budget: kContentionReplaceAttempts, not the
    // writer's production default (see the constant's comment).
    AtomicWriteOptions options;
    options.max_replace_attempts = kContentionReplaceAttempts;
    for (int i = 0; i < kReplaceIterations; ++i) {
      const std::vector<std::uint8_t>& content =
          (i % 2 == 0) ? content_b : content_a;
      const AtomicWriteResult result =
          atomic_write_bytes(target, content.data(), content.size(),
                             options);
      if (!result.ok) {
        // A failed atomic write never corrupts the target (INV-08),
        // but under the duty-cycle design above it must not happen:
        // count it as a test failure and stop the loop.
        ++write_failures;
        break;
      }
    }
    done.store(true, std::memory_order_relaxed);
  });

  reader.join();
  replacer.join();

  CHECK(torn_reads.load() == 0);
  CHECK(write_failures.load() == 0);
  CHECK(verified_reads.load() >= 1);
  std::printf("[atomic_io.torn] verified concurrent reads: %lld; "
              "torn reads: %lld; write failures: %lld; "
              "open failures: %lld\n",
              verified_reads.load(), torn_reads.load(),
              write_failures.load(), open_failures.load());

  // Final target is intact and equals one of the two variants.
  const std::vector<std::uint8_t> final_bytes = read_whole_file(target);
  CHECK(final_bytes == content_a || final_bytes == content_b);

  // --- injected failure: target intact, no tmp left behind ---
  {
    AtomicWriteOptions options;
    options.inject_fail_after_tmp = true;
    const AtomicWriteResult result =
        atomic_write_bytes(target, content_b.data(), content_b.size(),
                           options);
    CHECK(!result.ok);
    CHECK(result.error == AtomicWriteError::ReplaceFailed);
    const std::vector<std::uint8_t> after = read_whole_file(target);
    CHECK(after == content_a || after == content_b);  // unchanged
    std::error_code ec;
    CHECK(!fs::exists(fs::path(target + ".tmp"), ec));
  }

  // --- bounded retries exercised: transient failures then success ---
  {
    AtomicWriteOptions options;
    options.max_replace_attempts = 5;
    options.inject_replace_failures = 2;
    const AtomicWriteResult result =
        atomic_write_bytes(target, content_b.data(), content_b.size(),
                           options);
    CHECK(result.ok);
    CHECK(result.attempts_used == 3);
    const std::vector<std::uint8_t> after = read_whole_file(target);
    CHECK(after == content_b);
  }

  // --- retry budget exhausted: ReplaceFailed, target intact ---
  {
    AtomicWriteOptions options;
    options.max_replace_attempts = 3;
    options.inject_replace_failures = 10;
    const AtomicWriteResult result =
        atomic_write_bytes(target, content_a.data(), content_a.size(),
                           options);
    CHECK(!result.ok);
    CHECK(result.error == AtomicWriteError::ReplaceFailed);
    const std::vector<std::uint8_t> after = read_whole_file(target);
    CHECK(after == content_b);  // unchanged
    std::error_code ec;
    CHECK(!fs::exists(fs::path(target + ".tmp"), ec));
  }

  std::error_code ec;
  fs::remove_all(scratch, ec);
}

// ---------------------------------------------------------------------------

int main(int argc, char** argv) {
  TestArgs args;
  if (!parse_args(argc, argv, args)) {
    return 2;
  }
  if (args.repo_root.empty()) {
    std::printf("usage: test_atomic_io [--repo-root <path>]\n");
    return 2;
  }

  if (args.suite.empty() || args.suite == "atomic_io.torn") {
    suite_torn(args);
  } else {
    std::printf("unknown suite: %s\n", args.suite.c_str());
    return 2;
  }

  if (g_failures > 0) {
    std::printf("%s: FAILED (%d checks, %d failures)\n",
                args.suite.empty() ? "test_atomic_io" : args.suite.c_str(),
                g_checks, g_failures);
    return 1;
  }
  std::printf("%s: PASS (%d checks)\n",
              args.suite.empty() ? "test_atomic_io" : args.suite.c_str(),
              g_checks);
  return 0;
}