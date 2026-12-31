// cache_caps.cpp - cap + deterministic eviction primitives (Gate 02).
// ARCHITECTURE.md C3 / INV-09; file-only scan per INV-18.
#include "data_layer/cache_caps.hpp"

#include <algorithm>
#include <filesystem>

namespace polanaearth::data {
namespace {

namespace fs = std::filesystem;

}  // namespace

std::string raw_tile_key_to_name(const RawTileKey& key) {
  // Strict z{z}_x{x}_y{y}.png form (DATA_FORMATS.md section 4).
  return "z" + std::to_string(key.zoom) + "_x" + std::to_string(key.x) +
         "_y" + std::to_string(key.y) + ".png";
}

std::uint64_t AccessIndex::record_access(const RawTileKey& key) {
  for (auto& rec : records_) {
    if (rec.first == key) {
      rec.second = next_sequence_;
      return next_sequence_++;
    }
  }
  records_.emplace_back(key, next_sequence_);
  return next_sequence_++;
}

std::uint64_t AccessIndex::sequence_of(const RawTileKey& key) const {
  for (const auto& rec : records_) {
    if (rec.first == key) {
      return rec.second;
    }
  }
  return 0;
}

bool is_protected_tile(const RawTileKey& key,
                       const EvictionPolicy& policy) {
  if (key.zoom <= policy.protected_zoom_max) {
    return true;
  }
  const auto it =
      std::find(policy.active_window.begin(), policy.active_window.end(),
                key);
  return it != policy.active_window.end();
}

std::vector<RawTileKey> compute_eviction_order(
    const std::vector<AccessRecord>& resident, const EvictionPolicy& policy) {
  // Candidates: unprotected residents only. Sort by ascending
  // access_sequence; the documented tie-break for equal ages is the
  // ascending lexicographic on-disk name (never insertion order,
  // never mtime, so the order is reproducible across runs).
  std::vector<AccessRecord> candidates;
  candidates.reserve(resident.size());
  for (const AccessRecord& rec : resident) {
    if (!is_protected_tile(rec.key, policy)) {
      candidates.push_back(rec);
    }
  }
  std::stable_sort(candidates.begin(), candidates.end(),
                   [](const AccessRecord& a, const AccessRecord& b) {
                     if (a.access_sequence != b.access_sequence) {
                       return a.access_sequence < b.access_sequence;
                     }
                     return raw_tile_key_to_name(a.key) <
                            raw_tile_key_to_name(b.key);
                   });
  std::vector<RawTileKey> order;
  order.reserve(candidates.size());
  for (const AccessRecord& rec : candidates) {
    order.push_back(rec.key);
  }
  // Note: cap_files bounds HOW MANY entries may be evicted before
  // the cap is breached; the eviction ORDER itself is cap-
  // independent by design (callers evict from the front).
  return order;
}

bool count_files_only(const std::string& dir, std::size_t& out_count) {
  out_count = 0;
  std::error_code ec;
  fs::recursive_directory_iterator it(
      fs::path(dir), fs::directory_options::skip_permission_denied, ec);
  if (ec) {
    return false;
  }
  const fs::recursive_directory_iterator end;
  while (it != end) {
    std::error_code fec;
    const fs::file_type ft = it->symlink_status(fec).type();
    if (fec) {
      return false;
    }
    if (ft == fs::file_type::regular) {
      // Only regular files are counted (INV-18); directory entries
      // and symlinks/reparse points are never counted.
      ++out_count;
    } else if (ft != fs::file_type::directory) {
      // Symlinks and reparse points: do not follow, do not count.
      it.disable_recursion_pending();
    }
    it.increment(ec);
    if (ec) {
      return false;
    }
  }
  return true;
}

bool within_disk_cap(const std::string& dir, std::size_t cap,
                     std::size_t& out_count) {
  if (!count_files_only(dir, out_count)) {
    return false;
  }
  return out_count <= cap;
}

}  // namespace polanaearth::data