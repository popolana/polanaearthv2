// test_plb1.cpp - self-checking tests for the .plb1 biome mask codec
// (Gate 02).
//
// One binary, two registered suites (ctest names pinned in
// docs/PLAN.md Gate 02): plb1.roundtrip, plb1.layout. Run with a
// suite name argument to run one suite, or with no argument to run
// every registered suite. Exit code 0 on pass. No threads.
//
// Usage: test_plb1 [suite] [--repo-root <path>]
//
// Row-0-south proof strategy (documented per the Gate 02 prompt):
// (a) the v1 serializer source (read-only
//     C:\Games\AI\polanaearth\src\biome\biome_mask.hpp, lines 42-43)
//     pins row 0 = south edge (lat_min), column 0 = west edge
//     (lon_min);
// (b) the synthetic orientation test below proves THIS reader/writer
//     pair implements exactly that index mapping (row 0 <-> lat_min);
// (c) against the real data/cache/biome_grid_l3_c4326.plb1 the
//     assertable on-disk evidence is structural: exact header
//     layout, exact file size, sane bound ordering, lod/crs_tag
//     consistency with the data/cache manifest, and a payload that
//     is a valid biome class map. The real grid has NO assertable
//     north-south asymmetric feature (verified 2026-12-31: BareRock
//     and Water pixels spread across all row bands), so no geographic
//     orientation is fabricated here - the format contract plus the
//     v1 serializer citation is the orientation authority.
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "data_layer/manifest.hpp"
#include "data_layer/plb1.hpp"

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
// Named verified constants (data/cache/biome_grid_l3_c4326.plb1,
// file-only inspection 2026-12-31).
// ---------------------------------------------------------------------------

static constexpr std::size_t kGridFileSize = 1048632;  // 56 + 1024*1024
static constexpr std::uint32_t kGridWidth = 1024;
static constexpr std::uint32_t kGridHeight = 1024;
static constexpr double kGridLatMin = 45.175;
static constexpr double kGridLatMax = 45.925;
static constexpr double kGridLonMin = 24.96;
static constexpr double kGridLonMax = 26.04;
// data/cache manifest entry for tile_l3_x5_y5_c4326.plc1 (same scan).
static constexpr std::uint8_t kManifestLod = 3;
static constexpr std::uint16_t kManifestCrs = 4326;
static constexpr double kManifestLatMin = 45.8;
static constexpr double kManifestLatMax = 45.925;
static constexpr double kManifestLonMin = 25.86;
static constexpr double kManifestLonMax = 26.04;
// Classes present in the real grid per the 2026-12-31 scan; the
// observed set is exactly {Water, Forest, Grassland, BareRock,
// WetlandMoss}.
static constexpr std::uint8_t kObservedClasses[] = {1, 2, 4, 5, 7};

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

static fs::path make_scratch_dir() {
  fs::path dir = fs::temp_directory_path() /
                 "polanaearth_v2_gate02_test_plb1";
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(dir, ec);
  return dir;
}

static std::uint32_t raw_u32(const std::vector<std::uint8_t>& b,
                             std::size_t off) {
  return static_cast<std::uint32_t>(b[off]) |
         (static_cast<std::uint32_t>(b[off + 1]) << 8) |
         (static_cast<std::uint32_t>(b[off + 2]) << 16) |
         (static_cast<std::uint32_t>(b[off + 3]) << 24);
}

static double raw_f64(const std::vector<std::uint8_t>& b, std::size_t off) {
  std::uint64_t bits = 0;
  for (int shift = 0; shift < 64; shift += 8) {
    bits |= static_cast<std::uint64_t>(b[off + shift / 8]) << shift;
  }
  double value = 0.0;
  std::memcpy(&value, &bits, sizeof(value));
  return value;
}

// ---------------------------------------------------------------------------
// Suite: plb1.layout
// ---------------------------------------------------------------------------

