// geodetic.hpp - spherical geodetic coordinates on the mean sphere.
//
// v2 geodetic coordinates are spherical coordinates (lon_deg, lat_deg)
// on the mean sphere R = 6,371,000 m (C1); they are NOT ellipsoidal.
//
// Validation rules (the v1 bool + out-parameter pattern):
// - Non-finite lon_deg or lat_deg: reject.
// - |lat_deg| > kPoleSoftLimitDeg (89.9): reject (soft pole wall, ARCH
//   section 7; distinct from the 85.05112878 Mercator and 84.9 lattice
//   limits).
// - On any failure the out-parameter is left untouched.
// Longitude is wrapped to [-180, 180) by normalize_lon_deg(); conversion
// functions wrap internally.
#pragma once

#include "core_geo/earth.hpp"

namespace polanaearth::geo {

struct GeodeticPoint {
  double lon_deg = 0.0;
  double lat_deg = 0.0;
};

// Wrap longitude to [-180, 180). Non-finite input is returned unchanged
// (callers validate first).
double normalize_lon_deg(double lon_deg);

// True when both fields are finite and |lat_deg| <= kPoleSoftLimitDeg.
bool geodetic_is_valid(const GeodeticPoint& g);

// Great-circle distance in meters between two valid geodetic points
// (spherical law via atan2 of cross/dot of the unit vectors, which is
// numerically stable for small angles). Returns false (out untouched)
// when either point is invalid.
bool geodetic_great_circle_m(const GeodeticPoint& a, const GeodeticPoint& b,
                             double& out_m);

// Local east-north-up tangent-plane distance approximations derived from
// kMetersPerDegreeLat (INV-23): meters per degree of longitude at a given
// latitude uses the C2 one-reference-cos form cos(lat)/cos(45 deg).
double meters_per_degree_lon_at_lat(double lat_deg);

} // namespace polanaearth::geo