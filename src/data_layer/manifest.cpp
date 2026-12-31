// manifest.cpp - manifest.json reader + v2 writer (Gate 02).
// Schema pinned in docs/DATA_FORMATS.md sections 5/7. Self-contained
// minimal JSON parser (no third-party dependency of any kind).
#include "data_layer/manifest.hpp"

#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <utility>

#include "core_geo/version.hpp"
#include "data_layer/atomic_file.hpp"

namespace polanaearth::data {
namespace {

constexpr ManifestStatus ok_status() noexcept {
  return ManifestStatus{true, ManifestError::None};
}

constexpr ManifestStatus error_status(ManifestError error) noexcept {
  return ManifestStatus{false, error};
}

// ---------------------------------------------------------------------------
// Minimal JSON DOM
// ---------------------------------------------------------------------------

struct JsonValue {
  enum class Type : std::uint8_t {
    Null,
    Bool,
    Number,
    String,
    Array,
    Object,
  };

  Type type = Type::Null;
  bool bool_value = false;
  double number_value = 0.0;
  std::string string_value;
  std::vector<JsonValue> array_value;
  std::vector<std::pair<std::string, JsonValue>> object_value;

  const JsonValue* find(const std::string& key) const {
    for (const auto& kv : object_value) {
      if (kv.first == key) {
        return &kv.second;
      }
    }
    return nullptr;
  }
};

class JsonParser {
 public:
  explicit JsonParser(const std::string& text) noexcept
      : text_(text), pos_(0) {}

  bool parse(JsonValue& out) noexcept {
    skip_whitespace();
    if (!parse_value(out)) {
      return false;
    }
    skip_whitespace();
    return pos_ == text_.size();
  }

 private:
  const std::string& text_;
  std::size_t pos_;

  void skip_whitespace() noexcept {
    while (pos_ < text_.size()) {
      const char c = text_[pos_];
      if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
        ++pos_;
      } else {
        break;
      }
    }
  }

  bool parse_value(JsonValue& out) noexcept {
    if (pos_ >= text_.size()) {
      return false;
    }
    const char c = text_[pos_];
    switch (c) {
      case '{': return parse_object(out);
      case '[': return parse_array(out);
      case '"': return parse_string(out);
      case 't': return parse_literal(out, "true", JsonValue::Type::Bool, true);
      case 'f':
        return parse_literal(out, "false", JsonValue::Type::Bool, false);
      case 'n':
        return parse_literal(out, "null", JsonValue::Type::Null, false);
      default: return parse_number(out);
    }
  }

  bool parse_literal(JsonValue& out, const char* lit, JsonValue::Type type,
                     bool bool_val) noexcept {
    const std::size_t len = std::char_traits<char>::length(lit);
    if (text_.compare(pos_, len, lit) != 0) {
      return false;
    }
    pos_ += len;
    out.type = type;
    out.bool_value = bool_val;
    return true;
  }

  bool parse_number(JsonValue& out) noexcept {
    const std::size_t start = pos_;
    if (pos_ < text_.size() && (text_[pos_] == '-' || text_[pos_] == '+')) {
      ++pos_;
    }
    bool has_digits = false;
    while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') {
      ++pos_;
      has_digits = true;
    }
    if (pos_ < text_.size() && text_[pos_] == '.') {
      ++pos_;
      while (pos_ < text_.size() && text_[pos_] >= '0' &&
             text_[pos_] <= '9') {
        ++pos_;
        has_digits = true;
      }
    }
    if (has_digits && pos_ < text_.size() && (text_[pos_] == 'e' ||
                                              text_[pos_] == 'E')) {
      ++pos_;
      if (pos_ < text_.size() && (text_[pos_] == '-' || text_[pos_] == '+')) {
        ++pos_;
      }
      while (pos_ < text_.size() && text_[pos_] >= '0' &&
             text_[pos_] <= '9') {
        ++pos_;
      }
    }
    if (!has_digits) {
      pos_ = start;
      return false;
    }
    out.type = JsonValue::Type::Number;
    out.number_value =
        std::strtod(text_.substr(start, pos_ - start).c_str(), nullptr);
    return true;
  }