static void suite_layout(const TestArgs& args) {
  g_suite = "plb1.layout";

  const fs::path grid = fs::path(args.repo_root) / "data" / "cache" /
                        "biome_grid_l3_c4326.plb1";
  std::error_code ec;
  if (!fs::is_regular_file(grid, ec)) {
    fail_missing_asset(grid.string());
    return;
  }
  const std::vector<std::uint8_t> bytes = read_whole_file(grid.string());
  CHECK(bytes.size() == kGridFileSize);
  if (bytes.size() != kGridFileSize) {
    return;
  }

  // First 12 bytes per DATA_FORMATS.md section 3: 50 4c 42 31 |
  // 01 00 00 00 | 03 00 00 00. The .plb1 on-disk bytes DO spell
  // "PLB1" (opposite of the .plc1 asymmetry); still compared as the
  // u32 VALUE 0x31424C50.
  CHECK(bytes[0] == 0x50 && bytes[1] == 0x4C && bytes[2] == 0x42 &&
        bytes[3] == 0x31);
  CHECK(raw_u32(bytes, 0) == 0x31424C50u);
  CHECK(raw_u32(bytes, 4) == 1);  // version u32 = 1
  CHECK(raw_u32(bytes, 8) == 3);  // lod u32 = 3
  CHECK(raw_u32(bytes, 12) == 4326u);  // crs_tag u32
  CHECK(raw_u32(bytes, 16) == kGridWidth);
  CHECK(raw_u32(bytes, 20) == kGridHeight);

  // Bound fields (f64 at offsets 24/32/40/48), verified on disk
  // 2026-12-31, and sane ordering.
  const double lat_min = raw_f64(bytes, 24);
  const double lat_max = raw_f64(bytes, 32);
  const double lon_min = raw_f64(bytes, 40);
  const double lon_max = raw_f64(bytes, 48);
  CHECK(lat_min == kGridLatMin);
  CHECK(lat_max == kGridLatMax);
  CHECK(lon_min == kGridLonMin);
  CHECK(lon_max == kGridLonMax);
  CHECK(lat_min < lat_max);
  CHECK(lon_min < lon_max);
  CHECK(lat_min >= -90.0 && lat_max <= 90.0);
  CHECK(lon_min >= -180.0 && lon_max <= 180.0);

  // lod/crs_tag consistent with the data/cache manifest entry for
  // the l3 tile in this cache dir, and the grid extent CONTAINS the
  // manifest tile extent (cross-check of the two artifacts).
  const fs::path manifest_path = fs::path(args.repo_root) / "data" /
                                 "cache" / "manifest.json";
  Manifest manifest;
  const ManifestStatus mstatus = read_manifest_file(manifest_path.string(),
                                                    manifest);
  CHECK(mstatus.ok);
  if (mstatus.ok) {
    bool found = false;
    for (const ManifestEntry& entry : manifest.entries) {
      if (entry.file_name == "tile_l3_x5_y5_c4326.plc1") {
        found = true;
        CHECK(entry.lod == kManifestLod);
        CHECK(entry.crs == kManifestCrs);
        CHECK(entry.lat_min == kManifestLatMin);
        CHECK(entry.lat_max == kManifestLatMax);
        CHECK(entry.lon_min == kManifestLonMin);
        CHECK(entry.lon_max == kManifestLonMax);
        CHECK(raw_u32(bytes, 8) == entry.lod);
        CHECK(raw_u32(bytes, 12) == entry.crs);
        CHECK(lat_min <= entry.lat_min);
        CHECK(entry.lat_max <= lat_max);
        CHECK(lon_min <= entry.lon_min);
        CHECK(entry.lon_max <= lon_max);
      }
    }
    CHECK(found);
  }

  // Payload is a valid biome class map: every byte in 0..7 and the
  // observed class set matches the 2026-12-31 scan exactly.
  bool all_bytes_valid = true;
  bool classes_present[8] = {false};
  for (std::size_t i = 56; i < bytes.size(); ++i) {
    const std::uint8_t c = bytes[i];
    if (c > 7) {
      all_bytes_valid = false;
      break;
    }
    classes_present[c] = true;
  }
  CHECK(all_bytes_valid);
  bool set_matches = true;
  for (std::uint8_t c = 0; c < 8; ++c) {
    bool expected = false;
    for (const std::uint8_t observed : kObservedClasses) {
      expected = expected || (observed == c);
    }
    if (classes_present[c] != expected) {
      set_matches = false;
    }
  }
  CHECK(set_matches);

  // The library reader decodes the same file with matching fields.
  Plb1Mask mask;
  const Plb1Status status = read_plb1_file(grid.string(), mask);
  CHECK(status.ok);
  if (status.ok) {
    CHECK(mask.header.width == kGridWidth);
    CHECK(mask.header.height == kGridHeight);
    CHECK(mask.header.lod == 3);
    CHECK(mask.header.crs_tag == 4326u);
    CHECK(mask.header.lat_min == lat_min);
    CHECK(mask.classes.size() == 1024u * 1024u);
  }
}

