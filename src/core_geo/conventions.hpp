// conventions.hpp - the ONE pitch/heading convention (INV-21).
//
// v2 convention (locked):
// - pitch_deg: 0 = horizon, +89 = zenith soft wall, -89 = nadir soft
//   wall. Positive pitch looks UP.
// - yaw_deg: heading; 0 = north, increasing toward east (clockwise seen
//   from above). Yaw is an angle, never a clamped wall.
//
// Legacy input convention (v2 DESIGN constant for input boundaries, not
// a quoted v1 fact): legacy pitch 0 = zenith, 90 = horizon, 180 =
// nadir; positive legacy pitch rotates DOWN from zenith.
//
// INV-21 rule: the legacy conversion is applied EXACTLY ONCE, at the
// input boundary (legacy_angles_to_view). No downstream code converts
// again; double conversion is a bug class, not a feature.
#pragma once

#include "core_geo/earth.hpp"
#include "core_geo/math.hpp"

namespace polanaearth::geo {

inline constexpr double kPitchHorizonDeg = 0.0;
inline constexpr double kPitchZenithWallDeg = 89.0;
inline constexpr double kPitchNadirWallDeg = -89.0;

// ULP-boundary tolerance for wall comparisons: asin(sin(89 deg)) can
// land 1 ULP past the wall; angles within this tolerance of a wall are
// accepted and clamped to it, never rejected.
inline constexpr double kPitchWallToleranceDeg = 1.0e-9;

struct ViewAngles {
  double pitch_deg = 0.0;
  double yaw_deg = 0.0;
};

// True when pitch is finite and within the soft walls
// [-89, +89] and yaw is finite.
bool view_angles_are_valid(const ViewAngles& a);

// Legacy pitch -> v2 pitch, applied exactly once at input boundaries.
// v2_pitch = 90 - legacy_pitch. Rejects (out untouched): non-finite
// input, and legacy values outside [1, 179] inclusive, because those
// map beyond the +/-89 soft walls (pole rejection).
bool legacy_pitch_to_v2(double legacy_pitch_deg, double& out_pitch_deg);

// v2 pitch -> legacy pitch (inverse of the above, same range rules).
bool v2_pitch_to_legacy(double v2_pitch_deg, double& out_legacy_deg);

// Boundary helper: legacy pitch + already-v2 yaw -> v2 ViewAngles with
// the legacy conversion applied EXACTLY ONCE. Rejects (out untouched)
// invalid legacy pitch or yaw.
bool legacy_angles_to_view(double legacy_pitch_deg, double yaw_deg,
                           ViewAngles& out);

// Wrap yaw into [0, 360). Non-finite input is returned unchanged
// (callers validate first).
double normalize_yaw_deg(double yaw_deg);

// Forward direction of a ViewAngles as a local ENU vector (east, north,
// up components). Pitch is expected within the soft walls; the result
// is unit length when the input is valid.
Vec3 view_forward_enu(const ViewAngles& a);

// Inverse: ENU forward vector -> ViewAngles. Rejects (out untouched)
// non-finite input and degenerate horizontal length (forward straight
// up/down, which the soft walls exclude anyway).
bool view_angles_from_forward_enu(const Vec3& forward_enu, ViewAngles& out);

// INV-23 derived-constant cross-check helper: compares a quoted
// meters-per-degree value against kMetersPerDegreeLat (derived from the
// mean radius, never hardcoded). On success sets abs_err and returns
// true; on failure or non-finite/positive-tolerance violation returns
// false with abs_err set to the measured absolute error.
bool crosscheck_meters_per_degree(double quoted_m_per_deg, double rel_tol,
                                  double& abs_err_out);

} // namespace polanaearth::geo