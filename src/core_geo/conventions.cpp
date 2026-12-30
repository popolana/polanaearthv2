#include "core_geo/conventions.hpp"

#include <cmath>

namespace polanaearth::geo {

bool view_angles_are_valid(const ViewAngles& a) {
  if (!std::isfinite(a.pitch_deg) || !std::isfinite(a.yaw_deg)) {
    return false;
  }
  return a.pitch_deg >= kPitchNadirWallDeg && a.pitch_deg <= kPitchZenithWallDeg;
}

bool legacy_pitch_to_v2(double legacy_pitch_deg, double& out_pitch_deg) {
  if (!std::isfinite(legacy_pitch_deg)) {
    return false;
  }
  // Legacy 0 = zenith, 180 = nadir. Values outside [1, 179] map beyond
  // the +/-89 soft walls: pole rejection, out untouched.
  if (legacy_pitch_deg < 1.0 || legacy_pitch_deg > 179.0) {
    return false;
  }
  out_pitch_deg = 90.0 - legacy_pitch_deg;
  return true;
}

bool v2_pitch_to_legacy(double v2_pitch_deg, double& out_legacy_deg) {
  if (!std::isfinite(v2_pitch_deg)) {
    return false;
  }
  if (v2_pitch_deg < kPitchNadirWallDeg || v2_pitch_deg > kPitchZenithWallDeg) {
    return false;
  }
  out_legacy_deg = 90.0 - v2_pitch_deg;
  return true;
}

bool legacy_angles_to_view(double legacy_pitch_deg, double yaw_deg,
                           ViewAngles& out) {
  if (!std::isfinite(yaw_deg)) {
    return false;
  }
  double pitch = 0.0;
  if (!legacy_pitch_to_v2(legacy_pitch_deg, pitch)) {
    return false;
  }
  ViewAngles v;
  v.pitch_deg = pitch;
  v.yaw_deg = yaw_deg;
  if (!view_angles_are_valid(v)) {
    return false;
  }
  out = v;
  return true;
}

double normalize_yaw_deg(double yaw_deg) {
  if (!std::isfinite(yaw_deg)) {
    return yaw_deg;
  }
  double y = std::fmod(yaw_deg, 360.0);
  if (y < 0.0) {
    y += 360.0;
  }
  return y;
}

Vec3 view_forward_enu(const ViewAngles& a) {
  const double p = a.pitch_deg * kDegToRad;
  const double y = a.yaw_deg * kDegToRad;
  const double cp = std::cos(p);
  return {std::sin(y) * cp, std::cos(y) * cp, std::sin(p)};
}

bool view_angles_from_forward_enu(const Vec3& forward_enu, ViewAngles& out) {
  if (!std::isfinite(forward_enu.x) || !std::isfinite(forward_enu.y) ||
      !std::isfinite(forward_enu.z)) {
    return false;
  }
  const double horizontal = std::hypot(forward_enu.x, forward_enu.y);
  if (!(horizontal > kMathTinyLength)) {
    // Straight up/down: excluded by the soft walls, not clamped.
    return false;
  }
  ViewAngles v;
  v.pitch_deg = std::asin(forward_enu.z) * kRadToDeg;
  v.yaw_deg = std::atan2(forward_enu.x, forward_enu.y) * kRadToDeg;
  // ULP-boundary class: asin(sin(89 deg)) can land 1 ULP past the wall.
  // Accept within kPitchWallToleranceDeg and clamp to the wall; reject
  // only when genuinely outside (out stays untouched).
  if (v.pitch_deg > kPitchZenithWallDeg + kPitchWallToleranceDeg ||
      v.pitch_deg < kPitchNadirWallDeg - kPitchWallToleranceDeg) {
    return false;
  }
  if (v.pitch_deg > kPitchZenithWallDeg) {
    v.pitch_deg = kPitchZenithWallDeg;
  } else if (v.pitch_deg < kPitchNadirWallDeg) {
    v.pitch_deg = kPitchNadirWallDeg;
  }
  if (!view_angles_are_valid(v)) {
    return false;
  }
  out = v;
  return true;
}

bool crosscheck_meters_per_degree(double quoted_m_per_deg, double rel_tol,
                                  double& abs_err_out) {
  if (!std::isfinite(quoted_m_per_deg) || !std::isfinite(rel_tol) ||
      !(rel_tol > 0.0)) {
    abs_err_out = -1.0;
    return false;
  }
  abs_err_out = std::fabs(quoted_m_per_deg - kMetersPerDegreeLat);
  return abs_err_out <= rel_tol * kMetersPerDegreeLat;
}

} // namespace polanaearth::geo