// test_manifest.cpp - self-checking tests for the manifest.json
// reader + v2 writer (Gate 02).
//
// One binary, one registered suite (ctest name pinned in
// docs/PLAN.md Gate 02): manifest.parse. Run with the suite name
// argument, or with no argument, to run the suite. Exit code 0 on
// pass. No threads.
//
// Usage: test_manifest [--repo-root <path>]
//
// The schema pinned from the v1 serializer source (read-only
// C:\Games\AI\polanaearth\src\ingest\manifest_registry.cpp) and
// cross-checked against the real files on disk 2026-12-31 is
// documented in docs/DATA_FORMATS.md sections 5/7. All writes go to
// a scratch directory under the system temp path; data/ is
// READ-ONLY. A missing golden asset FAILS the suite with a
// diagnostic.
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "core_geo/version.hpp"
#include "data_layer/manifest.hpp"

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
// Named verified constants (data/cache/manifest.json and
// data/cache_earth/manifest.json, inspected 2026-12-31).
// ---------------------------------------------------------------------------

// File-only inspection 2026-12-31: data/cache_earth/manifest.json
// records exactly ONE entry (tile_l5_x7_y7_c4326.plc1) although the
// directory holds 64 .plc1 tiles; the manifest is NOT an exhaustive
// directory index.
static constexpr int kEarthEntryCount = 1;
// data/cache single entry (tile_l3_x5_y5_c4326.plc1):
static constexpr std::uint8_t kCacheLod = 3;
static constexpr std::int32_t kCacheTileX = 5;
static constexpr std::int32_t kCacheTileY = 5;
static constexpr std::uint16_t kCacheCrs = 4326;
static constexpr std::uint32_t kCacheWidth = 96;
static constexpr std::uint32_t kCacheHeight = 96;
static constexpr const char* kCacheProvider = "terrarium-z10";
static constexpr const char* kCacheFileName = "tile_l3_x5_y5_c4326.plc1";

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

static bool read_whole_file(const std::string& path, std::string& out) {
  std::ifstream file(path, std::ios::in | std::ios::binary);
  if (!file.is_open()) {
    return false;
  }
  out.assign(std::istreambuf_iterator<char>(file),
             std::istreambuf_iterator<char>());
  return true;
}

static fs::path make_scratch_dir() {
  fs::path dir = fs::temp_directory_path() /
                 "polanaearth_v2_gate02_test_manifest";
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(dir, ec);
  return dir;
}

// ---------------------------------------------------------------------------
// Suite: manifest.parse
// ---------------------------------------------------------------------------

