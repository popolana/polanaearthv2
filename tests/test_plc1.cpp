// test_plc1.cpp - self-checking tests for the .plc1 codec (Gate 02).
//
// One binary, two registered suites (ctest names pinned in
// docs/PLAN.md Gate 02): plc1.golden, plc1.roundtrip. Run with a
// suite name argument to run one suite, or with no argument to run
// every registered suite. Exit code 0 on pass. No threads.
//
// Usage: test_plc1 [suite] [--repo-root <path>]
//
// Golden discipline: the real data/ assets are READ-ONLY; all writes
// go into a scratch directory under the system temp path. A missing
// golden asset FAILS the suite with a diagnostic - goldens never
// silently pass or skip. Never write into data/.
//
// INV-13: determinism compares are field-wise; never memcmp structs
// (the byte-15 padding byte is observed, never validated).
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "data_layer/plc1.hpp"

using namespace polanaearth::data;

namespace fs = std::filesystem;

// ---------------------------------------------------------------------------
// Tiny check framework (same pattern as tests/test_core_geo.cpp)
// ---------------------------------------------------------------------------

static int g_failures = 0;
static int g_checks = 0;
static const char* g_suite = "?";

static void check_true(bool cond, const char* expr, const char* file,
                       int line) {
  ++g_checks;
  if (!cond) {
    ++g_failures;
    std::printf("FAIL [%s] %s (%s:%d)\n", g_suite, expr, file, line);
  }
}

#define CHECK(cond) check_true((cond), #cond, __FILE__, __LINE__)

// ---------------------------------------------------------------------------
// Named design constants (verified facts carry their verification
// date; never quote unverified figures).
// ---------------------------------------------------------------------------

// File-only scan 2026-12-31: data/cache_earth holds 64 .plc1 tiles.
static constexpr int kExpectedEarthTileCount = 64;
// cache_earth l5 tiles are 112x112 (DATA_FORMATS.md section 1).
static constexpr int kEarthTileWidth = 112;
static constexpr int kEarthTileHeight = 112;
// File size = 24 + 112*112*5 + 1 = 62745 for every cache_earth tile.
static constexpr std::size_t kEarthTileFileSize = 62745;
// data/cache l3 tile per its manifest entry (96x96) - the never-
// hardcode-dimensions probe.
static constexpr int kCacheL3Width = 96;
static constexpr int kCacheL3Height = 96;
static constexpr std::size_t kCacheL3FileSize = 24 + 96 * 96 * 5 + 1;

// ---------------------------------------------------------------------------
// Argument / asset helpers
// ---------------------------------------------------------------------------

struct TestArgs {
  std::string suite;
  std::string repo_root;
};

static bool parse_args(int argc, char** argv, TestArgs& out) {
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--repo-root") == 0 && i + 1 < argc) {
      out.repo_root = argv[++i];
    } else if (argv[i][0] == '-') {
      std::printf("unknown argument: %s\n", argv[i]);
      return false;
    } else if (out.suite.empty()) {
      out.suite = argv[i];
    } else {
      std::printf("unexpected extra argument: %s\n", argv[i]);
      return false;
    }
  }
  return true;
}

static bool fail_missing_asset(const std::string& path) {
  std::printf(
      "GOLDEN ASSET MISSING: %s - goldens never silently pass or skip; "
      "pass --repo-root <repo> pointing at the tree that owns data/\n",
      path.c_str());
  ++g_failures;
  return false;
}

static std::vector<std::uint8_t> read_whole_file(const std::string& path) {
  std::ifstream file(path, std::ios::in | std::ios::binary);
  if (!file.is_open()) {
    return {};
  }
  return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(file)),
                                   std::istreambuf_iterator<char>());
}

// Scratch directory owned by this test (never inside data/).
static fs::path make_scratch_dir() {
  fs::path dir = fs::temp_directory_path() /
                 "polanaearth_v2_gate02_test_plc1";
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(dir, ec);
  return dir;
}

