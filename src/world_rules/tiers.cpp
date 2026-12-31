// tiers.cpp - player-anchored tier bands (Gate 04, Q1). Pure: no I/O,
// no threads; bool + status/out-parameters; out-parameters left
// untouched on failure; never throws.
#include "world_rules/tiers.hpp"

#include <cmath>

#include "core_geo/geodetic.hpp"

namespace polanaearth::world {

bool tier_anchor_is_valid(const PlayerAnchor& anchor) noexcept {
  if (!std::isfinite(anchor.lon_deg) || !std::isfinite(anchor.lat_deg)) {
    return false;
  }
  return std::fabs(anchor.lat_deg) <= geo::kPoleSoftLimitDeg;
}

TierStatus tier_band_index(double dist_m, std::int32_t& out_band) {
  TierStatus status;
  if (!std::isfinite(dist_m) || dist_m < 0.0) {
    status.error = TierError::InvalidDistance;
    return status;
  }
  // floor(dist / width): half-open intervals (distance exactly
  // k * width -> band k); dist >= 0 is validated above.
  std::int64_t band = static_cast<std::int64_t>(
      std::floor(dist_m / kTierBandWidthM));
  if (band < 0) {
    band = 0;
  }
  if (band > static_cast<std::int64_t>(kTierCount - 1)) {
    band = kTierCount - 1;
  }
  out_band = static_cast<std::int32_t>(band);
  status.ok = true;
  return status;
}

TierStatus tier_of_cell(const PlayerAnchor& anchor, const LatticeCell& cell,
                        TierAssignment& out) {
  TierStatus status;
  if (!tier_anchor_is_valid(anchor)) {
    status.error = TierError::InvalidAnchor;
    return status;
  }
  if (!lattice_cell_is_valid(cell)) {
    status.error = TierError::InvalidCell;
    return status;
  }
  geo::GeodeticPoint center;
  const LatticeStatus center_status =
      lattice_cell_center_lonlat(cell, center);
  if (center_status.has_error()) {
    status.error = center_status.error == LatticeError::PoleWallExceeded
                       ? TierError::PoleWallExceeded
                       : TierError::InvalidCell;
    return status;
  }
  const geo::GeodeticPoint anchor_point = {anchor.lon_deg, anchor.lat_deg};
  double dist_m = 0.0;
  if (!geo::geodetic_great_circle_m(anchor_point, center, dist_m)) {
    status.error = TierError::InvalidDistance;
    return status;
  }
  std::int32_t band = 0;
  const TierStatus band_status = tier_band_index(dist_m, band);
  if (band_status.has_error()) {
    status.error = band_status.error;
    return status;
  }
  out.band = band;
  out.tier = band;  // identity mapping (documented tier rule)
  status.ok = true;
  return status;
}

TierStatus tier_cell_of(std::int32_t tier, const LatticeCell& cell0,
                        LatticeCell& out_cell) {
  TierStatus status;
  if (tier < 0 || tier >= kTierCount) {
    status.error = TierError::InvalidTier;
    return status;
  }
  if (!lattice_cell_is_valid(cell0)) {
    status.error = TierError::InvalidCell;
    return status;
  }
  const std::int64_t stride = 1LL << tier;  // power-of-two, phase-locked
  LatticeCell cell;
  cell.lon_index = lattice_floor_div_i64(cell0.lon_index, stride);
  cell.lat_index = lattice_floor_div_i64(cell0.lat_index, stride);
  if (!lattice_cell_is_valid(cell)) {
    status.error = TierError::InvalidCell;
    return status;
  }
  out_cell = cell;
  status.ok = true;
  return status;
}

TierStatus tier_cell_width_deg(std::int32_t tier, double& out_width_deg) {
  TierStatus status;
  if (tier < 0 || tier >= kTierCount) {
    status.error = TierError::InvalidTier;
    return status;
  }
  out_width_deg = kLatticeCellDeg * static_cast<double>(1LL << tier);
  status.ok = true;
  return status;
}

}  // namespace polanaearth::world