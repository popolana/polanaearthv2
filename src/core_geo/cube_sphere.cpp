#include "core_geo/cube_sphere.hpp"

#include <algorithm>
#include <cmath>

namespace polanaearth::geo {

const char* cube_face_name(CubeFace face) {
  switch (face) {
    case kFacePosX: return "+X";
    case kFaceNegX: return "-X";
    case kFacePosY: return "+Y";
    case kFaceNegY: return "-Y";
    case kFacePosZ: return "+Z";
    case kFaceNegZ: return "-Z";
  }
  return "?";
}

namespace {

// Dominant axis with deterministic tie-break X > Y > Z. Returns the
// axis index 0/1/2 and the sign (+1/-1) of the dominant component.
int dominant_axis_with_sign(const Vec3& d, int& sign) {
  const double ax = std::fabs(d.x);
  const double ay = std::fabs(d.y);
  const double az = std::fabs(d.z);
  int axis = 0;
  double best = ax;
  if (ay > best) {
    axis = 1;
    best = ay;
  }
  if (az > best) {
    axis = 2;
    best = az;
  }
  const double comp = axis == 0 ? d.x : (axis == 1 ? d.y : d.z);
  sign = comp >= 0.0 ? 1 : -1;
  return axis;
}

} // namespace

bool cube_sphere_direction_to_uv(const Vec3& dir, CubeFace& face, CubeUV& uv) {
  if (!std::isfinite(dir.x) || !std::isfinite(dir.y) || !std::isfinite(dir.z)) {
    return false;
  }
  const double max_abs =
      std::max(std::fabs(dir.x), std::max(std::fabs(dir.y), std::fabs(dir.z)));
  if (!(max_abs > kMathTinyLength)) {
    return false;
  }
  int sign = 1;
  const int axis = dominant_axis_with_sign(dir, sign);
  // Project onto the dominant axis, then apply the per-face (u, v) axes.
  const double inv = 1.0 / (static_cast<double>(sign) *
                            (axis == 0 ? dir.x : (axis == 1 ? dir.y : dir.z)));
  CubeUV out_uv;
  CubeFace out_face;
  switch (axis) {
    case 0: // X faces: u along Y, v along Z
      out_uv.u = dir.y * inv;
      out_uv.v = dir.z * inv;
      out_face = sign > 0 ? kFacePosX : kFaceNegX;
      break;
    case 1: // Y faces: u along Z, v along X
      out_uv.u = dir.z * inv;
      out_uv.v = dir.x * inv;
      out_face = sign > 0 ? kFacePosY : kFaceNegY;
      break;
    default: // Z faces: u along X, v along Y
      out_uv.u = dir.x * inv;
      out_uv.v = dir.y * inv;
      out_face = sign > 0 ? kFacePosZ : kFaceNegZ;
      break;
  }
  face = out_face;
  uv = out_uv;
  return true;
}

bool cube_sphere_uv_to_direction(CubeFace face, const CubeUV& uv, Vec3& out) {
  if (face < kFacePosX || face >= kCubeFaceCount) {
    return false;
  }
  if (!std::isfinite(uv.u) || !std::isfinite(uv.v)) {
    return false;
  }
  if (std::fabs(uv.u) > 1.0 || std::fabs(uv.v) > 1.0) {
    return false;
  }
  const double s = (face == kFacePosX || face == kFacePosY || face == kFacePosZ)
                       ? 1.0
                       : -1.0;
  // p = sign * normal + u * u_axis + v * v_axis, then normalize.
  Vec3 p = {0.0, 0.0, 0.0};
  switch (face) {
    case kFacePosX:
    case kFaceNegX:
      p.x = s;
      p.y = uv.u;
      p.z = uv.v;
      break;
    case kFacePosY:
    case kFaceNegY:
      p.y = s;
      p.z = uv.u;
      p.x = uv.v;
      break;
    default:
      p.z = s;
      p.x = uv.u;
      p.y = uv.v;
      break;
  }
  if (!vec3_normalize(p, out)) {
    return false;
  }
  return true;
}

} // namespace polanaearth::geo