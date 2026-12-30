// repo_ascii_scan - repo-wide ASCII/BOM byte scanner (INV-24, Gate 01).
//
// Scans every text file under the repo root. Allowed bytes: 0x09 (tab),
// 0x0A (LF), 0x0D (CR), 0x20-0x7E (printable ASCII). A UTF-8 BOM
// (EF BB BF) at file start is an error. The first offending file and
// byte offset are reported per violation; exit code 0 when clean,
// 1 on violation, 2 on usage/IO error. No threads.
//
// Skipped directories: .git, build, runs, logs, .loop, .qwen, data
// (gitignored build output and binary asset trees). Skipped by
// extension: known binary formats. A NUL byte inside the first 8 KiB
// also classifies a file as binary and skips it.
//
// --include-untracked: the scan is filesystem-based and therefore
// already covers untracked (newly created) files; the flag is accepted
// for runner compatibility and documented as a no-op.
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

namespace {

namespace fs = std::filesystem;

struct Options {
  std::string repo_root;
  bool include_untracked = false;
};

bool parse_args(int argc, char** argv, Options& opt) {
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--repo-root") == 0 && i + 1 < argc) {
      opt.repo_root = argv[++i];
    } else if (std::strcmp(argv[i], "--include-untracked") == 0) {
      opt.include_untracked = true; // documented no-op (see header)
    } else {
      std::printf("unknown or incomplete argument: %s\n", argv[i]);
      return false;
    }
  }
  if (opt.repo_root.empty()) {
    std::printf("usage: repo_ascii_scan --repo-root <path> [--include-untracked]\n");
    return false;
  }
  return true;
}

bool is_binary_extension(const std::string& name) {
  static const char* kBinaryExts[] = {
      ".png",  ".jpg",  ".jpeg", ".bmp",   ".gif", ".ico", ".webp",
      ".exe",  ".dll",  ".lib",  ".pdb",   ".ilk", ".obj", ".exp",
      ".zip",  ".gz",   ".7z",   ".rar",   ".pdf", ".ppm", ".pgm",
      ".pnm",  ".plc1", ".plb1", ".f32",   ".dat", ".bin",
  };
  const size_t dot = name.find_last_of('.');
  if (dot == std::string::npos) {
    return false;
  }
  const std::string ext = name.substr(dot);
  for (const char* e : kBinaryExts) {
    if (_stricmp(ext.c_str(), e) == 0) {
      return true;
    }
  }
  return false;
}

bool is_skipped_directory(const std::string& name) {
  static const char* kSkip[] = {".git",   "build", "runs",  "logs",
                                ".loop",  ".qwen", "data",  "node_modules",
                                ".vs",    "out"};
  for (const char* s : kSkip) {
    if (_stricmp(name.c_str(), s) == 0) {
      return true;
    }
  }
  return false;
}

// Binary sniff: a NUL byte in the first 8 KiB classifies the file as
// binary. Returns false (not binary) when the file cannot be opened;
// scan_file reports open failures.
bool has_nul_sniff(const std::string& path) {
  FILE* f = nullptr;
  if (fopen_s(&f, path.c_str(), "rb") != 0 || f == nullptr) {
    return false;
  }
  unsigned char buf[512];
  bool binary = false;
  size_t remaining = 8192;
  while (remaining > 0 && !binary) {
    const size_t want = remaining < sizeof(buf) ? remaining : sizeof(buf);
    const size_t n = std::fread(buf, 1, want, f);
    if (n == 0) {
      break;
    }
    for (size_t i = 0; i < n; ++i) {
      if (buf[i] == 0x00) {
        binary = true;
        break;
      }
    }
    remaining -= n;
  }
  std::fclose(f);
  return binary;
}

bool has_bom(const std::string& path) {
  FILE* f = nullptr;
  if (fopen_s(&f, path.c_str(), "rb") != 0 || f == nullptr) {
    return false; // scan_file reports open failures
  }
  unsigned char head[3] = {0, 0, 0};
  const size_t n = std::fread(head, 1, 3, f);
  std::fclose(f);
  return n == 3 && head[0] == 0xEF && head[1] == 0xBB && head[2] == 0xBF;
}

// Scan one file byte-by-byte. Returns true on success; on failure sets
// off/len and fills detail with the violation description.
bool scan_file(const std::string& path, long long& off_out, std::string& detail) {
  FILE* f = nullptr;
  if (fopen_s(&f, path.c_str(), "rb") != 0 || f == nullptr) {
    detail = "cannot open";
    return false;
  }
  unsigned char buf[4096];
  long long offset = 0;
  bool done = false;
  while (!done) {
    const size_t n = std::fread(buf, 1, sizeof(buf), f);
    if (n == 0) {
      if (std::feof(f)) {
        done = true;
      } else {
        detail = "read error";
        std::fclose(f);
        return false;
      }
    }
    for (size_t i = 0; i < n; ++i) {
      const unsigned char c = buf[i];
      if (c == 0x09 || c == 0x0A || c == 0x0D || (c >= 0x20 && c <= 0x7E)) {
        continue;
      }
      off_out = offset + static_cast<long long>(i);
      char hex[8];
      std::snprintf(hex, sizeof(hex), "%02X", c);
      detail = std::string("byte 0x") + hex;
      std::fclose(f);
      return false;
    }
    offset += static_cast<long long>(n);
  }
  std::fclose(f);
  return true;
}

// Recursive walk. Returns true when the whole tree is clean.
bool walk(const fs::path& dir, int& file_count) {
  std::error_code ec;
  fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec);
  if (ec) {
    std::printf("IO ERROR: cannot open directory %s\n", dir.string().c_str());
    return false;
  }
  bool clean = true;
  for (const fs::directory_entry& entry : it) {
    const fs::path p = entry.path();
    const std::string name = p.filename().string();
    if (is_skipped_directory(name)) {
      continue;
    }
    std::error_code eec;
    if (entry.is_directory(eec)) {
      clean = walk(p, file_count) && clean;
      continue;
    }
    const std::string full = p.string();
    if (is_binary_extension(name) || has_nul_sniff(full)) {
      continue;
    }
    ++file_count;
    if (has_bom(full)) {
      std::printf("BOM VIOLATION: %s (UTF-8 BOM EF BB BF at offset 0)\n",
                  full.c_str());
      clean = false;
      continue;
    }
    long long off = 0;
    std::string detail;
    if (!scan_file(full, off, detail)) {
      std::printf("ASCII VIOLATION: %s offset %lld: %s\n", full.c_str(), off,
                  detail.c_str());
      clean = false;
    }
  }
  return clean;
}

} // namespace

int main(int argc, char** argv) {
  Options opt;
  if (!parse_args(argc, argv, opt)) {
    return 2;
  }
  int file_count = 0;
  const bool clean = walk(fs::path(opt.repo_root), file_count);
  if (!clean) {
    std::printf("repo_ascii_scan: FAILED\n");
    return 1;
  }
  std::printf("repo_ascii_scan: clean (%d text files scanned%s)\n", file_count,
              opt.include_untracked ? ", include-untracked" : "");
  return 0;
}