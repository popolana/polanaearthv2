// atomic_file.cpp - atomic write implementation (Gate 02, INV-08).
// Single-step replace-exist via MoveFileExW; bounded retries; target
// intact on failure. Pure Win32 + standard library, no dependencies.
#include "data_layer/atomic_file.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <thread>
#include <vector>

#include <windows.h>

namespace polanaearth::data {
namespace {

namespace fs = std::filesystem;

// Retry backoff between failed replace attempts (design constant:
// 1 ms; the bound on total delay is max_replace_attempts * this).
constexpr int kReplaceRetryDelayMs = 1;

constexpr AtomicWriteResult result_ok(int attempts) noexcept {
  return AtomicWriteResult{true, AtomicWriteError::None, attempts};
}

constexpr AtomicWriteResult result_error(AtomicWriteError error,
                                         int attempts) noexcept {
  return AtomicWriteResult{false, error, attempts};
}

// Removes a leftover .tmp sibling; failure to remove is reported
// through the return value (the target is already safe at that
// point, but a leaked tmp must be surfaced, not ignored).
bool remove_tmp(const fs::path& tmp) noexcept {
  std::error_code ec;
  fs::remove(tmp, ec);
  return !ec;
}

}  // namespace

AtomicWriteResult atomic_write_bytes(const std::string& path,
                                     const void* data, std::size_t size,
                                     const AtomicWriteOptions& options) {
  const fs::path target(path);
  const fs::path tmp = target.string() + ".tmp";

  // Boundary check: a nonzero size with a null buffer is a caller
  // error, never a silently truncated write.
  if (size > 0 && data == nullptr) {
    return result_error(AtomicWriteError::IoError, 0);
  }

  // Step 1: write the .tmp sibling fully, then close it.
  {
    std::ofstream file(tmp, std::ios::out | std::ios::binary |
                              std::ios::trunc);
    if (!file.is_open()) {
      return result_error(AtomicWriteError::IoError, 0);
    }
    if (size > 0) {
      file.write(static_cast<const char*>(data),
                 static_cast<std::streamsize>(size));
    }
    file.flush();
    if (!file.good()) {
      file.close();
      remove_tmp(tmp);
      return result_error(AtomicWriteError::IoError, 0);
    }
    file.close();
    if (!file.good()) {
      remove_tmp(tmp);
      return result_error(AtomicWriteError::IoError, 0);
    }
  }

  // TEST-ONLY injection seam: abort before any replace; the target
  // is untouched and no tmp may remain.
  if (options.inject_fail_after_tmp) {
    remove_tmp(tmp);
    return result_error(AtomicWriteError::ReplaceFailed, 0);
  }

  // Step 2: single-step replace-exist with bounded retries.
  const int max_attempts =
      options.max_replace_attempts > 0 ? options.max_replace_attempts : 1;
  int transient_left = options.inject_replace_failures;
  for (int attempt = 1; attempt <= max_attempts; ++attempt) {
    if (transient_left > 0) {
      // TEST-ONLY injection: burn one attempt on a simulated
      // transient failure without touching the target.
      --transient_left;
      std::this_thread::sleep_for(std::chrono::milliseconds(
          kReplaceRetryDelayMs));
      continue;
    }
    const LPCWSTR from = tmp.c_str();
    const LPCWSTR to = target.c_str();
    if (MoveFileExW(from, to, MOVEFILE_REPLACE_EXISTING)) {
      return result_ok(attempt);
    }
    // Replace failed. If the budget is exhausted, clean up and
    // report; the original target is still intact (replace-exist is
    // single-step: either it happened or the target never moved).
    if (attempt == max_attempts) {
      remove_tmp(tmp);
      return result_error(AtomicWriteError::ReplaceFailed, attempt);
    }
    std::this_thread::sleep_for(
        std::chrono::milliseconds(kReplaceRetryDelayMs));
  }

  // Unreachable: the loop either returns or fails at the last
  // attempt. Guarded for /W4 control-flow cleanliness.
  remove_tmp(tmp);
  return result_error(AtomicWriteError::ReplaceFailed, max_attempts);
}

}  // namespace polanaearth::data