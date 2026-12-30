#include "core_geo/geodetic.hpp"

#include <cmath>

#include "core_geo/math.hpp"

namespace polanaearth::geo {

double normalize_lon_deg(double lon_deg) {
  if (!std::isfinite(lon_deg)) {
    return lon_deg;
  }
  double lon = std::fmod(lon_deg, 360.0);
  if (lon >= 180.0) {
    lon -= 360.0;
  } else if (lon < -180.0) {
    lon += 360.0;
  }
  return lon;
}

bool geodetic_is_valid(const GeodeticPoint& g) {
  if (!std::isfinite(g.lon_deg) || !std::isfinite(g.lat_deg)) {
    return false;
  }
  return std::fabs(g.lat_deg) <= kPoleSoftLimitDeg;
}

bool geodetic_great_circle_m(const GeodeticPoint& a, const GeodeticPoint& b,
                             double& out_m) {
  if (!geodetic_is_valid(a) || !geodetic_is_valid(b)) {
    return false;
  }
  const double la = a.lat_deg * kDegToRad;
  const double lo = a.lon_deg * kDegToRad;
  const double lb = b.lat_deg * kDegToRad;
  const double lob = b.lon_deg * kDegToRad;
  const Vec3 ua = {std::cos(la) * std::cos(lo), std::cos(la) * std::sin(lo),
                   std::sin(la)};
  const Vec3 ub = {std::cos(lb) * std::cos(lob), std::cos(lb) * std::sin(lob),
                   std::sin(lb)};
  const double dot = vec3_dot(ua, ub);
  const Vec3 cr = vec3_cross(ua, ub);
  const double angle = std::atan2(vec3_length(cr), dot);
  out_m = kEarthMeanRadiusM * angle;
  return true;
}

double meters_per_degree_lon_at_lat(double lat_deg) {
  // C2 one-reference-cos form: physical width scales as cos(lat)/cos(45).
  const double c = std::cos(lat_deg * kDegToRad) / std::cos(kReferenceLatDeg * kDegToRad);
  return kMetersPerDegreeLat * c;
}

} // namespace polanaearth::geo