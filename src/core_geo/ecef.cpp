#include "core_geo/ecef.hpp"

#include <cmath>

#include "core_geo/math.hpp"

namespace polanaearth::geo {

bool ecef_from_geodetic(const GeodeticPoint& g, double radius_m, EcefPoint& out) {
  if (!std::isfinite(radius_m) || !(radius_m > 0.0)) {
    return false;
  }
  if (!geodetic_is_valid(g)) {
    return false;
  }
  const double lon = normalize_lon_deg(g.lon_deg) * kDegToRad;
  const double lat = g.lat_deg * kDegToRad;
  const double cl = std::cos(lat);
  out.x = radius_m * cl * std::cos(lon);
  out.y = radius_m * cl * std::sin(lon);
  out.z = radius_m * std::sin(lat);
  return true;
}

bool ecef_from_geodetic_mean(const GeodeticPoint& g, EcefPoint& out) {
  return ecef_from_geodetic(g, kEarthMeanRadiusM, out);
}

bool ecef_to_geodetic(const EcefPoint& p, double radius_m, GeodeticPoint& out) {
  if (!std::isfinite(radius_m) || !(radius_m > 0.0)) {
    return false;
  }
  if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) {
    return false;
  }
  const double r = std::sqrt(vec3_length_sq({p.x, p.y, p.z}));
  if (!(r > 0.0)) {
    return false;
  }
  GeodeticPoint g;
  g.lat_deg = std::asin(p.z / r) * kRadToDeg;
  g.lon_deg = std::atan2(p.y, p.x) * kRadToDeg;
  // Soft pole wall: a point beyond the wall is rejected, not clamped,
  // so callers can never silently inherit a clamped latitude.
  if (!geodetic_is_valid(g)) {
    return false;
  }
  g.lon_deg = normalize_lon_deg(g.lon_deg);
  out = g;
  return true;
}

bool ecef_to_geodetic_mean(const EcefPoint& p, GeodeticPoint& out) {
  return ecef_to_geodetic(p, kEarthMeanRadiusM, out);
}

double ecef_distance_m(const EcefPoint& a, const EcefPoint& b) {
  const Vec3 d = {b.x - a.x, b.y - a.y, b.z - a.z};
  return vec3_length(d);
}

} // namespace polanaearth::geo