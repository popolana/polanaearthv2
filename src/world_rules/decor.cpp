// decor.cpp - decoration scatter primitives (Gate 04). Pure: no I/O,
// no threads, no allocation inside the primitives; bool + status/
// out-parameters; never throws.
#include "world_rules/decor.hpp"

#include <cmath>

#include "world_rules/lattice.hpp"

namespace polanaearth::world {

namespace {

// splitmix64 finalizer (mix constants cited in decor.hpp, rule 8).
constexpr std::uint64_t decor_mix(std::uint64_t z) noexcept {
  z += kDecorMixSeed;
  z = (z ^ (z >> 30)) * kDecorMixMultiplier1;
  z = (z ^ (z >> 27)) * kDecorMixMultiplier2;
  return z ^ (z >> 31);
}

}  // namespace

std::uint64_t decor_hash_u64(std::uint64_t x, std::uint64_t y,
                             std::uint64_t z) noexcept {
  std::uint64_t h = decor_mix(x);
  h = decor_mix(h ^ (decor_mix(y) + kDecorMixSeed));
  h = decor_mix(h ^ (decor_mix(z) + kDecorMixMultiplier1));
  return h;
}

DecorStatus decor_scatter_cell(const DecorScatterKey& key,
                               std::uint32_t kind_salt, double probability,
                               bool& out_scattered) {
  DecorStatus status;
  if (!decor_key_is_valid(key)) {
    status.error = DecorError::InvalidKey;
    return status;
  }
  if (!std::isfinite(probability) || probability < 0.0 ||
      probability > 1.0) {
    status.error = DecorError::InvalidProbability;
    return status;
  }
  // The ONE scatter decision rule (documented in decor.hpp):
  // global cell key -> base hash; fold the kind salt; threshold.
  const std::uint64_t tier_u64 =
      static_cast<std::uint64_t>(static_cast<std::int64_t>(key.tier));
  const std::uint64_t lon_u64 = static_cast<std::uint64_t>(key.lon_index);
  const std::uint64_t lat_u64 = static_cast<std::uint64_t>(key.lat_index);
  const std::uint64_t salt_u64 =
      static_cast<std::uint64_t>(kind_salt);
  const std::uint64_t base = decor_hash_u64(tier_u64, lon_u64, lat_u64);
  const std::uint64_t h = decor_hash_u64(base, salt_u64, kDecorMixSeed);
  out_scattered = decor_hash_uniform(h) < probability;
  status.ok = true;
  return status;
}

DecorStatus decor_cell_jitter(const DecorScatterKey& key, double& out_u,
                              double& out_v) {
  DecorStatus status;
  if (!decor_key_is_valid(key)) {
    status.error = DecorError::InvalidKey;
    return status;
  }
  // Distinct salts for the two components (documented rule):
  // u uses (base, 0, 1), v uses (base, 0, 2).
  const std::uint64_t tier_u64 =
      static_cast<std::uint64_t>(static_cast<std::int64_t>(key.tier));
  const std::uint64_t lon_u64 = static_cast<std::uint64_t>(key.lon_index);
  const std::uint64_t lat_u64 = static_cast<std::uint64_t>(key.lat_index);
  const std::uint64_t base = decor_hash_u64(tier_u64, lon_u64, lat_u64);
  out_u = decor_hash_uniform(decor_hash_u64(base, 0, 1));
  out_v = decor_hash_uniform(decor_hash_u64(base, 0, 2));
  status.ok = true;
  return status;
}

}  // namespace polanaearth::world