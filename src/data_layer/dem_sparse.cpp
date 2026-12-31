// dem_sparse.cpp - raw sparse set seam implementation (Gate 03).
// Pure; see dem_sparse.hpp for the pinned contracts (C3 level 2
// finest-first order, strict name form, inherited 512-tile cap,
// INV-07 counted holes).
#include "data_layer/dem_sparse.hpp"

#include <algorithm>
#include <numeric>
#include <utility>

namespace polanaearth::data {

namespace {

// Parses one decimal integer field starting at pos: at least one
// digit, no leading zeros (a lone "0" allowed), guarded against
// overflow. On success pos advances past the field.
bool parse_name_field(const std::string& s, std::size_t& pos,
                      std::uint64_t& out_value) {
  if (pos >= s.size()) {
    return false;
  }
  const std::size_t start = pos;
  std::uint64_t value = 0;
  while (pos < s.size() && s[pos] >= '0' && s[pos] <= '9') {
    value = value * 10ULL + static_cast<std::uint64_t>(s[pos] - '0');
    if (value > kRawNameParseValueGuard) {
      return false;
    }
    ++pos;
  }
  if (pos == start) {
    return false;  // empty field: no digits
  }
  if (s[start] == '0' && pos - start > 1) {
    return false;  // leading zeros are not the strict form
  }
  out_value = value;
  return true;
}

}  // namespace

DemSparseNameStatus parse_raw_tile_file_name(const std::string& file_name,
                                             RawTileKey& out_key) {
  DemSparseNameStatus status;

  // Strict full-string match: z{z}_x{x}_y{y}.png, exact lowercase
  // extension (DATA_FORMATS.md section 4).
  const std::string extension = ".png";
  if (file_name.size() <= extension.size() ||
      file_name.compare(file_name.size() - extension.size(), extension.size(),
                        extension) != 0) {
    status.error = DemSparseNameError::BadForm;
    return status;
  }
  const std::string body =
      file_name.substr(0, file_name.size() - extension.size());
  if (body.empty() || body[0] != 'z') {
    status.error = DemSparseNameError::BadForm;
    return status;
  }

  std::size_t pos = 1;  // skip 'z'
  std::uint64_t zoom = 0;
  std::uint64_t x = 0;
  std::uint64_t y = 0;
  if (!parse_name_field(body, pos, zoom)) {
    status.error = DemSparseNameError::BadForm;
    return status;
  }
  if (pos >= body.size() || body[pos] != '_') {
    status.error = DemSparseNameError::BadForm;
    return status;
  }
  ++pos;
  if (pos >= body.size() || body[pos] != 'x') {
    status.error = DemSparseNameError::BadForm;
    return status;
  }
  ++pos;
  if (!parse_name_field(body, pos, x)) {
    status.error = DemSparseNameError::BadForm;
    return status;
  }
  if (pos >= body.size() || body[pos] != '_') {
    status.error = DemSparseNameError::BadForm;
    return status;
  }
  ++pos;
  if (pos >= body.size() || body[pos] != 'y') {
    status.error = DemSparseNameError::BadForm;
    return status;
  }
  ++pos;
  if (!parse_name_field(body, pos, y)) {
    status.error = DemSparseNameError::BadForm;
    return status;
  }
  if (pos != body.size()) {
    status.error = DemSparseNameError::BadForm;  // trailing garbage
    return status;
  }

  // Range checks: zoom in [1, kDemWireZoomMax] (DATA_FORMATS.md
  // section 4 wire domain); x/y inside the extent [0, 2^zoom).
  // Parsed fields are non-negative by construction (digits only).
  if (zoom < 1 || zoom > kDemWireZoomMax) {
    status.error = DemSparseNameError::OutOfRange;
    return status;
  }
  const std::int64_t extent = std::int64_t{1} << zoom;
  if (static_cast<std::int64_t>(x) >= extent ||
      static_cast<std::int64_t>(y) >= extent) {
    status.error = DemSparseNameError::OutOfRange;
    return status;
  }

  out_key.zoom = static_cast<std::uint32_t>(zoom);
  out_key.x = static_cast<std::int32_t>(x);
  out_key.y = static_cast<std::int32_t>(y);
  status.ok = true;
  status.error = DemSparseNameError::None;
  return status;
}

DemSparseStatus DemSparseSet::add_tile(const std::string& file_name,
                                       std::shared_ptr<const DemColumn> column) {
  DemSparseStatus status;

  // Strict name form first: a wrong-form name is a counted hole
  // (non-fatal, never fabricated).
  RawTileKey key;
  const DemSparseNameStatus name_status =
      parse_raw_tile_file_name(file_name, key);
  if (name_status.has_error()) {
    status.error = DemSparseError::BadName;
    ++rejected_names_;
    return status;
  }

  // Corrupt tiles (null handle, zero dimensions) are counted holes;
  // they do not occupy a resident slot.
  if (!column) {
    status.error = DemSparseError::NullColumn;
    ++corrupt_tiles_;
    return status;
  }
  if (column->width == 0 || column->height == 0) {
    status.error = DemSparseError::InvalidGeometry;
    ++corrupt_tiles_;
    return status;
  }

  const std::size_t index = find_index(file_name);
  if (index != static_cast<std::size_t>(-1)) {
    // Same-name replacement is loud (counted), never silent.
    entries_[index].column = std::move(column);
    ++replacements_;
    status.ok = true;
    return status;
  }
  if (entries_.size() >= kRawSparseResidentTileCap) {
    // Inherited cap (DATA_FORMATS.md section 4): reject loudly; LRU
    // eviction wiring is Gate 11, never a silent drop.
    status.error = DemSparseError::CapExceeded;
    ++cap_rejects_;
    return status;
  }
  entries_.push_back(Entry{file_name, key, std::move(column)});
  status.ok = true;
  return status;
}

std::vector<std::size_t> DemSparseSet::finest_first_indices() const {
  // C3: meters-per-pixel order, z-descending; ties by ascending
  // (x, y) for determinism.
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
  return order;
}

std::vector<RawTileKey> DemSparseSet::finest_first_order() const {
  std::vector<RawTileKey> keys;
  keys.reserve(entries_.size());
  for (const std::size_t index : finest_first_indices()) {
    keys.push_back(entries_[index].key);
  }
  return keys;
}

std::vector<DemNamedColumn> DemSparseSet::to_ladder_sources() const {
  std::vector<DemNamedColumn> sources;
  sources.reserve(entries_.size());
  for (const std::size_t index : finest_first_indices()) {
    const Entry& entry = entries_[index];
    DemNamedColumn source;
    source.name = entry.file_name;
    source.kind = DemSourceKind::RawSparse;
    source.zoom = entry.key.zoom;
    source.column = entry.column;
    sources.push_back(std::move(source));
  }
  return sources;
}

bool DemSparseSet::has_name(const std::string& file_name) const {
  return find_index(file_name) != static_cast<std::size_t>(-1);
}

std::size_t DemSparseSet::find_index(const std::string& file_name) const {
  for (std::size_t i = 0; i < entries_.size(); ++i) {
    if (entries_[i].file_name == file_name) {
      return i;
    }
  }
  return static_cast<std::size_t>(-1);
}

}  // namespace polanaearth::data