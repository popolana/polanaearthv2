// dem_sparse.hpp - the raw sparse set seam (Gate 03, namespace
// polanaearth::data).
//
// C3 level 2: the raw sparse set (data/raw/terrarium PNGs), consulted
// finest-first (meters-per-pixel order, z-descending) among frozen
// overlay layers (ARCHITECTURE.md C3; the gate prompt rule 9 resolves
// the kind bands: raw sparse before frozen overlays, each band
// internally finest-first).
//
// On-disk name form is STRICT: z{z}_x{x}_y{y}.png (DATA_FORMATS.md
// section 4, strict full-string match, decimal integers). Wrong-form
// names and corrupt tiles are non-fatal COUNTED HOLES (INV-07), never
// fabricated. Gate 03 holds decoded tile columns (PNG decode itself is
// Gate 11 with the real WinHTTP worker); this seam validates names,
// counts holes loudly, and exposes the finest-first order.
//
// Pure: no I/O, no threads, no GPU, no network. Errors are bool +
// status/out-parameters; never thrown.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "data_layer/cache_caps.hpp"  // RawTileKey, raw_tile_key_to_name
#include "data_layer/dem_stack.hpp"   // DemColumn, DemNamedColumn

namespace polanaearth::data {

// v2 raw sparse set cap (DATA_FORMATS.md section 4, inherited design
// constant): 512 resident decoded tiles (~128 MiB float32). Beyond
// the cap, add_tile is rejected LOUDLY (counted); the LRU eviction
// wiring (cache_caps primitives, 2048-file disk cap) is Gate 11.
inline constexpr std::size_t kRawSparseResidentTileCap = 512;

// Overflow guard for name parsing (design constant): a decimal field
// larger than this cannot be a valid zoom/x/y and is rejected as
// BadForm before any arithmetic.
inline constexpr std::uint64_t kRawNameParseValueGuard = 1000000000000ULL;

enum class DemSparseNameError : std::uint8_t {
  None = 0,
  BadForm = 1,    // not the strict z{z}_x{x}_y{y}.png full-string form
  OutOfRange = 2, // zoom outside [1, kDemWireZoomMax] or x/y outside extent
};

struct DemSparseNameStatus {
  bool ok = false;
  DemSparseNameError error = DemSparseNameError::None;

  [[nodiscard]] constexpr bool has_error() const noexcept { return !ok; }
};

// Parses the strict raw-cache name z{z}_x{x}_y{y}.png (DATA_FORMATS.md
// section 4): exact lowercase ".png" extension, decimal integers with
// no leading zeros (a lone "0" allowed), no signs, no whitespace, no
// trailing garbage. On failure out_key is left untouched. Never
// throws.
[[nodiscard]] DemSparseNameStatus parse_raw_tile_file_name(
    const std::string& file_name, RawTileKey& out_key);

enum class DemSparseError : std::uint8_t {
  None = 0,
  BadName = 1,          // strict name form violated (counted hole)
  NullColumn = 2,       // corrupt tile: null handle (counted hole)
  InvalidGeometry = 3,  // corrupt tile: zero-dimension column (counted hole)
  CapExceeded = 4,      // set at kRawSparseResidentTileCap (loud, counted)
};

struct DemSparseStatus {
  bool ok = false;
  DemSparseError error = DemSparseError::None;

  [[nodiscard]] constexpr bool has_error() const noexcept { return !ok; }
};

// The raw sparse set: decoded tile columns keyed by their strict
// on-disk names, held as immutable shared handles (tiles shared,
// never copied). Same-name add replaces (counted loudly); rejects and
// corrupt inputs are counted holes (INV-07 loud degrade), never
// fabricated, never fatal to the set.
class DemSparseSet {
 public:
  // Adds or replaces one decoded sparse tile column under its strict
  // on-disk file name. Validation order: name form, then column
  // validity. A rejected name or corrupt column is a counted hole and
  // does NOT occupy a resident slot; a later good tile with the same
  // name is accepted.
  [[nodiscard]] DemSparseStatus add_tile(const std::string& file_name,
                                         std::shared_ptr<const DemColumn> column);

  // Finest-first order (C3: meters-per-pixel order, z-descending),
  // ties broken by ascending (x, y) for determinism.
  [[nodiscard]] std::vector<RawTileKey> finest_first_order() const;

  // Resident columns as named sources in finest-first order, ready
  // for the ladder.
  [[nodiscard]] std::vector<DemNamedColumn> to_ladder_sources() const;

  // True when a resident tile carries this exact on-disk name.
  [[nodiscard]] bool has_name(const std::string& file_name) const;

  [[nodiscard]] std::size_t tile_count() const noexcept { return entries_.size(); }
  [[nodiscard]] std::size_t rejected_name_count() const noexcept {
    return rejected_names_;
  }
  [[nodiscard]] std::size_t corrupt_tile_count() const noexcept {
    return corrupt_tiles_;
  }
  [[nodiscard]] std::size_t cap_reject_count() const noexcept {
    return cap_rejects_;
  }
  [[nodiscard]] std::size_t replacement_count() const noexcept {
    return replacements_;
  }

 private:
  struct Entry {
    std::string file_name;
    RawTileKey key;
    std::shared_ptr<const DemColumn> column;
  };

  [[nodiscard]] std::size_t find_index(const std::string& file_name) const;
  [[nodiscard]] std::vector<std::size_t> finest_first_indices() const;

  std::vector<Entry> entries_;
  std::size_t rejected_names_ = 0;
  std::size_t corrupt_tiles_ = 0;
  std::size_t cap_rejects_ = 0;
  std::size_t replacements_ = 0;
};

}  // namespace polanaearth::data