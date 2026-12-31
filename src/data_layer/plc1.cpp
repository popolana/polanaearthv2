// plc1.cpp - .plc1 tile cache codec implementation (Gate 02).
// Byte layout and validation order per docs/DATA_FORMATS.md section 2.
#include "data_layer/plc1.hpp"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>

#include "data_layer/atomic_file.hpp"

namespace polanaearth::data {
namespace {

// Pinned layout constants (DATA_FORMATS.md section 2).
constexpr std::size_t kPlc1HeaderSize = 24;
constexpr std::uint32_t kPlc1MagicV1 = 0x504C4331u;
constexpr std::uint16_t kPlc1VersionV1 = 1;

constexpr Plc1Status ok_status() noexcept {
  return Plc1Status{true, Plc1Error::None};
}

constexpr Plc1Status error_status(Plc1Error error) noexcept {
  return Plc1Status{false, error};
}

bool valid_provenance(std::uint8_t value) noexcept {
  return value <= static_cast<std::uint8_t>(Plc1Provenance::NoDataMasked);
}

// Little-endian byte helpers (no unaligned loads; the header is
// byte-addressed exactly as v1 tile_cache.cpp does).
void append_u16(std::vector<std::uint8_t>& out, std::uint16_t value) {
  out.push_back(static_cast<std::uint8_t>(value & 0xFFu));
  out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFu));
}

void append_u32(std::vector<std::uint8_t>& out, std::uint32_t value) {
  for (int shift = 0; shift < 32; shift += 8) {
    out.push_back(static_cast<std::uint8_t>((value >> shift) & 0xFFu));
  }
}

void append_u64(std::vector<std::uint8_t>& out, std::uint64_t value) {
  for (int shift = 0; shift < 64; shift += 8) {
    out.push_back(static_cast<std::uint8_t>((value >> shift) & 0xFFu));
  }
}

void append_f32(std::vector<std::uint8_t>& out, float value) {
  std::uint32_t bits = 0;
  std::memcpy(&bits, &value, sizeof(bits));
  append_u32(out, bits);
}

std::uint16_t read_u16(const std::uint8_t* p) noexcept {
  return static_cast<std::uint16_t>(static_cast<std::uint16_t>(p[0]) |
                                    static_cast<std::uint16_t>(
                                        static_cast<std::uint16_t>(p[1]) << 8));
}

std::uint32_t read_u32(const std::uint8_t* p) noexcept {
  return static_cast<std::uint32_t>(p[0]) |
         (static_cast<std::uint32_t>(p[1]) << 8) |
         (static_cast<std::uint32_t>(p[2]) << 16) |
         (static_cast<std::uint32_t>(p[3]) << 24);
}

std::uint64_t read_u64(const std::uint8_t* p) noexcept {
  std::uint64_t value = 0;
  for (int shift = 0; shift < 64; shift += 8) {
    value |= static_cast<std::uint64_t>(p[shift / 8]) << shift;
  }
  return value;
}

float read_f32(const std::uint8_t* p) noexcept {
  const std::uint32_t bits = read_u32(p);
  float value = 0.0f;
  std::memcpy(&value, &bits, sizeof(value));
  return value;
}

// Reads the whole file into bytes. Returns false on open/read failure.
bool read_whole_file(const std::string& path,
                     std::vector<std::uint8_t>& out_bytes) {
  std::ifstream file(path, std::ios::in | std::ios::binary);
  if (!file.is_open()) {
    return false;
  }
  file.seekg(0, std::ios::end);
  const std::streamoff size = file.tellg();
  file.seekg(0, std::ios::beg);
  if (size < 0) {
    return false;
  }
  out_bytes.assign(static_cast<std::size_t>(size), 0);
  if (size > 0) {
    file.read(reinterpret_cast<char*>(out_bytes.data()), size);
    if (!file.good() && !file.eof()) {
      return false;
    }
  }
  file.close();
  return true;
}

}  // namespace

std::uint64_t plc1_payload_checksum(
    std::span<const std::uint8_t> bytes) noexcept {
  // FNV-1a 64 (same constants as v1 tile_cache.cpp checksum_payload).
  constexpr std::uint64_t kFnvOffsetBasis = 14695981039346656037ull;
  constexpr std::uint64_t kFnvPrime = 1099511628211ull;
  std::uint64_t hash = kFnvOffsetBasis;
  for (const std::uint8_t byte : bytes) {
    hash ^= byte;
    hash *= kFnvPrime;
  }
  return hash;
}

