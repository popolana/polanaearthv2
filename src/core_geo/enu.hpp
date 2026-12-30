// enu.hpp - local East-North-Up tangent frames on the mean sphere.
//
// Frame construction is rejected (out untouched) for invalid geodetic
// input, in particular |lat| > kPoleSoftLimitDeg: the ENU basis would
// degenerate near the pole (camera barrel-roll class, ARCH section 7).
#pragma once

#include "core_geo/ecef.hpp"
#include "core_geo/math.hpp"

namespace polanaearth::geo {

struct EnuFrame {
  EcefPoint origin;
  Vec3 east;  // unit
  Vec3 north; // unit
  Vec3 up;    // unit, radial
};

// Build the ENU frame at a geodetic point on the mean sphere.
// east  = (-sin(lon), cos(lon), 0)
// north = (-sin(lat)cos(lon), -sin(lat)sin(lon), cos(lat))
// up    = radial unit vector at the origin
bool enu_frame_from_geodetic(const GeodeticPoint& g, EnuFrame& out);

// Rotate a local ENU delta (meters) into a world-frame delta (meters).
Vec3 enu_local_to_world_delta(const EnuFrame& frame, const Vec3& enu_delta);

// Project a world-frame delta (meters) into local ENU (meters).
Vec3 enu_world_to_local_delta(const EnuFrame& frame, const Vec3& world_delta);

// Express an ECEF point as a local ENU offset (meters) from the frame
// origin. Returns false (out untouched) for non-finite input.
bool enu_point_to_local(const EnuFrame& frame, const EcefPoint& p, Vec3& out);

// Inverse of enu_point_to_local: ENU offset (meters) -> ECEF point.
EcefPoint enu_local_to_point(const EnuFrame& frame, const Vec3& enu);

} // namespace polanaearth::geo