// ---------------------------------------------------------------------------
// Raw-layout helpers (independent of the codec, for golden asserts)
// ---------------------------------------------------------------------------

static std::uint32_t raw_u32(const std::vector<std::uint8_t>& b,
                             std::size_t off) {
  return static_cast<std::uint32_t>(b[off]) |
         (static_cast<std::uint32_t>(b[off + 1]) << 8) |
         (static_cast<std::uint32_t>(b[off + 2]) << 16) |
         (static_cast<std::uint32_t>(b[off + 3]) << 24);
}

static std::uint16_t raw_u16(const std::vector<std::uint8_t>& b,
                             std::size_t off) {
  return static_cast<std::uint16_t>(static_cast<std::uint16_t>(b[off]) |
                                    static_cast<std::uint16_t>(
                                        static_cast<std::uint16_t>(
                                            b[off + 1]) <<
                                        8));
}

static std::uint64_t raw_u64(const std::vector<std::uint8_t>& b,
                             std::size_t off) {
  std::uint64_t value = 0;
  for (int shift = 0; shift < 64; shift += 8) {
    value |= static_cast<std::uint64_t>(b[off + shift / 8]) << shift;
  }
  return value;
}

// ---------------------------------------------------------------------------
// Suite: plc1.golden
// ---------------------------------------------------------------------------