  bool parse_string(JsonValue& out) noexcept {
    if (pos_ >= text_.size() || text_[pos_] != '"') {
      return false;
    }
    ++pos_;
    std::string raw;
    while (pos_ < text_.size()) {
      const char c = text_[pos_];
      if (c == '"') {
        ++pos_;
        out.type = JsonValue::Type::String;
        out.string_value = json_unescape(raw);
        return true;
      }
      if (c == '\\') {
        raw.push_back(c);
        ++pos_;
        if (pos_ >= text_.size()) {
          return false;
        }
        raw.push_back(text_[pos_]);
        ++pos_;
        continue;
      }
      raw.push_back(c);
      ++pos_;
    }
    return false;
  }

  bool parse_array(JsonValue& out) noexcept {
    ++pos_;
    out.type = JsonValue::Type::Array;
    skip_whitespace();
    if (pos_ < text_.size() && text_[pos_] == ']') {
      ++pos_;
      return true;
    }
    while (true) {
      JsonValue item;
      if (!parse_value(item)) {
        return false;
      }
      out.array_value.push_back(std::move(item));
      skip_whitespace();
      if (pos_ >= text_.size()) {
        return false;
      }
      if (text_[pos_] == ',') {
        ++pos_;
        skip_whitespace();
        continue;
      }
      if (text_[pos_] == ']') {
        ++pos_;
        return true;
      }
      return false;
    }
  }

  bool parse_object(JsonValue& out) noexcept {
    ++pos_;
    out.type = JsonValue::Type::Object;
    skip_whitespace();
    if (pos_ < text_.size() && text_[pos_] == '}') {
      ++pos_;
      return true;
    }
    while (true) {
      skip_whitespace();
      JsonValue key;
      if (!parse_string(key)) {
        return false;
      }
      skip_whitespace();
      if (pos_ >= text_.size() || text_[pos_] != ':') {
        return false;
      }
      ++pos_;
      skip_whitespace();
      JsonValue val;
      if (!parse_value(val)) {
        return false;
      }
      out.object_value.emplace_back(std::move(key.string_value),
                                    std::move(val));
      skip_whitespace();
      if (pos_ >= text_.size()) {
        return false;
      }
      if (text_[pos_] == ',') {
        ++pos_;
        continue;
      }
      if (text_[pos_] == '}') {
        ++pos_;
        return true;
      }
      return false;
    }
  }

  static std::string json_unescape(const std::string& value) {
    std::string out;
    out.reserve(value.size());
    for (std::size_t i = 0; i < value.size(); ++i) {
      if (value[i] == '\\' && i + 1 < value.size()) {
        ++i;
        switch (value[i]) {
          case '"': out.push_back('"'); break;
          case '\\': out.push_back('\\'); break;
          case '/': out.push_back('/'); break;
          case 'n': out.push_back('\n'); break;
          case 'r': out.push_back('\r'); break;
          case 't': out.push_back('\t'); break;
          case 'u': {
            if (i + 4 < value.size()) {
              const std::string hex = value.substr(i + 1, 4);
              unsigned long cp = 0;
              const char* b = hex.c_str();
              const auto r = std::from_chars(b, b + 4, cp, 16);
              if (r.ec == std::errc{} && cp < 128) {
                out.push_back(static_cast<char>(cp));
              } else {
                // Non-ASCII escape: keep the document lossless by
                // storing a literal '?' placeholder (v1 behavior).
                out.push_back('?');
              }
              i += 4;
            } else {
              out.push_back('u');
            }
            break;
          }
          default:
            out.push_back('\\');
            out.push_back(value[i]);
            break;
        }
      } else {
        out.push_back(value[i]);
      }
    }
    return out;
  }
};

// ---------------------------------------------------------------------------
// DOM field extractors (strict types, v1-identical range checks)
// ---------------------------------------------------------------------------

bool get_uint(const JsonValue& obj, const std::string& key,
              std::uint64_t& out) {
  const JsonValue* v = obj.find(key);
  if (!v || v->type != JsonValue::Type::Number) {
    return false;
  }
  if (v->number_value < 0.0) {
    return false;
  }
  out = static_cast<std::uint64_t>(v->number_value);
  return true;
}

bool get_int(const JsonValue& obj, const std::string& key,
             std::int64_t& out) {
  const JsonValue* v = obj.find(key);
  if (!v || v->type != JsonValue::Type::Number) {
    return false;
  }
  out = static_cast<std::int64_t>(v->number_value);
  return true;
}

bool get_double(const JsonValue& obj, const std::string& key,
                double& out) {
  const JsonValue* v = obj.find(key);
  if (!v || v->type != JsonValue::Type::Number) {
    return false;
  }
  out = v->number_value;
  return true;
}

