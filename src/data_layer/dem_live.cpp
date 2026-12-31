// dem_live.cpp - live tile set seam implementation (Gate 03). Pure;
// see dem_live.hpp for the pinned contracts (C3 level 1, inherited
// 128-tile cap, Terrarium decode formula).
#include "data_layer/dem_live.hpp"

#include <algorithm>
#include <numeric>
#include <utility>

namespace polanaearth::data {

namespace {

// True when (x, y) lies inside the Web Mercator extent [0, 2^zoom).
// zoom is pre-validated into [1, kDemWireZoomMax], so the shift is
// computed in int64 (no overflow).
[[nodiscard]] bool inside_extent(std::uint32_t zoom, std::int32_t x,
                                 std::int32_t y) {
  if (x < 0 || y < 0) {
    return false;
  }
  const std::int64_t extent = std::int64_t{1} << zoom;
  return std::int64_t{x} < extent && std::int64_t{y} < extent;
}

}  // namespace

DemLiveStatus DemLiveSet::add_tile(std::uint32_t zoom, std::int32_t x,
                                   std::int32_t y,
                                   std::shared_ptr<const DemColumn> column) {
  DemLiveStatus status;
  if (zoom < 1 || zoom > kDemWireZoomMax || !inside_extent(zoom, x, y)) {
    status.error = DemLiveError::InvalidZoom;
    ++rejected_;
    return status;
  }
  if (!column) {
    status.error = DemLiveError::NullColumn;
    ++rejected_;
    return status;
  }
  if (column->width == 0 || column->height == 0) {
    status.error = DemLiveError::InvalidGeometry;
    ++rejected_;
    return status;
  }

  const RawTileKey key{zoom, x, y};
  const std::size_t index = find_index(key);
  if (index != static_cast<std::size_t>(-1)) {
    // Same-key replacement is loud (counted), never silent.
    entries_[index].column = std::move(column);
    ++replacements_;
    status.ok = true;
    return status;
  }
  if (entries_.size() >= kLiveTileSetMaxTiles) {
    // Inherited cap (DATA_FORMATS.md section 4): reject loudly; the
    // eviction wiring is Gate 11, never a silent drop.
    status.error = DemLiveError::CapExceeded;
    ++rejected_;
    return status;
  }
  entries_.push_back(Entry{key, std::move(column)});
  status.ok = true;
  return status;
}

const DemColumn* DemLiveSet::get_tile(std::uint32_t zoom, std::int32_t x,
                                      std::int32_t y) const {
  const RawTileKey key{zoom, x, y};
  const std::size_t index = find_index(key);
  if (index == static_cast<std::size_t>(-1)) {
    return nullptr;
  }
  return entries_[index].column.get();
}

std::vector<DemNamedColumn> DemLiveSet::ordered_columns() const {
  // Ladder consultation order: highest covering zoom wins
  // (z-descending), ties broken by ascending (x, y).
  std::vector<std::size_t> order(entries_.size());
  std::iota(order.begin(), order.end(), std::size_t{0});
  std::stable_sort(order.begin(), order.end(), [this](std::size_t lhs,
                                                      std::size_t rhs) {
    const RawTileKey& a = entries_[lhs].key;
    const RawTileKey& b = entries_[rhs].key;
    if (a.zoom != b.zoom) return a.zoom > b.zoom;
    if (a.x != b.x) return a.x < b.x;
    return a.y < b.y;
  });

  std::vector<DemNamedColumn> sources;
  sources.reserve(entries_.size());
  for (const std::size_t index : order) {
    const Entry& entry = entries_[index];
    DemNamedColumn source;
    // Identity label only: "live/z{z}_x{x}_y{y}". The ".png" suffix
    // is the raw-cache on-disk name form (DATA_FORMATS.md section 4,
    // dem_sparse's domain) and is NOT part of the live label.
    source.name = "live/z" + std::to_string(entry.key.zoom) + "_x" +
                  std::to_string(entry.key.x) + "_y" +
                  std::to_string(entry.key.y);
    source.kind = DemSourceKind::Live;
    source.zoom = entry.key.zoom;
    source.column = entry.column;
    sources.push_back(std::move(source));
  }
  return sources;
}

std::size_t DemLiveSet::find_index(const RawTileKey& key) const {
  for (std::size_t i = 0; i < entries_.size(); ++i) {
    if (entries_[i].key == key) {
      return i;
    }
  }
  return static_cast<std::size_t>(-1);
}

}  // namespace polanaearth::data