static void suite_golden(const TestArgs& args) {
  g_suite = "plc1.golden";

  const fs::path earth_dir = fs::path(args.repo_root) / "data" /
                             "cache_earth";
  std::error_code ec;
  if (!fs::is_directory(earth_dir, ec)) {
    fail_missing_asset(earth_dir.string());
    return;
  }

  int tile_count = 0;
  int nonzero_padding_observed = 0;
  for (const fs::directory_entry& entry :
       fs::directory_iterator(earth_dir, ec)) {
    if (ec) break;
    if (entry.path().extension() != ".plc1") {
      continue;
    }
    ++tile_count;
    const std::vector<std::uint8_t> bytes =
        read_whole_file(entry.path().string());
    const std::string name = entry.path().filename().string();

    // Exact file size for every cache_earth tile.
    check_true(bytes.size() == kEarthTileFileSize,
               (name + ": size == 62745").c_str(), __FILE__, __LINE__);
    if (bytes.size() != kEarthTileFileSize) {
      continue;
    }

    // Magic: on-disk bytes 31 43 4C 50 AND the u32 value 0x504C4331.
    // Compared as the u32 VALUE, never as the ASCII string "PLC1".
    check_true(bytes[0] == 0x31 && bytes[1] == 0x43 && bytes[2] == 0x4C &&
                   bytes[3] == 0x50,
               (name + ": magic bytes 31 43 4C 50").c_str(), __FILE__,
               __LINE__);
    check_true(raw_u32(bytes, 0) == 0x504C4331u,
               (name + ": magic u32 == 0x504C4331").c_str(), __FILE__,
               __LINE__);
    // Version u16 = 1, width/height 112.
    check_true(raw_u16(bytes, 4) == 1, (name + ": version == 1").c_str(),
               __FILE__, __LINE__);
    check_true(raw_u16(bytes, 6) == kEarthTileWidth,
               (name + ": width == 112").c_str(), __FILE__, __LINE__);
    check_true(raw_u16(bytes, 8) == kEarthTileHeight,
               (name + ": height == 112").c_str(), __FILE__, __LINE__);
    // Provenance byte 14 valid.
    const std::uint8_t prov = bytes[14];
    check_true(prov <= 2, (name + ": provenance valid").c_str(), __FILE__,
               __LINE__);
    // Byte 15 is struct padding: OBSERVED, never validated (reader
    // rule). Counted for the run report only.
    if (bytes[15] != 0) {
      ++nonzero_padding_observed;
    }
    // Checksum u64 over the payload block ONLY (offset 24..end).
    const std::uint64_t stored = raw_u64(bytes, 16);
    const std::uint64_t computed = plc1_payload_checksum(
        std::span<const std::uint8_t>(bytes.data() + 24,
                                      bytes.size() - 24));
    check_true(stored == computed,
               (name + ": checksum over payload only").c_str(), __FILE__,
               __LINE__);
    // Payload provenance byte synced with header byte 14.
    const std::size_t pixel_count =
        static_cast<std::size_t>(kEarthTileWidth) * kEarthTileHeight;
    check_true(bytes[24 + pixel_count * 5] == prov,
               (name + ": payload provenance synced").c_str(), __FILE__,
               __LINE__);

    // The library reader decodes the same tile with matching fields
    // (field-wise; the payload decodes without checksum error).
    Plc1Tile tile;
    const Plc1Status status = read_plc1_file(entry.path().string(), tile);
    check_true(status.ok, (name + ": reader accepts").c_str(), __FILE__,
               __LINE__);
    if (status.ok) {
      check_true(tile.header.width == kEarthTileWidth &&
                     tile.header.height == kEarthTileHeight &&
                     tile.header.provenance ==
                         static_cast<Plc1Provenance>(prov) &&
                     tile.provenance ==
                         static_cast<Plc1Provenance>(prov) &&
                     tile.heights.size() == pixel_count &&
                     tile.materials.size() == pixel_count,
                 (name + ": reader fields match raw").c_str(), __FILE__,
                 __LINE__);
    }
  }

  check_true(tile_count == kExpectedEarthTileCount,
             "64 cache_earth tiles decoded", __FILE__, __LINE__);
  std::printf(
      "[plc1.golden] decoded %d cache_earth tiles at 112x112; "
      "nonzero padding byte observed on %d tiles (observed only, "
      "never validated)\n",
      tile_count, nonzero_padding_observed);

  // Never-hardcode-dimensions probe: the data/cache l3 tile is 96x96,
  // not 112x112 (DATA_FORMATS.md section 2 warning).
  const fs::path l3_tile = fs::path(args.repo_root) / "data" / "cache" /
                           "tile_l3_x5_y5_c4326.plc1";
  if (!fs::is_regular_file(l3_tile, ec)) {
    fail_missing_asset(l3_tile.string());
    return;
  }
  const std::vector<std::uint8_t> l3_bytes = read_whole_file(
      l3_tile.string());
  check_true(l3_bytes.size() == kCacheL3FileSize,
             "l3 tile size == 24 + 96*96*5 + 1", __FILE__, __LINE__);
  Plc1Tile l3;
  const Plc1Status l3_status = read_plc1_file(l3_tile.string(), l3);
  CHECK(l3_status.ok);
  if (l3_status.ok) {
    CHECK(l3.header.width == kCacheL3Width);
    CHECK(l3.header.height == kCacheL3Height);
    CHECK(l3.heights.size() == 96u * 96u);
    CHECK(l3.materials.size() == 96u * 96u);
  }
}

// ---------------------------------------------------------------------------
// Suite: plc1.roundtrip
// ---------------------------------------------------------------------------

static Plc1Tile make_synthetic_tile(std::uint16_t width,
                                    std::uint16_t height) {
  Plc1Tile tile;
  tile.header.width = width;
  tile.header.height = height;
  tile.header.nodata_value = -32768.0f;  // Terrarium nodata sentinel
  tile.provenance = Plc1Provenance::RealData;
  const std::size_t pixel_count = static_cast<std::size_t>(width) *
                                  static_cast<std::size_t>(height);
  tile.heights.resize(pixel_count);
  tile.materials.resize(pixel_count);
  for (std::size_t i = 0; i < pixel_count; ++i) {
    // Deterministic synthetic content (no RNG, no clocks).
    tile.heights[i] = static_cast<float>(static_cast<int>(i) % 4096) -
                      2048.0f;
    tile.materials[i] = static_cast<std::uint8_t>(i % 251);
  }
  return tile;
}

