// plb1.hpp - .plb1 biome mask codec (Gate 02, namespace polanaearth::data).
//
// Byte layout pinned by docs/DATA_FORMATS.md section 3 (verified
// 2026-12-31 against v1 src/biome/biome_mask.cpp):
//   Header (56 bytes, little-endian):
//     0  u32 magic = 0x31424C50. On-disk bytes 50 4C 42 31 literally
//        spell "PLB1" - the OPPOSITE of the .plc1 asymmetry; the two
//        formats must not be assumed to behave alike.
//     4  u32 version = 1
//     8  u32 lod
//     12 u32 crs_tag
//     16 u32 width
//     20 u32 height
//     24 f64 lat_min
//     32 f64 lat_max
//     40 f64 lon_min
//     48 f64 lon_max
//   Payload at offset 56: width * height u8 biome classes,
//   ROW-0-SOUTH (row 0 = lat_min), column 0 = west (lon_min), i.e.
//   GeoTIFF north-up flipped.
//
// Validation: magic, version, dimensions (huge/corrupt rejected),
// exact file size, bound ordering. No checksum field exists in the
// .plb1 header. Writes go through the atomic_file writer (INV-08).
// No exceptions escape this module.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace polanaearth::data {

enum class Plb1Error : std::uint8_t {
  None = 0,
  IoError = 1,
  BadMagic = 2,
  VersionMismatch = 3,
  InvalidGeometry = 4,
  InvalidBounds = 5,
};

struct Plb1Status {
  bool ok = false;
  Plb1Error error = Plb1Error::None;

  [[nodiscard]] constexpr bool has_error() const noexcept {
    return !ok;
  }
};

// Biome classes (DATA_FORMATS.md section 3).
enum class BiomeClass : std::uint8_t {
  Unknown = 0,
  Water = 1,
  Forest = 2,
  Shrubland = 3,
  Grassland = 4,
  BareRock = 5,
  SnowIce = 6,
  WetlandMoss = 7,
};

// Header fields as carried in memory.
struct Plb1Header {
  std::uint32_t lod = 0;
  std::uint32_t crs_tag = 0;
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  double lat_min = 0.0;
  double lat_max = 0.0;
  double lon_min = 0.0;
  double lon_max = 0.0;
};

// A decoded biome mask. classes is width * height bytes indexed
// classes[row * width + col]; row 0 is the SOUTH edge (lat_min) and
// column 0 is the WEST edge (lon_min).
struct Plb1Mask {
  Plb1Header header;
  std::vector<std::uint8_t> classes;
};

// Reads and fully validates a .plb1 file. On failure the status
// error code names the rejection reason and out_mask is left
// untouched (the decode happens in a local and is assigned to
// out_mask only on success). Never throws.
[[nodiscard]] Plb1Status read_plb1_file(const std::string& path,
                                        Plb1Mask& out_mask);

// Writes a .plb1 file atomically (atomic_file writer, INV-08).
// Rejects invalid geometry/bounds with InvalidGeometry /
// InvalidBounds. Never throws.
[[nodiscard]] Plb1Status write_plb1_file(const std::string& path,
                                         const Plb1Mask& mask);

}  // namespace polanaearth::data