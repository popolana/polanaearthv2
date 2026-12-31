// decor.hpp - decoration scatter primitives (Gate 04; consumed by
// Gate 12 trees/boulders/tufts).
//
// World-stable hash lattice: every scatter decision is a pure
// function of the GLOBAL cell key (tier + absolute lattice indices)
// and a kind salt. Chunk-local keys are BANNED - the Gate 71 dedup
// class was local-vs-global key separation: a world-stable decision
// must be identical no matter which chunk or frame evaluates it.
// No stamping, no meshing, no materials here (Gate 12 owns those);
// this module provides the primitives ONLY.
//
// Pure module: no I/O, no threads, no allocation inside the
// primitives; bool + status/out-parameters; never throws.
#pragma once

#include <cstdint>

#include "world_rules/constants.hpp"
#include "world_rules/tiers.hpp"

namespace polanaearth::world {

// ---------------------------------------------------------------------------
// DESIGN constants (Gate 04; named + commented)
// ---------------------------------------------------------------------------

// Hash-mix constants: the splitmix64 finalizer constants (golden-
// ratio seed and its two derived odd multipliers). DESIGN constants:
// standard well-known mix constants, cited here per rule 8.
inline constexpr std::uint64_t kDecorMixSeed = 0x9E3779B97F4A7C15ULL;
inline constexpr std::uint64_t kDecorMixMultiplier1 = 0xBF58476D1CE4E5B9ULL;
inline constexpr std::uint64_t kDecorMixMultiplier2 = 0x94D049BB133111EBULL;

// Uniform extraction: the top 53 bits of a u64 hash scaled by 2^-53
// (exact in binary64). DESIGN constant.
inline constexpr double kDecorUniformScale = 1.0 / 9007199254740992.0;
inline constexpr std::uint64_t kDecorUniformShift = 11;

// The global scatter key: tier + ABSOLUTE lattice cell indices (the
// only key form; chunk-local keys are banned - Gate 71 class).
struct DecorScatterKey {
  std::int32_t tier = 0;
  std::int64_t lon_index = 0;
  std::int64_t lat_index = 0;
};

[[nodiscard]] constexpr bool operator==(const DecorScatterKey a,
                                        const DecorScatterKey b) noexcept {
  return a.tier == b.tier && a.lon_index == b.lon_index &&
         a.lat_index == b.lat_index;
}

enum class DecorError : std::uint8_t {
  None = 0,
  InvalidKey = 1,      // tier out of [0, kTierCount) or cell index
                       // outside the lattice grid
  InvalidProbability = 2,  // non-finite or outside [0, 1]
};

struct DecorStatus {
  bool ok = false;
  DecorError error = DecorError::None;

  [[nodiscard]] constexpr bool has_error() const noexcept { return !ok; }
};

// True when the key is a valid global scatter key.
[[nodiscard]] constexpr bool decor_key_is_valid(
    const DecorScatterKey key) noexcept {
  if (key.tier < 0 || key.tier >= kTierCount) {
    return false;
  }
  const LatticeCell cell = {key.lon_index, key.lat_index};
  return lattice_cell_is_valid(cell);
}

// World-stable 64-bit hash of three u64 inputs (splitmix64
// finalizer chain). Pure, deterministic, no allocation, no trig.
[[nodiscard]] std::uint64_t decor_hash_u64(std::uint64_t x, std::uint64_t y,
                                           std::uint64_t z) noexcept;

// Hash -> uniform [0, 1): (h >> 11) * 2^-53. Pure, deterministic.
[[nodiscard]] constexpr double decor_hash_uniform(
    std::uint64_t h) noexcept {
  return static_cast<double>(h >> kDecorUniformShift) * kDecorUniformScale;
}

// The scatter decision (the ONE rule): cell (key) receives a
// decoration of the given kind salt with probability p, decided by
// the world-stable threshold test u < p with u =
// decor_hash_uniform(decor_hash_u64(tier, lon_index, lat_index ^
// kind-mix)). Pure: the same key + salt + p always yields the same
// decision. Rejects (out untouched): InvalidKey, InvalidProbability.
[[nodiscard]] DecorStatus decor_scatter_cell(const DecorScatterKey& key,
                                             std::uint32_t kind_salt,
                                             double probability,
                                             bool& out_scattered);

// Deterministic within-cell jitter (u, v) in [0, 1)^2 for Gate 12
// placement: two uniform hashes with distinct salts. Pure. Rejects
// (out untouched): InvalidKey.
[[nodiscard]] DecorStatus decor_cell_jitter(const DecorScatterKey& key,
                                            double& out_u,
                                            double& out_v);

}  // namespace polanaearth::world