bool get_string(const JsonValue& obj, const std::string& key,
                std::string& out) {
  const JsonValue* v = obj.find(key);
  if (!v || v->type != JsonValue::Type::String) {
    return false;
  }
  out = v->string_value;
  return true;
}

// Distinguishes "field absent or wrong type" (MissingField) from a
// successfully extracted value; range failures map to InvalidEntry at
// the caller via the returned sentinel.
bool extract_entry(const JsonValue& obj, ManifestEntry& out,
                   bool& range_ok) {
  std::uint64_t u64 = 0;
  std::int64_t i64 = 0;
  double dbl = 0.0;
  std::string str;
  range_ok = true;

  if (!get_uint(obj, "lod", u64)) return false;
  if (u64 > 255u) range_ok = false;
  out.lod = static_cast<std::uint8_t>(u64);

  if (!get_int(obj, "tile_x", i64)) return false;
  if (i64 < -2147483648LL || i64 > 2147483647LL) range_ok = false;
  out.tile_x = static_cast<std::int32_t>(i64);

  if (!get_int(obj, "tile_y", i64)) return false;
  if (i64 < -2147483648LL || i64 > 2147483647LL) range_ok = false;
  out.tile_y = static_cast<std::int32_t>(i64);

  if (!get_uint(obj, "crs", u64)) return false;
  if (u64 > 65535u) range_ok = false;
  out.crs = static_cast<std::uint16_t>(u64);

  if (!get_uint(obj, "width", u64)) return false;
  if (u64 > 0xFFFFFFFFu) range_ok = false;
  out.width = static_cast<std::uint32_t>(u64);

  if (!get_uint(obj, "height", u64)) return false;
  if (u64 > 0xFFFFFFFFu) range_ok = false;
  out.height = static_cast<std::uint32_t>(u64);

  if (!get_uint(obj, "nodata_cells", u64)) return false;
  out.nodata_cells = u64;

  if (!get_string(obj, "provider_version", str)) return false;
  out.provider_version = str;

  if (!get_string(obj, "file_name", str)) return false;
  out.file_name = str;

  if (!get_double(obj, "lat_min", dbl)) return false;
  out.lat_min = dbl;
  if (!get_double(obj, "lat_max", dbl)) return false;
  out.lat_max = dbl;
  if (!get_double(obj, "lon_min", dbl)) return false;
  out.lon_min = dbl;
  if (!get_double(obj, "lon_max", dbl)) return false;
  out.lon_max = dbl;
  return true;
}

// Entry semantic validation, v1-identical rules.
bool validate_entry(const ManifestEntry& e) noexcept {
  if (e.width == 0u || e.height == 0u) {
    return false;
  }
  if (e.file_name.empty()) {
    return false;
  }
  if (e.lat_min > e.lat_max || e.lon_min > e.lon_max) {
    return false;
  }
  if (e.lat_min < -90.0 || e.lat_max > 90.0) {
    return false;
  }
  if (e.lon_min < -180.0 || e.lon_max > 180.0) {
    return false;
  }
  return true;
}

// ---------------------------------------------------------------------------
// v2 serialization
// ---------------------------------------------------------------------------

std::string json_escape(const std::string& value) {
  std::string out;
  out.reserve(value.size() + 8);
  for (const char c : value) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default: out.push_back(c); break;
    }
  }
  return out;
}

std::string format_double(double value) {
  char buf[64];
  const int n = std::snprintf(buf, sizeof(buf), "%.10g", value);
  if (n <= 0) {
    return "0";
  }
  return std::string(buf, static_cast<std::size_t>(n));
}

std::string entry_to_json(const ManifestEntry& e) {
  std::string s;
  s.reserve(320);
  s += "    {\n";
  s += "      \"lod\": " + std::to_string(static_cast<unsigned>(e.lod)) + ",\n";
  s += "      \"tile_x\": " + std::to_string(e.tile_x) + ",\n";
  s += "      \"tile_y\": " + std::to_string(e.tile_y) + ",\n";
  s += "      \"crs\": " + std::to_string(static_cast<unsigned>(e.crs)) + ",\n";
  s += "      \"width\": " + std::to_string(e.width) + ",\n";
  s += "      \"height\": " + std::to_string(e.height) + ",\n";
  s += "      \"nodata_cells\": " + std::to_string(e.nodata_cells) + ",\n";
  s += "      \"provider_version\": \"" + json_escape(e.provider_version) +
       "\",\n";
  s += "      \"file_name\": \"" + json_escape(e.file_name) + "\",\n";
  s += "      \"lat_min\": " + format_double(e.lat_min) + ",\n";
  s += "      \"lat_max\": " + format_double(e.lat_max) + ",\n";
  s += "      \"lon_min\": " + format_double(e.lon_min) + ",\n";
  s += "      \"lon_max\": " + format_double(e.lon_max) + "\n";
  s += "    }";
  return s;
}

