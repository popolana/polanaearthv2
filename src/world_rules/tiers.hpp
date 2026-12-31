// tiers.hpp - player-anchored tier bands (Gate 04, Q1).
//
// Q1 (ARCHITECTURE.md): TIER BANDS are anchored to the PLAYER actor
// (walk/fly position), NEVER to the render camera. Band assignment is
// a pure function of (player anchor, cell), recomputed at FRAME
// BOUNDARIES ONLY; between recomputations the assignment is frozen.
// The bounded staleness residual (INV-22): a cell's band can be at
// most one reassignment interval stale relative to the player motion
// since the last frame boundary - a bounded, documented residual, not
// a correctness class. Render-camera anchoring is BANNED: it created
// the build-time vs query-time divergence class and the corridor-
// carve complexity in v1 (v1 lesson 5); the player anchor is the ONE
// authority for build-time tier and query-time tier (INV-03).
//
// The band-intersection tier rule (the ONE rule, INV-02/INV-03):
//   1. cell center via the ONE lattice center expression (lattice.hpp);
//   2. great-circle distance from the anchor to the center (core_geo
//      geodetic_great_circle_m - great-circle METERS for band
//      distances, C2; the C2-scaled physical cell width is an address-
//      space notion and is never used for band distances);
//   3. band = floor(dist / kTierBandWidthM), half-open intervals: a
//      point at distance exactly k * width belongs to band k
//      (deterministic tie-break); clamped to [0, kTierCount - 1]
//      (beyond the last ring: coarsest tier);
//   4. tier = band (identity mapping).
// The cell center intersects EXACTLY ONE band ring - that
// intersection is the tier rule; there is no second rule anywhere.
//
// Tier subdivision is phase-locked: tier-t angular cell width =
// kLatticeCellDeg * 2^t (power-of-two subdivision of the tier-0
// lattice; every tier-t boundary is an absolute multiple of
// kLatticeCellDeg, so tiers share ONE phase origin).
//
// Pure module: no I/O, no threads; bool + status/out-parameters;
// never throws.
#pragma once

#include <cstdint>

#include "world_rules/lattice.hpp"

namespace polanaearth::world {

// ---------------------------------------------------------------------------
// DESIGN constants (Gate 04; named + commented)
// ---------------------------------------------------------------------------

// Tier band width (m, great-circle): band k covers
// [k * kTierBandWidthM, (k + 1) * kTierBandWidthM) from the anchor.
inline constexpr double kTierBandWidthM = 2048.0;

// Number of tier bands / tiers (band k -> tier k, identity): tiers
// 0..kTierCount-1. kTierCount <= log2(kLatticeLonCellCount) keeps
// every tier subdivision an exact integer count (phase-locked wrap).
inline constexpr std::int32_t kTierCount = 8;

enum class TierError : std::uint8_t {
  None = 0,
  InvalidAnchor = 1,       // non-finite anchor or beyond soft pole wall
  InvalidCell = 2,         // hand-built cell index out of the grid
  PoleWallExceeded = 3,    // cell center beyond the 89.9 soft wall
  InvalidDistance = 4,     // non-finite or negative distance
  InvalidTier = 5,         // tier outside [0, kTierCount)
};

struct TierStatus {
  bool ok = false;
  TierError error = TierError::None;

  [[nodiscard]] constexpr bool has_error() const noexcept { return !ok; }
};

// The player anchor: walk/fly position (NOT the render camera - the
// camera anchor is banned, Q1 / v1 lesson 5). Bench defines a
// deterministic pose actor instead (ARCHITECTURE.md Q1).
struct PlayerAnchor {
  double lon_deg = 0.0;
  double lat_deg = 0.0;
};

struct TierAssignment {
  std::int32_t band = 0;
  std::int32_t tier = 0;
};

[[nodiscard]] constexpr bool operator==(const TierAssignment a,
                                        const TierAssignment b) noexcept {
  return a.band == b.band && a.tier == b.tier;
}

// True when the anchor is finite and |lat| <= geo::kPoleSoftLimitDeg
// (89.9 soft wall; the player may stand at the wall).
[[nodiscard]] bool tier_anchor_is_valid(const PlayerAnchor& anchor) noexcept;

// The band-index helper of the tier rule (pure): band = floor(dist /
// kTierBandWidthM), half-open intervals (distance exactly k * width
// -> band k), clamped to [0, kTierCount - 1]. Rejects (out
// untouched): non-finite or negative distance.
[[nodiscard]] TierStatus tier_band_index(double dist_m,
                                         std::int32_t& out_band);

// The band-intersection tier rule (the ONE rule): great-circle
// distance from the anchor to the cell center -> band -> tier.
// Pure: same (anchor, cell) always yields the same assignment.
// Rejects (out untouched): InvalidAnchor, InvalidCell,
// PoleWallExceeded (cell center beyond the soft wall).
[[nodiscard]] TierStatus tier_of_cell(const PlayerAnchor& anchor,
                                      const LatticeCell& cell,
                                      TierAssignment& out);

// The tier-t cell index covering tier-0 cell (lon_index, lat_index)
// (phase-locked power-of-two subdivision: tier-t cell k covers tier-0
// cells [k * 2^t, (k + 1) * 2^t) in lon; floor division in lat).
// Rejects (out untouched): InvalidTier, InvalidCell.
[[nodiscard]] TierStatus tier_cell_of(std::int32_t tier,
                                      const LatticeCell& cell0,
                                      LatticeCell& out_cell);

// The tier-t angular cell width (deg) = kLatticeCellDeg * 2^t
// (phase-locked: absolute multiples of kLatticeCellDeg at every
// tier). Rejects (out untouched): InvalidTier, NonFiniteInput
// (impossible for a valid tier, kept for the boundary discipline).
[[nodiscard]] TierStatus tier_cell_width_deg(std::int32_t tier,
                                             double& out_width_deg);

}  // namespace polanaearth::world