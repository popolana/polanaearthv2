// version.hpp - single source for the gate/generator version constants.
// Per docs/ARCHITECTURE.md Q8/Q9: every on-disk artifact stamps a schema
// version and a GENERATOR_VERSION string; this header is the ONLY place
// they are defined. No other file may hardcode a copy.
#pragma once

namespace polanaearth::geo {

// Gate version of this source tree. Gate 01 = 1.
inline constexpr int kGateVersion = 1;

// Generator version string embedded in v2-native artifacts.
// Readers with a different value reject the file loudly (Q8), never guess.
inline constexpr const char* kGeneratorVersion = "v2-gate01";

} // namespace polanaearth::geo