Plc1Status read_plc1_file(const std::string& path, Plc1Tile& out_tile) {
  // Outputs are untouched on failure: everything is built locally and
  // assigned to out_tile only on success.
  std::vector<std::uint8_t> bytes;
  if (!read_whole_file(path, bytes)) {
    return error_status(Plc1Error::IoError);
  }

  // Validation order (DATA_FORMATS.md section 2): magic, version,
  // provenance validity, exact file size, checksum.
  if (bytes.size() < kPlc1HeaderSize) {
    // Too short to even hold a header; same rejection v1 uses
    // (tile_cache.cpp parse_header) since the layout cannot be read.
    return error_status(Plc1Error::InvalidGeometry);
  }
  const std::uint8_t* p = bytes.data();

  const std::uint32_t magic = read_u32(p + 0);
  if (magic != kPlc1MagicV1) {
    return error_status(Plc1Error::BadMagic);
  }
  const std::uint16_t version = read_u16(p + 4);
  if (version != kPlc1VersionV1) {
    return error_status(Plc1Error::VersionMismatch);
  }
  const std::uint16_t width = read_u16(p + 6);
  const std::uint16_t height = read_u16(p + 8);
  const std::uint8_t provenance_byte = p[14];
  if (!valid_provenance(provenance_byte)) {
    return error_status(Plc1Error::InvalidGeometry);
  }
  if (width == 0 || height == 0) {
    return error_status(Plc1Error::InvalidGeometry);
  }

  // pixel_count derived from the header, never hardcoded.
  const std::uint64_t pixel_count =
      static_cast<std::uint64_t>(width) * height;
  const std::uint64_t block_size = pixel_count * 4 + pixel_count + 1;
  if (bytes.size() != kPlc1HeaderSize + block_size) {
    return error_status(Plc1Error::InvalidGeometry);
  }

  const std::uint8_t* block = p + kPlc1HeaderSize;
  const std::uint64_t stored_checksum = read_u64(p + 16);
  if (stored_checksum !=
      plc1_payload_checksum(std::span<const std::uint8_t>(
          block, static_cast<std::size_t>(block_size)))) {
    return error_status(Plc1Error::ChecksumMismatch);
  }

  // Payload provenance byte: valid value and in sync with the header.
  const std::uint8_t payload_provenance =
      block[static_cast<std::size_t>(pixel_count * 5)];
  if (!valid_provenance(payload_provenance) ||
      payload_provenance != provenance_byte) {
    return error_status(Plc1Error::InvalidGeometry);
  }

  Plc1Tile tile;
  tile.header.width = width;
  tile.header.height = height;
  tile.header.nodata_value = read_f32(p + 10);
  tile.header.provenance =
      static_cast<Plc1Provenance>(provenance_byte);
  tile.provenance = static_cast<Plc1Provenance>(payload_provenance);
  tile.heights.resize(static_cast<std::size_t>(pixel_count));
  for (std::uint64_t i = 0; i < pixel_count; ++i) {
    tile.heights[static_cast<std::size_t>(i)] =
        read_f32(block + static_cast<std::size_t>(i) * 4);
  }
  tile.materials.assign(block + static_cast<std::size_t>(pixel_count) * 4,
                        block + static_cast<std::size_t>(pixel_count) * 5);

  out_tile = std::move(tile);
  return ok_status();
}

Plc1Status write_plc1_file(const std::string& path, const Plc1Tile& tile) {
  if (tile.header.width == 0 || tile.header.height == 0) {
    return error_status(Plc1Error::InvalidGeometry);
  }
  const std::uint64_t pixel_count =
      static_cast<std::uint64_t>(tile.header.width) * tile.header.height;
  if (tile.heights.size() != pixel_count ||
      tile.materials.size() != pixel_count) {
    return error_status(Plc1Error::InvalidGeometry);
  }
  if (!valid_provenance(static_cast<std::uint8_t>(tile.provenance))) {
    return error_status(Plc1Error::InvalidGeometry);
  }

  // Payload block: heights | material ids | canonical provenance byte.
  std::vector<std::uint8_t> block;
  block.reserve(static_cast<std::size_t>(pixel_count * 5 + 1));
  for (const float h : tile.heights) {
    append_f32(block, h);
  }
  block.insert(block.end(), tile.materials.begin(), tile.materials.end());
  block.push_back(static_cast<std::uint8_t>(tile.provenance));

  // Header: the payload provenance is canonical; sync the header
  // field to match. Padding byte 15 is written as 0.
  std::vector<std::uint8_t> out;
  out.reserve(kPlc1HeaderSize + block.size());
  append_u32(out, kPlc1MagicV1);
  append_u16(out, kPlc1VersionV1);
  append_u16(out, tile.header.width);
  append_u16(out, tile.header.height);
  append_f32(out, tile.header.nodata_value);
  out.push_back(static_cast<std::uint8_t>(tile.provenance));
  out.push_back(0);  // byte 15: struct padding for u64 checksum alignment
  append_u64(out, plc1_payload_checksum(block));
  out.insert(out.end(), block.begin(), block.end());

  const AtomicWriteResult result =
      atomic_write_bytes(path, out.data(), out.size());
  if (!result.ok) {
    return error_status(Plc1Error::IoError);
  }
  return ok_status();
}

}  // namespace polanaearth::data