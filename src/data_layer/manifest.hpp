// manifest.hpp - manifest.json reader + v2 writer (Gate 02).
//
// Authoritative schema pinned 2026-12-31 from the v1 serializer source
// (read-only: C:\Games\AI\polanaearth\src\ingest\manifest_registry.cpp)
// and cross-checked against data/cache/manifest.json and
// data/cache_earth/manifest.json on disk. See docs/DATA_FORMATS.md
// sections 5 and 7.
//
// Top-level shape (object):
//   "schema_version": string (v1 files carry the STRING "1"; the
//                       reader accepts a string; a JSON number is
//                       also tolerated and normalized to a string)
//   "entries": array of entry objects (required)
//   "generator_version": string (optional; v2-written files carry it)
//
// Entry fields (all required, types checked):
//   lod u8, tile_x i32, tile_y i32, crs u16, width u32, height u32,
//   nodata_cells u64, provider_version string, file_name string,
//   lat_min/lat_max/lon_min/lon_max f64.
//
// There is NO per-file checksum field and none may be written (Q8:
// file integrity is the .plc1/.plb1 payload checksum). v2-written
// manifests use schema_version "2" plus the GENERATOR_VERSION string
// from src/core_geo/version.hpp (single source, Q8/Q9).
//
// Error signalling: bool + status/out-parameters; never throws.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace polanaearth::data {

enum class ManifestError : std::uint8_t {
  None = 0,
  IoError = 1,        // open/read failure
  CorruptJson = 2,    // unparseable JSON or wrong container type
  MissingField = 3,   // required field absent or of the wrong type
  InvalidEntry = 4,   // entry parsed but failed validation
};

struct ManifestStatus {
  bool ok = false;
  ManifestError error = ManifestError::None;

  [[nodiscard]] constexpr bool has_error() const noexcept {
    return !ok;
  }
};

// One manifest entry; field types mirror the v1 serializer exactly.
struct ManifestEntry {
  std::uint8_t lod = 0;
  std::int32_t tile_x = 0;
  std::int32_t tile_y = 0;
  std::uint16_t crs = 0;
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::uint64_t nodata_cells = 0;
  std::string provider_version;
  std::string file_name;
  double lat_min = 0.0;
  double lat_max = 0.0;
  double lon_min = 0.0;
  double lon_max = 0.0;
};

// Parsed manifest.json content.
struct Manifest {
  std::string schema_version;  // normalized to a string
  std::string generator_version;  // empty when absent (v1 files)
  std::vector<ManifestEntry> entries;
};

// Reads and strictly type-checks a manifest.json file. A malformed
// JSON document or a missing/mistyped required field rejects loudly
// with the matching error code; outputs are left untouched on
// failure (everything is built locally and assigned to out only on
// success). Never throws.
[[nodiscard]] ManifestStatus read_manifest_file(const std::string& path,
                                                Manifest& out);

// Serializes entries to the v2 manifest shape (schema_version "2" +
// generator_version from core_geo kGeneratorVersion) and writes it
// atomically (atomic_file writer). Used by v2-native write paths and
// tests; no per-file checksum field is ever written. Never throws.
[[nodiscard]] ManifestStatus write_manifest_v2_file(
    const std::string& path, const std::vector<ManifestEntry>& entries);

}  // namespace polanaearth::data