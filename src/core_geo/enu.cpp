#include "core_geo/enu.hpp"

#include <cmath>

namespace polanaearth::geo {

bool enu_frame_from_geodetic(const GeodeticPoint& g, EnuFrame& out) {
  EcefPoint origin;
  if (!ecef_from_geodetic_mean(g, origin)) {
    return false;
  }
  const double lon = normalize_lon_deg(g.lon_deg) * kDegToRad;
  const double lat = g.lat_deg * kDegToRad;
  const double sl = std::sin(lat);
  const double cl = std::cos(lat);
  EnuFrame f;
  f.origin = origin;
  f.east = {-std::sin(lon), std::cos(lon), 0.0};
  f.north = {-sl * std::cos(lon), -sl * std::sin(lon), cl};
  f.up = {cl * std::cos(lon), cl * std::sin(lon), sl};
  out = f;
  return true;
}

Vec3 enu_local_to_world_delta(const EnuFrame& frame, const Vec3& enu_delta) {
  return vec3_add(vec3_add(vec3_scale(frame.east, enu_delta.x),
                           vec3_scale(frame.north, enu_delta.y)),
                  vec3_scale(frame.up, enu_delta.z));
}

Vec3 enu_world_to_local_delta(const EnuFrame& frame, const Vec3& world_delta) {
  return {vec3_dot(frame.east, world_delta), vec3_dot(frame.north, world_delta),
          vec3_dot(frame.up, world_delta)};
}

bool enu_point_to_local(const EnuFrame& frame, const EcefPoint& p, Vec3& out) {
  if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) {
    return false;
  }
  const Vec3 delta = {p.x - frame.origin.x, p.y - frame.origin.y,
                      p.z - frame.origin.z};
  out = enu_world_to_local_delta(frame, delta);
  return true;
}

EcefPoint enu_local_to_point(const EnuFrame& frame, const Vec3& enu) {
  const Vec3 delta = enu_local_to_world_delta(frame, enu);
  return {frame.origin.x + delta.x, frame.origin.y + delta.y,
          frame.origin.z + delta.z};
}

} // namespace polanaearth::geo