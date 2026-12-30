// earth.hpp - Earth model constants for core_geo.
//
// C1 (docs/ARCHITECTURE.md): ALL v2 geometry uses a MEAN SPHERE with
// R = 6,371,000 m. This constant is a mean sphere radius and is NEVER a
// WGS84 ellipsoid radius; v2 geodetic coordinates are spherical
// coordinates on this same sphere. No other planetary constants exist
// here.
#pragma once

namespace polanaearth::geo {

// MEAN SPHERE radius in meters. NOT a WGS84 value (C1).
inline constexpr double kEarthMeanRadiusM = 6371000.0;

inline constexpr double kPi = 3.14159265358979323846;
inline constexpr double kDegToRad = kPi / 180.0;
inline constexpr double kRadToDeg = 180.0 / kPi;

// Soft pole wall for core_geo (ENU / camera / walk), per the Phase 0.5
// addendum in ARCHITECTURE.md section 7. Distinct on purpose from the
// Web Mercator DEM clamp (85.05112878 deg) and the voxel lattice /
// atlas bound (84.9 deg); those three limits are never conflated.
inline constexpr double kPoleSoftLimitDeg = 89.9;

// C2: ONE global fixed reference latitude for cos-based cell-width
// derivation. cos(45 deg) at EVERY latitude, every tier, every anchor.
inline constexpr double kReferenceLatDeg = 45.0;

// Derived constant (INV-23): meters per degree of latitude on the mean
// sphere. DERIVED from kEarthMeanRadiusM, never hardcoded elsewhere.
inline constexpr double kMetersPerDegreeLat =
    2.0 * kPi * kEarthMeanRadiusM / 360.0;

double degrees_to_radians(double deg);
double radians_to_degrees(double rad);

} // namespace polanaearth::geo