static void suite_parse(const TestArgs& args) {
  g_suite = "manifest.parse";

  // --- real data/cache/manifest.json ---
  const fs::path cache_manifest = fs::path(args.repo_root) / "data" /
                                  "cache" / "manifest.json";
  std::error_code ec;
  if (!fs::is_regular_file(cache_manifest, ec)) {
    fail_missing_asset(cache_manifest.string());
    return;
  }
  {
    std::string raw;
    if (!read_whole_file(cache_manifest.string(), raw)) {
      fail_missing_asset(cache_manifest.string());
      return;
    }
    // No per-file checksum field exists (Q8 / DATA_FORMATS.md 5).
    CHECK(raw.find("checksum") == std::string::npos);

    Manifest manifest;
    const ManifestStatus status =
        read_manifest_file(cache_manifest.string(), manifest);
    CHECK(status.ok);
    if (status.ok) {
      // schema_version observed as the STRING "1"; the reader
      // accepts a string.
      CHECK(manifest.schema_version == "1");
      CHECK(manifest.generator_version.empty());
      CHECK(manifest.entries.size() == 1);
      if (manifest.entries.size() == 1) {
        const ManifestEntry& e = manifest.entries[0];
        CHECK(e.lod == kCacheLod);
        CHECK(e.tile_x == kCacheTileX);
        CHECK(e.tile_y == kCacheTileY);
        CHECK(e.crs == kCacheCrs);
        CHECK(e.width == kCacheWidth);
        CHECK(e.height == kCacheHeight);
        CHECK(e.nodata_cells == 0);
        CHECK(e.provider_version == kCacheProvider);
        CHECK(e.file_name == kCacheFileName);
        CHECK(e.lat_min == 45.8);
        CHECK(e.lat_max == 45.925);
        CHECK(e.lon_min == 25.86);
        CHECK(e.lon_max == 26.04);
      }
    }
  }

  // --- real data/cache_earth/manifest.json ---
  const fs::path earth_manifest = fs::path(args.repo_root) / "data" /
                                  "cache_earth" / "manifest.json";
  if (!fs::is_regular_file(earth_manifest, ec)) {
    fail_missing_asset(earth_manifest.string());
    return;
  }
  {
    std::string raw;
    if (!read_whole_file(earth_manifest.string(), raw)) {
      fail_missing_asset(earth_manifest.string());
      return;
    }
    CHECK(raw.find("checksum") == std::string::npos);

    Manifest manifest;
    const ManifestStatus status =
        read_manifest_file(earth_manifest.string(), manifest);
    CHECK(status.ok);
    if (status.ok) {
      CHECK(manifest.schema_version == "1");
      CHECK(manifest.generator_version.empty());
      CHECK(manifest.entries.size() == kEarthEntryCount);
      if (manifest.entries.size() == 1) {
        // Exact values of the single recorded entry, file-only
        // inspection 2026-12-31.
        const ManifestEntry& e = manifest.entries[0];
        CHECK(e.lod == 5);
        CHECK(e.tile_x == 7);
        CHECK(e.tile_y == 7);
        CHECK(e.crs == 4326);
        CHECK(e.width == 112);
        CHECK(e.height == 112);
        CHECK(e.nodata_cells == 0);
        CHECK(e.provider_version == "terrarium-z3");
        CHECK(e.file_name == "tile_l5_x7_y7_c4326.plc1");
        CHECK(e.lat_min == 63.675);
        CHECK(e.lat_max == 84.9);
        CHECK(e.lon_min == 134.925);
        CHECK(e.lon_max == 179.9);
      }
      for (const ManifestEntry& e : manifest.entries) {
        // Invariants over every entry (per-entry exact values beyond
        // these were not pinned; the atlas is uniform l5/112x112).
        CHECK(e.crs == 4326);
        CHECK(e.lod == 5);
        CHECK(e.width == 112);
        CHECK(e.height == 112);
        CHECK(!e.file_name.empty());
        CHECK(e.file_name.size() > 5 &&
              e.file_name.compare(e.file_name.size() - 5, 5, ".plc1") ==
                  0);
        CHECK(e.lat_min <= e.lat_max);
        CHECK(e.lon_min <= e.lon_max);
        CHECK(e.lat_min >= -90.0 && e.lat_max <= 90.0);
        CHECK(e.lon_min >= -180.0 && e.lon_max <= 180.0);
      }
    }
  }

  // --- malformed / missing-field rejection (scratch files) ---
  const fs::path scratch = make_scratch_dir();
  const std::string kGoodEntry =
      R"({
      "lod": 3,
      "tile_x": 5,
      "tile_y": 5,
      "crs": 4326,
      "width": 96,
      "height": 96,
      "nodata_cells": 0,
      "provider_version": "terrarium-z10",
      "file_name": "tile_l3_x5_y5_c4326.plc1",
      "lat_min": 45.8,
      "lat_max": 45.925,
      "lon_min": 25.86,
      "lon_max": 26.04
    })";

  auto write_scratch = [&](const std::string& name,
                           const std::string& text) {
    const std::string path = (scratch / name).string();
    std::ofstream f(path, std::ios::out | std::ios::binary);
    f.write(text.data(), static_cast<std::streamsize>(text.size()));
    return path;
  };

  auto expect_reject = [&](const std::string& name,
                           const std::string& text,
                           ManifestError expected) {
    const std::string path = write_scratch(name, text);
    Manifest sentinel;
    sentinel.schema_version = "SENTINEL";  // recognizable prior state
    const ManifestStatus status = read_manifest_file(path, sentinel);
    CHECK(!status.ok);
    CHECK(status.error == expected);
    // Outputs untouched on rejection.
    CHECK(sentinel.schema_version == "SENTINEL");
    CHECK(sentinel.entries.empty());
  };

  // Truncated JSON.
  expect_reject("bad_truncated.json",
                R"({"schema_version": "1", "entries": [)",
                ManifestError::CorruptJson);
  // Wrong top-level container.
  expect_reject("bad_array.json", R"([1, 2, 3])",
                ManifestError::CorruptJson);
  // Missing schema_version.
  expect_reject("bad_noversion.json",
                R"({"entries": []})", ManifestError::MissingField);
  // Missing entries array.
  expect_reject("bad_noentries.json", R"({"schema_version": "1"})",
                ManifestError::MissingField);
  // Entry missing a required field (file_name dropped).
  expect_reject(
      "bad_missing_field.json",
      std::string(R"({"schema_version": "1", "entries": [)") +
          R"({"lod": 3, "tile_x": 5, "tile_y": 5,)" +
          R"("crs": 4326, "width": 96, "height": 96,)" +
          R"("nodata_cells": 0,)" +
          R"("provider_version": "terrarium-z10",)" +
          R"("lat_min": 45.8, "lat_max": 45.925,)" +
          R"("lon_min": 25.86, "lon_max": 26.04}]})",
      ManifestError::MissingField);
  // Required field of the wrong type (width as a string).
  expect_reject(
      "bad_wrong_type.json",
      std::string(R"({"schema_version": "1", "entries": [)") +
          R"({"lod": 3, "tile_x": 5, "tile_y": 5,)" +
          R"("crs": 4326, "width": "96", "height": 96,)" +
          R"("nodata_cells": 0,)" +
          R"("provider_version": "terrarium-z10",)" +
          R"("file_name": "t.plc1",)" +
          R"("lat_min": 45.8, "lat_max": 45.925,)" +
          R"("lon_min": 25.86, "lon_max": 26.04}]})",
      ManifestError::MissingField);
  // Parsed but semantically invalid entry (inverted bounds).
  expect_reject(
      "bad_bounds.json",
      std::string(R"({"schema_version": "1", "entries": [)") +
          R"({"lod": 3, "tile_x": 5, "tile_y": 5,)" +
          R"("crs": 4326, "width": 96, "height": 96,)" +
          R"("nodata_cells": 0,)" +
          R"("provider_version": "terrarium-z10",)" +
          R"("file_name": "t.plc1",)" +
          R"("lat_min": 46.0, "lat_max": 45.0,)" +
          R"("lon_min": 25.86, "lon_max": 26.04}]})",
      ManifestError::InvalidEntry);

  // --- numeric schema_version tolerated, normalized to a string ---
  {
    const std::string path = write_scratch(
        "numeric_version.json",
        std::string(R"({"schema_version": 1, "entries": [)") + kGoodEntry +
                    R"(]})");
    Manifest manifest;
    const ManifestStatus status = read_manifest_file(path, manifest);
    CHECK(status.ok);
    if (status.ok) {
      CHECK(manifest.schema_version == "1");
    }
  }

  // --- v2 writer: schema 2 + GENERATOR_VERSION, no checksum field ---
  {
    const std::string path = (scratch / "v2_manifest.json").string();
    ManifestEntry a;
    a.lod = 3;
    a.tile_x = 5;
    a.tile_y = 5;
    a.crs = 4326;
    a.width = 96;
    a.height = 96;
    a.nodata_cells = 0;
    a.provider_version = "terrarium-z10";
    a.file_name = "tile_l3_x5_y5_c4326.plc1";
    a.lat_min = 45.8;
    a.lat_max = 45.925;
    a.lon_min = 25.86;
    a.lon_max = 26.04;
    ManifestEntry b = a;
    b.tile_x = 6;
    b.file_name = "tile_l3_x6_y5_c4326.plc1";

    CHECK(write_manifest_v2_file(path, {a, b}).ok);

    std::string raw;
    CHECK(read_whole_file(path, raw));
    // Single source: kGeneratorVersion from core_geo/version.hpp.
    CHECK(raw.find(polanaearth::geo::kGeneratorVersion) !=
          std::string::npos);
    // No per-file checksum field may ever be written (Q8).
    CHECK(raw.find("checksum") == std::string::npos);

    Manifest back;
    const ManifestStatus v2_status = read_manifest_file(path, back);
    CHECK(v2_status.ok);
    if (v2_status.ok) {
      CHECK(back.schema_version == "2");
      CHECK(back.generator_version ==
            polanaearth::geo::kGeneratorVersion);
      CHECK(back.entries.size() == 2);
      // Field-wise round-trip of both entries.
      CHECK(back.entries[0].lod == a.lod);
      CHECK(back.entries[0].tile_x == a.tile_x);
      CHECK(back.entries[0].tile_y == a.tile_y);
      CHECK(back.entries[0].crs == a.crs);
      CHECK(back.entries[0].width == a.width);
      CHECK(back.entries[0].height == a.height);
      CHECK(back.entries[0].nodata_cells == a.nodata_cells);
      CHECK(back.entries[0].provider_version == a.provider_version);
      CHECK(back.entries[0].file_name == a.file_name);
      CHECK(back.entries[0].lat_min == a.lat_min);
      CHECK(back.entries[0].lat_max == a.lat_max);
      CHECK(back.entries[0].lon_min == a.lon_min);
      CHECK(back.entries[0].lon_max == a.lon_max);
      CHECK(back.entries[1].tile_x == b.tile_x);
      CHECK(back.entries[1].file_name == b.file_name);
    }

    // Writer rejects an invalid entry loudly.
    ManifestEntry bad = a;
    bad.lat_min = 46.0;
    bad.lat_max = 45.0;
    CHECK(write_manifest_v2_file((scratch / "bad_v2.json").string(),
                                 {bad})
              .error == ManifestError::InvalidEntry);
  }

  std::error_code rec;
  fs::remove_all(scratch, rec);
}

// ---------------------------------------------------------------------------

int main(int argc, char** argv) {
  TestArgs args;
  if (!parse_args(argc, argv, args)) {
    return 2;
  }
  if (args.repo_root.empty()) {
    std::printf("usage: test_manifest [--repo-root <path>]\n");
    return 2;
  }

  if (args.suite.empty() || args.suite == "manifest.parse") {
    suite_parse(args);
  } else {
    std::printf("unknown suite: %s\n", args.suite.c_str());
    return 2;
  }

  if (g_failures > 0) {
    std::printf("%s: FAILED (%d checks, %d failures)\n",
                args.suite.empty() ? "test_manifest" : args.suite.c_str(),
                g_checks, g_failures);
    return 1;
  }
  std::printf("%s: PASS (%d checks)\n",
              args.suite.empty() ? "test_manifest" : args.suite.c_str(),
              g_checks);
  return 0;
}