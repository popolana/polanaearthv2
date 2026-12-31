// dem_live.hpp - the live tile set seam (Gate 03, namespace
// polanaearth::data).
//
// C3 level 1: live Terrarium tiles. Highest covering zoom wins;
// per-tile nodata falls through to the next source; NEVER max()
// (ARCHITECTURE.md C3). This gate builds the SET/SNAPSHOT contract
// only: the set holds decoded Terrarium columns (row 0 = north per
// DATA_FORMATS.md section 4) as immutable shared handles and exposes
// them in highest-covering-zoom-first order. Gate 11 wires live
// fetch and the AGL zoom hysteresis table (Q3) - the hysteresis table
// is NOT here, and this module contains NO network code.
//
// Pure: no I/O, no threads, no GPU, no third-party dependency.
// Errors are bool + status/out-parameters; never thrown.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "data_layer/cache_caps.hpp"  // RawTileKey, raw_tile_key_to_name
#include "data_layer/dem_stack.hpp"   // DemColumn, DemNamedColumn

namespace polanaearth::data {

// v2 live tile set cap (DATA_FORMATS.md section 4, inherited design
// constant): max 128 resident live tiles (~32 MiB). Beyond the cap,
// add_tile is rejected LOUDLY (counted); eviction wiring is Gate 11
// (cache_caps primitives), never a silent drop.
inline constexpr std::size_t kLiveTileSetMaxTiles = 128;

// Terrarium RGB pixel decode (DATA_FORMATS.md section 4, pinned
// formula): elevation_m = R * 256 + G + B / 256 - 32768, with R and
// G integer meters and B the 1/256 m fraction. Range
// [-32768, +32767.996]; the nodata sentinel -32768.0 m is the
// encoding floor (DATA_FORMATS.md section 4) and never aliases a
// real sample. Pure math; PNG decoding itself is Gate 11.
[[nodiscard]] constexpr double terrarium_rgb_decode_m(std::uint8_t r,
                                                      std::uint8_t g,
                                                      std::uint8_t b) noexcept {
  return static_cast<double>(r) * 256.0 + static_cast<double>(g) +
         static_cast<double>(b) / 256.0 - 32768.0;
}

enum class DemLiveError : std::uint8_t {
  None = 0,
  InvalidZoom = 1,       // zoom outside [1, kDemWireZoomMax] or x/y outside extent
  NullColumn = 2,        // null tile handle
  InvalidGeometry = 3,   // zero-dimension column
  CapExceeded = 4,       // set at kLiveTileSetMaxTiles (loud, counted)
};

struct DemLiveStatus {
  bool ok = false;
  DemLiveError error = DemLiveError::None;

  [[nodiscard]] constexpr bool has_error() const noexcept { return !ok; }
};

// The live tile set: decoded Terrarium columns keyed by Web Mercator
// z/x/y, held as immutable shared handles (tiles shared, never
// copied). Same-key add replaces (counted loudly); rejects are
// counted, never silent.
class DemLiveSet {
 public:
  // Adds or replaces one decoded live tile column. Validation: zoom
  // in [1, kDemWireZoomMax], x/y non-negative and inside the zoom
  // extent [0, 2^zoom), non-null column with nonzero dimensions.
  // Beyond kLiveTileSetMaxTiles resident tiles a new key is rejected
  // with CapExceeded (counted). Never throws.
  [[nodiscard]] DemLiveStatus add_tile(std::uint32_t zoom, std::int32_t x,
                                       std::int32_t y,
                                       std::shared_ptr<const DemColumn> column);

  // Returns the resident column for a key, or nullptr when absent.
  [[nodiscard]] const DemColumn* get_tile(std::uint32_t zoom, std::int32_t x,
                                          std::int32_t y) const;

  // Resident columns as named sources in ladder consultation order:
  // highest covering zoom wins (z-descending), ties broken by
  // ascending (x, y) for determinism. Names are the identity label
  // "live/z{z}_x{x}_y{y}" (the ".png" suffix is the raw-cache
  // on-disk name form, dem_sparse's domain, not part of the label).
  [[nodiscard]] std::vector<DemNamedColumn> ordered_columns() const;

  [[nodiscard]] std::size_t tile_count() const noexcept { return entries_.size(); }
  [[nodiscard]] std::size_t replacement_count() const noexcept {
    return replacements_;
  }
  [[nodiscard]] std::size_t rejected_count() const noexcept {
    return rejected_;
  }

 private:
  struct Entry {
    RawTileKey key;
    std::shared_ptr<const DemColumn> column;
  };

  [[nodiscard]] std::size_t find_index(const RawTileKey& key) const;

  std::vector<Entry> entries_;
  std::size_t replacements_ = 0;
  std::size_t rejected_ = 0;
};

}  // namespace polanaearth::data