// plb1.cpp - .plb1 biome mask codec implementation (Gate 02).
// Byte layout per docs/DATA_FORMATS.md section 3.
#include "data_layer/plb1.hpp"

#include <cstring>
#include <fstream>
#include <vector>

#include "data_layer/atomic_file.hpp"

namespace polanaearth::data {
namespace {

constexpr std::size_t kPlb1HeaderSize = 56;
constexpr std::uint32_t kPlb1MagicV1 = 0x31424C50u;
constexpr std::uint32_t kPlb1VersionV1 = 1;

// Design constant (Gate 02): reject dimensions above this bound. The
// largest verified on-disk grid is 1024x1024 (data/cache/
// biome_grid_l3_c4326.plb1); the bound exists to reject huge/corrupt
// dimension fields before any pixel arithmetic, not to describe the
// format (the format is u32).
constexpr std::uint32_t kPlb1MaxDimension = 65536u;

constexpr Plb1Status ok_status() noexcept {
  return Plb1Status{true, Plb1Error::None};
}

constexpr Plb1Status error_status(Plb1Error error) noexcept {
  return Plb1Status{false, error};
}

void append_u32(std::vector<std::uint8_t>& out, std::uint32_t value) {
  for (int shift = 0; shift < 32; shift += 8) {
    out.push_back(static_cast<std::uint8_t>((value >> shift) & 0xFFu));
  }
}

void append_f64(std::vector<std::uint8_t>& out, double value) {
  std::uint64_t bits = 0;
  std::memcpy(&bits, &value, sizeof(bits));
  for (int shift = 0; shift < 64; shift += 8) {
    out.push_back(static_cast<std::uint8_t>((bits >> shift) & 0xFFu));
  }
}

std::uint32_t read_u32(const std::uint8_t* p) noexcept {
  return static_cast<std::uint32_t>(p[0]) |
         (static_cast<std::uint32_t>(p[1]) << 8) |
         (static_cast<std::uint32_t>(p[2]) << 16) |
         (static_cast<std::uint32_t>(p[3]) << 24);
}

double read_f64(const std::uint8_t* p) noexcept {
  std::uint64_t bits = 0;
  for (int shift = 0; shift < 64; shift += 8) {
    bits |= static_cast<std::uint64_t>(p[shift / 8]) << shift;
  }
  double value = 0.0;
  std::memcpy(&value, &bits, sizeof(value));
  return value;
}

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

// Shared bound/dimension sanity for reader and writer.
bool valid_bounds(const Plb1Header& h) noexcept {
  if (h.lat_min > h.lat_max || h.lon_min > h.lon_max) {
    return false;
  }
  if (h.lat_min < -90.0 || h.lat_max > 90.0) {
    return false;
  }
  if (h.lon_min < -180.0 || h.lon_max > 180.0) {
    return false;
  }
  return true;
}

bool valid_dimensions(const Plb1Header& h) noexcept {
  if (h.width == 0 || h.height == 0) {
    return false;
  }
  if (h.width > kPlb1MaxDimension || h.height > kPlb1MaxDimension) {
    return false;
  }
  return true;
}

}  // namespace

Plb1Status read_plb1_file(const std::string& path, Plb1Mask& out_mask) {
  // Outputs are untouched on failure: everything is built locally and
  // assigned to out_mask only on success.
  std::vector<std::uint8_t> bytes;
  if (!read_whole_file(path, bytes)) {
    return error_status(Plb1Error::IoError);
  }
  if (bytes.size() < kPlb1HeaderSize) {
    // Too short to hold the header; the layout cannot be read.
    return error_status(Plb1Error::InvalidGeometry);
  }
  const std::uint8_t* p = bytes.data();

  const std::uint32_t magic = read_u32(p + 0);
  if (magic != kPlb1MagicV1) {
    return error_status(Plb1Error::BadMagic);
  }
  const std::uint32_t version = read_u32(p + 4);
  if (version != kPlb1VersionV1) {
    return error_status(Plb1Error::VersionMismatch);
  }

  Plb1Header header;
  header.lod = read_u32(p + 8);
  header.crs_tag = read_u32(p + 12);
  header.width = read_u32(p + 16);
  header.height = read_u32(p + 20);
  header.lat_min = read_f64(p + 24);
  header.lat_max = read_f64(p + 32);
  header.lon_min = read_f64(p + 40);
  header.lon_max = read_f64(p + 48);

  if (!valid_dimensions(header)) {
    return error_status(Plb1Error::InvalidGeometry);
  }
  if (!valid_bounds(header)) {
    return error_status(Plb1Error::InvalidBounds);
  }

  const std::uint64_t pixel_count =
      static_cast<std::uint64_t>(header.width) * header.height;
  if (bytes.size() != kPlb1HeaderSize + pixel_count) {
    return error_status(Plb1Error::InvalidGeometry);
  }

  Plb1Mask mask;
  mask.header = header;
  mask.classes.assign(p + kPlb1HeaderSize,
                      p + kPlb1HeaderSize + pixel_count);
  out_mask = std::move(mask);
  return ok_status();
}

Plb1Status write_plb1_file(const std::string& path, const Plb1Mask& mask) {
  if (!valid_dimensions(mask.header)) {
    return error_status(Plb1Error::InvalidGeometry);
  }
  if (!valid_bounds(mask.header)) {
    return error_status(Plb1Error::InvalidBounds);
  }
  const std::uint64_t pixel_count =
      static_cast<std::uint64_t>(mask.header.width) * mask.header.height;
  if (mask.classes.size() != pixel_count) {
    return error_status(Plb1Error::InvalidGeometry);
  }

  std::vector<std::uint8_t> out;
  out.reserve(kPlb1HeaderSize + static_cast<std::size_t>(pixel_count));
  append_u32(out, kPlb1MagicV1);
  append_u32(out, kPlb1VersionV1);
  append_u32(out, mask.header.lod);
  append_u32(out, mask.header.crs_tag);
  append_u32(out, mask.header.width);
  append_u32(out, mask.header.height);
  append_f64(out, mask.header.lat_min);
  append_f64(out, mask.header.lat_max);
  append_f64(out, mask.header.lon_min);
  append_f64(out, mask.header.lon_max);
  out.insert(out.end(), mask.classes.begin(), mask.classes.end());

  const AtomicWriteResult result =
      atomic_write_bytes(path, out.data(), out.size());
  if (!result.ok) {
    return error_status(Plb1Error::IoError);
  }
  return ok_status();
}

}  // namespace polanaearth::data