// ---------------------------------------------------------------------------
// Suite: plb1.roundtrip
// ---------------------------------------------------------------------------

static Plb1Mask make_synthetic_mask() {
  // 33x17 with an asymmetric orientation pattern: row 0 (the SOUTH
  // edge, lat_min) is Water; the last row (north edge, lat_max) is
  // SnowIce; the interior is Forest. Round-tripping this pattern and
  // reading it back with row-0 indexing proves the reader maps row 0
  // to lat_min exactly as the v1 serializer defines.
  Plb1Mask mask;
  mask.header.lod = 3;
  mask.header.crs_tag = 4326;
  mask.header.width = 33;
  mask.header.height = 17;
  mask.header.lat_min = 45.0;
  mask.header.lat_max = 45.5;
  mask.header.lon_min = 25.0;
  mask.header.lon_max = 25.5;
  mask.classes.assign(33u * 17u, static_cast<std::uint8_t>(BiomeClass::Forest));
  for (std::uint32_t col = 0; col < 33; ++col) {
    mask.classes[col] = static_cast<std::uint8_t>(BiomeClass::Water);
    mask.classes[(16u * 33u) + col] =
        static_cast<std::uint8_t>(BiomeClass::SnowIce);
  }
  return mask;
}

static void suite_roundtrip(const TestArgs& args) {
  g_suite = "plb1.roundtrip";
  (void)args;

  const fs::path scratch = make_scratch_dir();
  const std::string path = (scratch / "synthetic.plb1").string();

  const Plb1Mask mask = make_synthetic_mask();
  const Plb1Status wstatus = write_plb1_file(path, mask);
  CHECK(wstatus.ok);
  if (wstatus.ok) {
    const std::vector<std::uint8_t> bytes = read_whole_file(path);
    CHECK(bytes.size() == 56 + 33u * 17u);
    CHECK(raw_u32(bytes, 0) == 0x31424C50u);
    CHECK(raw_u32(bytes, 4) == 1);
    CHECK(raw_u32(bytes, 16) == 33);
    CHECK(raw_u32(bytes, 20) == 17);

    Plb1Mask back;
    const Plb1Status rstatus = read_plb1_file(path, back);
    CHECK(rstatus.ok);
    if (rstatus.ok) {
      // Field-wise header equality (INV-13 discipline).
      CHECK(back.header.lod == mask.header.lod);
      CHECK(back.header.crs_tag == mask.header.crs_tag);
      CHECK(back.header.width == mask.header.width);
      CHECK(back.header.height == mask.header.height);
      CHECK(back.header.lat_min == mask.header.lat_min);
      CHECK(back.header.lat_max == mask.header.lat_max);
      CHECK(back.header.lon_min == mask.header.lon_min);
      CHECK(back.header.lon_max == mask.header.lon_max);
      CHECK(back.classes == mask.classes);
      // Orientation preserved: row 0 stays Water (south edge).
      bool row0_water = true;
      for (std::uint32_t col = 0; col < 33; ++col) {
        row0_water = row0_water &&
                     back.classes[col] ==
                         static_cast<std::uint8_t>(BiomeClass::Water);
      }
      CHECK(row0_water);
    }
  }

  // --- writer rejection paths ---
  {
    Plb1Mask bad = make_synthetic_mask();
    bad.header.width = 0;
    CHECK(write_plb1_file((scratch / "bad_w.plb1").string(), bad).error ==
          Plb1Error::InvalidGeometry);

    bad = make_synthetic_mask();
    bad.header.width = 0xFFFFFFFFu;  // huge/corrupt dimension
    CHECK(write_plb1_file((scratch / "bad_big.plb1").string(), bad)
              .error == Plb1Error::InvalidGeometry);

    bad = make_synthetic_mask();
    bad.header.lat_min = 46.0;  // inverted bounds
    CHECK(write_plb1_file((scratch / "bad_bounds.plb1").string(), bad)
              .error == Plb1Error::InvalidBounds);

    bad = make_synthetic_mask();
    bad.classes.pop_back();
    CHECK(write_plb1_file((scratch / "bad_size.plb1").string(), bad)
              .error == Plb1Error::InvalidGeometry);
  }

  // --- corrupt-reject: matching error code, outputs untouched ---
  {
    const std::string base = (scratch / "corrupt_base.plb1").string();
    CHECK(write_plb1_file(base, mask).ok);
    const std::vector<std::uint8_t> good = read_whole_file(base);

    auto write_corrupt = [&](const std::string& name,
                             std::vector<std::uint8_t> bytes,
                             Plb1Error expected) {
      const std::string cpath = (scratch / name).string();
      {
        std::ofstream f(cpath, std::ios::out | std::ios::binary);
        f.write(reinterpret_cast<const char*>(bytes.data()),
                static_cast<std::streamsize>(bytes.size()));
      }
      Plb1Mask sentinel;
      sentinel.header.width = 999;  // recognizable prior content
      const Plb1Status status = read_plb1_file(cpath, sentinel);
      CHECK(!status.ok);
      CHECK(status.error == expected);
      CHECK(sentinel.header.width == 999);  // outputs untouched
    };

    std::vector<std::uint8_t> corrupt = good;
    corrupt[0] = static_cast<std::uint8_t>(corrupt[0] ^ 0xFFu);
    write_corrupt("corrupt_magic.plb1", corrupt, Plb1Error::BadMagic);

    corrupt = good;
    corrupt[4] = static_cast<std::uint8_t>(corrupt[4] ^ 0xFFu);
    write_corrupt("corrupt_version.plb1", corrupt,
                  Plb1Error::VersionMismatch);

    corrupt = good;
    corrupt.pop_back();
    write_corrupt("corrupt_truncated.plb1", corrupt,
                  Plb1Error::InvalidGeometry);

    // lat_min := 100.0 (> 90 and above lat_max) at offset 24 ->
    // InvalidBounds. Deterministic bit pattern via memcpy.
    corrupt.assign(good.begin(), good.end());
    const double big_lat = 100.0;
    std::uint64_t big_bits = 0;
    std::memcpy(&big_bits, &big_lat, sizeof(big_bits));
    for (int i = 0; i < 8; ++i) {
      corrupt[24 + i] =
          static_cast<std::uint8_t>((big_bits >> (i * 8)) & 0xFFu);
    }
    write_corrupt("corrupt_bounds.plb1", corrupt, Plb1Error::InvalidBounds);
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
    std::printf("usage: test_plb1 [suite] --repo-root <path>\n");
    return 2;
  }

  if (args.suite.empty() || args.suite == "plb1.layout") {
    suite_layout(args);
  }
  if (args.suite.empty() || args.suite == "plb1.roundtrip") {
    suite_roundtrip(args);
  }
  if (!args.suite.empty() && args.suite != "plb1.layout" &&
      args.suite != "plb1.roundtrip") {
    std::printf("unknown suite: %s\n", args.suite.c_str());
    return 2;
  }

  if (g_failures > 0) {
    std::printf("%s: FAILED (%d checks, %d failures)\n",
                args.suite.empty() ? "test_plb1" : args.suite.c_str(),
                g_checks, g_failures);
    return 1;
  }
  std::printf("%s: PASS (%d checks)\n",
              args.suite.empty() ? "test_plb1" : args.suite.c_str(),
              g_checks);
  return 0;
}