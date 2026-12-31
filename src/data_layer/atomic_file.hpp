// atomic_file.hpp - the ONE atomic write path for v2 (Gate 02).
//
// Per docs/DATA_FORMATS.md section 6 and ARCHITECTURE.md INV-08:
// write a .tmp sibling, then a single-step replace-exist via
// MoveFileExW (MOVEFILE_REPLACE_EXISTING) with bounded retries.
// The target file is intact on failure; readers never see a partial
// file. Every v2 write path (v2 manifests, future caches, .plc1/.plb1
// writers) goes through this writer.
//
// The options struct carries two named TEST-ONLY injection seams used
// by tests/test_atomic_io.cpp (failure injection and bounded-retry
// exercise); production callers use the defaults.
#pragma once

#include <cstddef>
#include <string>

namespace polanaearth::data {

enum class AtomicWriteError : std::uint8_t {
  None = 0,
  IoError = 1,      // temp write or cleanup failed
  ReplaceFailed = 2,  // replace-exist did not succeed within retries
};

struct AtomicWriteOptions {
  // Bounded retry budget for the replace step (design constant:
  // 5 attempts covers transient sharing violations; named here so
  // the bound is explicit, not magic).
  int max_replace_attempts = 5;

  // TEST-ONLY injection: fail this many replace attempts with a
  // transient error before succeeding (0 = no injection).
  int inject_replace_failures = 0;

  // TEST-ONLY injection: abort after the .tmp write without ever
  // calling MoveFileExW (target stays intact; tmp is removed).
  bool inject_fail_after_tmp = false;
};

struct AtomicWriteResult {
  bool ok = false;
  AtomicWriteError error = AtomicWriteError::None;
  // Number of replace attempts actually made (0 when the tmp write
  // itself failed).
  int attempts_used = 0;
};

// Atomically writes `size` bytes at `path`. Returns false-level status
// via AtomicWriteResult; never throws. On any failure the pre-existing
// target file is left untouched and no .tmp sibling remains.
[[nodiscard]] AtomicWriteResult atomic_write_bytes(
    const std::string& path, const void* data, std::size_t size,
    const AtomicWriteOptions& options = AtomicWriteOptions{});

}  // namespace polanaearth::data