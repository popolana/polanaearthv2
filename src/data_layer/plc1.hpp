// plc1.hpp - .plc1 tile cache codec (Gate 02, namespace polanaearth::data).
//
// Byte layout is pinned by docs/DATA_FORMATS.md section 2 (verified
// 2026-12-31 against the v1 serializer src/cache/tile_cache.cpp):
//   Header (24 bytes, little-endian):
//     0  u32 magic = 0x504C4331. On-disk bytes are 31 43 4C 50; the
//        magic is compared as the u32 VALUE, NEVER byte-compared
//        against the ASCII string "PLC1".
//     4  u16 version = 1
//     6  u16 width (samples per row)
//     8  u16 height (rows)
//     10 f32 nodata_value
//     14 u8 provenance (0 RealData, 1 FallbackStub, 2 NoDataMasked)
//     15 u8 struct padding for u64 checksum alignment: readers must
//        NOT validate it; writers write 0
//     16 u64 checksum = FNV-1a 64 over the payload block only
//   Payload block (pixel_count = width * height, never hardcoded):
//     pixel_count f32 heights, row-major, row 0 first (absolute MSL)
//     pixel_count u8 material ids
//     1 u8 payload provenance (canonical; writer syncs header to it)
//   File size = 24 + pixel_count * 5 + 1.
//
// Validation order on read: magic, version, provenance validity,
// exact file size, checksum. The payload provenance byte must be a
// valid enum value and in sync with the header field; a violation is
// reported as InvalidGeometry (corrupt input is never accepted).
// Writes go through the atomic_file writer (INV-08). No exceptions
// escape this module; errors are bool + status/out-parameters.
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace polanaearth::data {

// Error codes for .plc1 operations. IoError covers open/read/write
// failures; the rest are corrupt-input rejections per DATA_FORMATS.md
// section 2.
enum class Plc1Error : std::uint8_t {
  None = 0,
  IoError = 1,
  BadMagic = 2,
  VersionMismatch = 3,
  ChecksumMismatch = 4,
  InvalidGeometry = 5,
};

// Simple status struct; ok == true means error == Plc1Error::None.
struct Plc1Status {
  bool ok = false;
  Plc1Error error = Plc1Error::None;

  [[nodiscard]] constexpr bool has_error() const noexcept { return !ok; }
};

// Tile provenance (DATA_FORMATS.md section 2).
enum class Plc1Provenance : std::uint8_t {
  RealData = 0,
  FallbackStub = 1,
  NoDataMasked = 2,
};

// Header fields as carried in memory. The byte-15 padding byte is NOT
// part of this struct (readers ignore it, writers emit 0).
struct Plc1Header {
  std::uint16_t width = 0;
  std::uint16_t height = 0;
  float nodata_value = 0.0f;
  Plc1Provenance provenance = Plc1Provenance::RealData;
};

// A decoded tile: header plus the row-major payload blocks.
struct Plc1Tile {
  Plc1Header header;
  std::vector<float> heights;             // pixel_count, row 0 first
  std::vector<std::uint8_t> materials;   // pixel_count
  Plc1Provenance provenance = Plc1Provenance::RealData;  // canonical byte
};

// FNV-1a 64 checksum over a payload block (the .plc1 payload checksum
// algorithm, verified against v1 tile_cache.cpp checksum_payload).
[[nodiscard]] std::uint64_t plc1_payload_checksum(
    std::span<const std::uint8_t> bytes) noexcept;

// Reads and fully validates a .plc1 file. On failure the status
// error code names the rejection reason and out_tile is left
// untouched (the decode happens in a local and is assigned to
// out_tile only on success). Never throws.
[[nodiscard]] Plc1Status read_plc1_file(const std::string& path,
                                        Plc1Tile& out_tile);

// Writes a .plc1 file atomically (atomic_file writer, INV-08). The
// writer syncs the header provenance to the canonical payload
// provenance, writes padding byte 15 as 0, and computes the payload
// checksum. Rejects invalid geometry with InvalidGeometry. Never
// throws.
[[nodiscard]] Plc1Status write_plc1_file(const std::string& path,
                                         const Plc1Tile& tile);

}  // namespace polanaearth::data