static void suite_roundtrip(const TestArgs& args) {
  g_suite = "plc1.roundtrip";
  (void)args;

  const fs::path scratch = make_scratch_dir();

  // --- write/read round-trip at three sizes (incl. non-square) ---
  struct Dims {
    int width;
    int height;
  };
  for (const Dims dims : {Dims{7, 5}, Dims{64, 64}, Dims{113, 97}}) {
    const std::uint16_t w = static_cast<std::uint16_t>(dims.width);
    const std::uint16_t h = static_cast<std::uint16_t>(dims.height);
    const Plc1Tile tile = make_synthetic_tile(w, h);
    const std::string path =
        (scratch / ("synthetic_" + std::to_string(dims.width) + "x" +
                    std::to_string(dims.height) + ".plc1"))
            .string();
    const Plc1Status wstatus = write_plc1_file(path, tile);
    CHECK(wstatus.ok);
    if (!wstatus.ok) {
      continue;
    }

    // On-disk layout asserts (byte-exactness must not depend on the
    // build configuration).
    const std::vector<std::uint8_t> bytes = read_whole_file(path);
    const std::size_t pixel_count =
        static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
    CHECK(bytes.size() == 24 + pixel_count * 5 + 1);
    CHECK(raw_u32(bytes, 0) == 0x504C4331u);
    CHECK(raw_u16(bytes, 4) == 1);
    CHECK(raw_u16(bytes, 6) == w);
    CHECK(raw_u16(bytes, 8) == h);
    CHECK(bytes[14] == 0);  // RealData
    // Writer rule: padding byte 15 is written as 0.
    CHECK(bytes[15] == 0);
    CHECK(raw_u64(bytes, 16) ==
          plc1_payload_checksum(
              std::span<const std::uint8_t>(bytes.data() + 24,
                                            bytes.size() - 24)));

    // Read back: FIELD-WISE equality (INV-13: never memcmp the
    // struct or the padding byte).
    Plc1Tile back;
    const Plc1Status rstatus = read_plc1_file(path, back);
    CHECK(rstatus.ok);
    if (rstatus.ok) {
      CHECK(back.header.width == tile.header.width);
      CHECK(back.header.height == tile.header.height);
      std::uint32_t nodata_a = 0;
      std::uint32_t nodata_b = 0;
      std::memcpy(&nodata_a, &tile.header.nodata_value, 4);
      std::memcpy(&nodata_b, &back.header.nodata_value, 4);
      CHECK(nodata_a == nodata_b);  // f32 bit-pattern equality
      CHECK(back.header.provenance == tile.header.provenance);
      CHECK(back.provenance == tile.provenance);
      CHECK(back.heights.size() == tile.heights.size());
      CHECK(back.materials.size() == tile.materials.size());
      bool heights_identical = back.heights.size() == tile.heights.size();
      for (std::size_t i = 0; heights_identical && i < tile.heights.size();
           ++i) {
        // Element-wise bit-pattern compare: exact float round-trip.
        std::uint32_t ba = 0;
        std::uint32_t bb = 0;
        std::memcpy(&ba, &tile.heights[i], 4);
        std::memcpy(&bb, &back.heights[i], 4);
        heights_identical = (ba == bb);
      }
      CHECK(heights_identical);
      CHECK(back.materials == tile.materials);
    }
  }

  // --- writer rejection paths ---
  {
    Plc1Tile bad = make_synthetic_tile(4, 4);
    bad.header.width = 0;
    const std::string path = (scratch / "bad_width.plc1").string();
    CHECK(write_plc1_file(path, bad).error == Plc1Error::InvalidGeometry);

    bad = make_synthetic_tile(4, 4);
    bad.heights.pop_back();
    CHECK(write_plc1_file(path, bad).error == Plc1Error::InvalidGeometry);

    bad = make_synthetic_tile(4, 4);
    bad.provenance = static_cast<Plc1Provenance>(3);
    CHECK(write_plc1_file(path, bad).error == Plc1Error::InvalidGeometry);
  }

  // --- corrupt-reject: matching error code, outputs untouched ---
  {
    const Plc1Tile tile = make_synthetic_tile(8, 6);
    const std::string path = (scratch / "corrupt_base.plc1").string();
    CHECK(write_plc1_file(path, tile).ok);
    const std::vector<std::uint8_t> good = read_whole_file(path);
    CHECK(good.size() == 24 + 48 * 5 + 1);

    auto write_corrupt = [&](const std::string& name,
                             std::vector<std::uint8_t> bytes,
                             Plc1Error expected) {
      const std::string cpath = (scratch / name).string();
      {
        std::ofstream f(cpath, std::ios::out | std::ios::binary);
        f.write(reinterpret_cast<const char*>(bytes.data()),
                static_cast<std::streamsize>(bytes.size()));
      }
      Plc1Tile sentinel;
      sentinel.header.width = 1234;  // recognizable prior content
      sentinel.heights.push_back(9.0f);
      const Plc1Status status = read_plc1_file(cpath, sentinel);
      CHECK(!status.ok);
      CHECK(status.error == expected);
      // Outputs untouched on rejection.
      CHECK(sentinel.header.width == 1234);
      CHECK(sentinel.heights.size() == 1);
    };

    std::vector<std::uint8_t> corrupt = good;
    corrupt[0] = static_cast<std::uint8_t>(corrupt[0] ^ 0xFFu);  // flip magic
    write_corrupt("corrupt_magic.plc1", corrupt, Plc1Error::BadMagic);

    corrupt = good;
    // Bump version 1 -> 2 (low byte of the version u16 at offset 4).
    corrupt[4] = static_cast<std::uint8_t>(corrupt[4] ^ 0x03u);
    write_corrupt("corrupt_version.plc1", corrupt,
                  Plc1Error::VersionMismatch);

    corrupt = good;
    corrupt.pop_back();  // truncate
    write_corrupt("corrupt_truncated.plc1", corrupt,
                  Plc1Error::InvalidGeometry);

    corrupt = good;
    // Corrupt a payload height byte (offset 30 is inside the
    // heights block, which starts at offset 24).
    corrupt[30] = static_cast<std::uint8_t>(corrupt[30] ^ 0xFFu);
    write_corrupt("corrupt_payload.plc1", corrupt,
                  Plc1Error::ChecksumMismatch);
  }

  // --- missing file reports IoError, outputs untouched ---
  {
    Plc1Tile sentinel;
    sentinel.header.width = 77;
    const Plc1Status status =
        read_plc1_file((scratch / "does_not_exist.plc1").string(),
                       sentinel);
    CHECK(!status.ok);
    CHECK(status.error == Plc1Error::IoError);
    CHECK(sentinel.header.width == 77);
  }

  std::error_code ec;
  fs::remove_all(scratch, ec);
}

// ---------------------------------------------------------------------------

int main(int argc, char** argv) {
  TestArgs args;
  if (!parse_args(argc, argv, args)) {
    return 2;
  }
  if (args.repo_root.empty()) {
    std::printf("usage: test_plc1 [suite] --repo-root <path>\n");
    return 2;
  }

  if (args.suite.empty() || args.suite == "plc1.golden") {
    suite_golden(args);
  }
  if (args.suite.empty() || args.suite == "plc1.roundtrip") {
    suite_roundtrip(args);
  }
  if (!args.suite.empty() && args.suite != "plc1.golden" &&
      args.suite != "plc1.roundtrip") {
    std::printf("unknown suite: %s\n", args.suite.c_str());
    return 2;
  }

  if (g_failures > 0) {
    std::printf("%s: FAILED (%d checks, %d failures)\n",
                args.suite.empty() ? "test_plc1" : args.suite.c_str(),
                g_checks, g_failures);
    return 1;
  }
  std::printf("%s: PASS (%d checks)\n",
              args.suite.empty() ? "test_plc1" : args.suite.c_str(),
              g_checks);
  return 0;
}