std::string build_manifest_v2_json(const std::vector<ManifestEntry>& entries) {
  std::string s;
  s.reserve(256 + entries.size() * 350);
  // schema_version "2" + GENERATOR_VERSION (single source:
  // core_geo/version.hpp). NO per-file checksum field exists (Q8).
  s += "{\n";
  s += "  \"schema_version\": \"2\",\n";
  s += "  \"generator_version\": \"" +
       std::string(polanaearth::geo::kGeneratorVersion) + "\",\n";
  s += "  \"entries\": [\n";
  for (std::size_t i = 0; i < entries.size(); ++i) {
    s += entry_to_json(entries[i]);
    if (i + 1 < entries.size()) {
      s += ",";
    }
    s += "\n";
  }
  s += "  ]\n";
  s += "}\n";
  return s;
}

bool read_whole_file(const std::string& path, std::string& out_text) {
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
  out_text.assign(static_cast<std::size_t>(size), '\0');
  if (size > 0) {
    file.read(out_text.data(), size);
    if (!file.good() && !file.eof()) {
      return false;
    }
  }
  file.close();
  return true;
}

}  // namespace

ManifestStatus read_manifest_file(const std::string& path, Manifest& out) {
  // Outputs are untouched on failure: everything is built locally and
  // assigned to out only on success.
  Manifest manifest;
  std::string text;
  if (!read_whole_file(path, text)) {
    return error_status(ManifestError::IoError);
  }

  JsonValue root;
  JsonParser parser(text);
  if (!parser.parse(root) || root.type != JsonValue::Type::Object) {
    return error_status(ManifestError::CorruptJson);
  }

  // schema_version: required. v1 files carry the STRING "1"; a JSON
  // number is tolerated and normalized to its decimal string.
  const JsonValue* sv = root.find("schema_version");
  if (!sv) {
    return error_status(ManifestError::MissingField);
  }
  if (sv->type == JsonValue::Type::String) {
    manifest.schema_version = sv->string_value;
  } else if (sv->type == JsonValue::Type::Number) {
    manifest.schema_version = format_double(sv->number_value);
  } else {
    return error_status(ManifestError::MissingField);
  }

  // generator_version: optional (absent in v1 files).
  const JsonValue* gv = root.find("generator_version");
  if (gv) {
    if (gv->type != JsonValue::Type::String) {
      return error_status(ManifestError::MissingField);
    }
    manifest.generator_version = gv->string_value;
  }

  // entries: required array of objects.
  const JsonValue* entries_node = root.find("entries");
  if (!entries_node || entries_node->type != JsonValue::Type::Array) {
    return error_status(ManifestError::MissingField);
  }

  manifest.entries.reserve(entries_node->array_value.size());
  for (const JsonValue& item : entries_node->array_value) {
    if (item.type != JsonValue::Type::Object) {
      return error_status(ManifestError::CorruptJson);
    }
    ManifestEntry entry;
    bool range_ok = true;
    if (!extract_entry(item, entry, range_ok)) {
      return error_status(ManifestError::MissingField);
    }
    if (!range_ok || !validate_entry(entry)) {
      return error_status(ManifestError::InvalidEntry);
    }
    manifest.entries.push_back(std::move(entry));
  }

  out = std::move(manifest);
  return ok_status();
}

ManifestStatus write_manifest_v2_file(const std::string& path,
                                      const std::vector<ManifestEntry>& entries) {
  for (const ManifestEntry& e : entries) {
    if (!validate_entry(e)) {
      return error_status(ManifestError::InvalidEntry);
    }
  }

  const std::string json = build_manifest_v2_json(entries);
  const AtomicWriteResult result =
      atomic_write_bytes(path, json.data(), json.size());
  if (!result.ok) {
    return error_status(ManifestError::IoError);
  }
  return ok_status();
}

}  // namespace polanaearth::data