// cache_caps.hpp - disk cap + deterministic eviction-order primitives
// (Gate 02, namespace polanaearth::data).
//
// Per ARCHITECTURE.md C3 and INV-09:
// - Hard cap 2048 PNGs for the raw terrarium set (kRawTerrariumDiskCapFiles).
// - LRU order comes from an explicit sidecar-style access index with a
//   monotonic sequence counter - deterministic, NEVER file mtime.
// - Documented deterministic tie-break for equal-age entries:
//   ascending lexicographic on-disk name (z{z}_x{x}_y{y}.png form).
// - Protected classes (never evicted): zoom <= kProtectedZoomMax (5)
//   and tiles inside the active streaming window (the live window is
//   supplied by the caller; Gate 11 wires it).
// - File-only disk-scan comparison helper (INV-18): directory entries
//   are NEVER counted as files.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace polanaearth::data {

// C3 hard cap for data/raw/terrarium: 2048 PNG files.
inline constexpr std::size_t kRawTerrariumDiskCapFiles = 2048;

// C3 protected class: tiles at zoom <= this are never evicted.
inline constexpr std::uint32_t kProtectedZoomMax = 5;

// One raw terrarium tile key (Web Mercator z/x/y, DATA_FORMATS.md
// section 4 naming).
struct RawTileKey {
  std::uint32_t zoom = 0;
  std::int32_t x = 0;
  std::int32_t y = 0;
};

// Strict on-disk name: z{z}_x{x}_y{y}.png (decimal integers).
[[nodiscard]] std::string raw_tile_key_to_name(const RawTileKey& key);

[[nodiscard]] constexpr bool operator==(const RawTileKey a,
                                         const RawTileKey b) noexcept {
  return a.zoom == b.zoom && a.x == b.x && a.y == b.y;
}

// Total order on keys (zoom, then x, then y); used only as a stable
// container order, the eviction tie-break is the NAME string.
[[nodiscard]] constexpr bool operator<(const RawTileKey a,
                                        const RawTileKey b) noexcept {
  if (a.zoom != b.zoom) return a.zoom < b.zoom;
  if (a.x != b.x) return a.x < b.x;
  return a.y < b.y;
}

// Sidecar-style access index: records accesses as monotonic sequence
// numbers. Deterministic by construction (no clocks, no mtimes).
class AccessIndex {
 public:
  // Records an access to key and returns its new sequence number.
  // Sequences start at 1 and increase by exactly 1 per recorded
  // access, in call order.
  std::uint64_t record_access(const RawTileKey& key);

  // Last recorded sequence for key, or 0 when never accessed.
  [[nodiscard]] std::uint64_t sequence_of(const RawTileKey& key) const;

 private:
  std::uint64_t next_sequence_ = 1;
  std::vector<std::pair<RawTileKey, std::uint64_t>> records_;
};

// Resident record: a tile plus its access sequence.
struct AccessRecord {
  RawTileKey key;
  std::uint64_t access_sequence = 0;
};

// Eviction policy inputs.
struct EvictionPolicy {
  // Cap on TOTAL resident files (protected entries count toward the
  // cap but are never evicted).
  std::size_t cap_files = kRawTerrariumDiskCapFiles;
  // Protected zoom bound (C3).
  std::uint32_t protected_zoom_max = kProtectedZoomMax;
  // Active streaming window tiles (C3 protected class; empty until
  // Gate 11 wires the live window).
  std::vector<RawTileKey> active_window;
};

// True when key belongs to a protected class and must never be
// evicted (zoom <= protected_zoom_max, or inside active_window).
[[nodiscard]] bool is_protected_tile(const RawTileKey& key,
                                     const EvictionPolicy& policy);

// Deterministic eviction order for the unprotected resident set:
// ascending access_sequence, ties broken by ascending lexicographic
// on-disk name (the documented tie-break). Protected tiles never
// appear in the result. The result is a pure function of the inputs:
// repeated calls with equal inputs yield equal orders (INV-09).
[[nodiscard]] std::vector<RawTileKey> compute_eviction_order(
    const std::vector<AccessRecord>& resident, const EvictionPolicy& policy);

// INV-18 file-only recursive scan: counts regular files under dir.
// Directory entries are NEVER counted (a recursive count that
// includes directories overstates the figure). Reparse points are
// not followed. Returns false on directory-open failure; out_count
// is 0 on failure.
[[nodiscard]] bool count_files_only(const std::string& dir,
                                    std::size_t& out_count);

// Compares a file-only disk scan against a cap: fills out_count with
// the file-only count and reports whether count <= cap. Returns false
// on scan failure. This is the cap-comparison helper (INV-09/INV-18).
[[nodiscard]] bool within_disk_cap(const std::string& dir,
                                   std::size_t cap, std::size_t& out_count);

}  // namespace polanaearth::data