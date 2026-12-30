// ecef.hpp - ECEF (Earth-Centered, Earth-Fixed) conversions on the mean
// sphere. Canonical planetary math is double (INV-01).
//
// ECEF axes: +X through (lat 0, lon 0), +Z through the north pole,
// +Y through (lat 0, lon 90).
//
// Conversion rules (v1 bool + out-parameter pattern):
// - Inputs must be finite; radius must be > 0.
// - Geodetic inputs additionally obey the geodetic_is_valid rules
//   (soft pole wall |lat| <= 89.9).
// - On any failure the out-parameter is left untouched.
#pragma once

#include "core_geo/geodetic.hpp"

namespace polanaearth::geo {

struct EcefPoint {
  double x = 0.0;
  double y = 0.0;
  double z = 0.0;
};

// Spherical geodetic -> ECEF at the given radius (meters).
bool ecef_from_geodetic(const GeodeticPoint& g, double radius_m, EcefPoint& out);

// Convenience overload on the mean sphere radius (C1).
bool ecef_from_geodetic_mean(const GeodeticPoint& g, EcefPoint& out);

// ECEF -> spherical geodetic at the given radius. The recovered
// latitude must satisfy the soft pole wall; a point whose latitude
// exceeds it is rejected (out untouched).
bool ecef_to_geodetic(const EcefPoint& p, double radius_m, GeodeticPoint& out);

// Convenience overload on the mean sphere radius (C1).
bool ecef_to_geodetic_mean(const EcefPoint& p, GeodeticPoint& out);

// Distance in meters between two ECEF points (chord length; fine for
// local frames, use geodetic_great_circle_m for global distances).
double ecef_distance_m(const EcefPoint& a, const EcefPoint& b);

} // namespace polanaearth::geo