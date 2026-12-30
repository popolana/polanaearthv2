#include "core_geo/math.hpp"

namespace polanaearth::geo {

bool quat_from_look_direction(Vec3 forward, Vec3 up_hint, Quat& out) {
  Vec3 f;
  if (!vec3_normalize(forward, f)) {
    return false;
  }
  Vec3 u;
  if (!vec3_normalize(up_hint, u)) {
    return false;
  }
  // Degenerate when forward is parallel to the up hint: the right vector
  // collapses and the basis is undefined.
  const double d = std::fabs(vec3_dot(u, f));
  if (d > 1.0 - 1.0e-9) {
    return false;
  }
  Vec3 right_n;
  if (!vec3_normalize(vec3_cross(u, f), right_n)) {
    return false;
  }
  const Vec3 true_up = vec3_cross(f, right_n);
  // Columns are the images of x, y, z.
  Mat3 basis;
  basis.m[0][0] = right_n.x;
  basis.m[1][0] = right_n.y;
  basis.m[2][0] = right_n.z;
  basis.m[0][1] = true_up.x;
  basis.m[1][1] = true_up.y;
  basis.m[2][1] = true_up.z;
  basis.m[0][2] = f.x;
  basis.m[1][2] = f.y;
  basis.m[2][2] = f.z;
  return quat_from_mat3(basis, out);
}

bool quat_from_mat3(Mat3 basis, Quat& out) {
  for (int i = 0; i < 3; ++i) {
    for (int j = 0; j < 3; ++j) {
      if (!std::isfinite(basis.m[i][j])) {
        return false;
      }
    }
  }
  const double trace = basis.m[0][0] + basis.m[1][1] + basis.m[2][2];
  Quat q;
  if (trace > 0.0) {
    const double s = std::sqrt(trace + 1.0) * 2.0;
    q.w = 0.25 * s;
    q.x = (basis.m[2][1] - basis.m[1][2]) / s;
    q.y = (basis.m[0][2] - basis.m[2][0]) / s;
    q.z = (basis.m[1][0] - basis.m[0][1]) / s;
  } else if (basis.m[0][0] > basis.m[1][1] && basis.m[0][0] > basis.m[2][2]) {
    const double s = std::sqrt(1.0 + basis.m[0][0] - basis.m[1][1] - basis.m[2][2]) * 2.0;
    q.w = (basis.m[2][1] - basis.m[1][2]) / s;
    q.x = 0.25 * s;
    q.y = (basis.m[0][1] + basis.m[1][0]) / s;
    q.z = (basis.m[0][2] + basis.m[2][0]) / s;
  } else if (basis.m[1][1] > basis.m[2][2]) {
    const double s = std::sqrt(1.0 + basis.m[1][1] - basis.m[0][0] - basis.m[2][2]) * 2.0;
    q.w = (basis.m[0][2] - basis.m[2][0]) / s;
    q.x = (basis.m[0][1] + basis.m[1][0]) / s;
    q.y = 0.25 * s;
    q.z = (basis.m[1][2] + basis.m[2][1]) / s;
  } else {
    const double s = std::sqrt(1.0 + basis.m[2][2] - basis.m[0][0] - basis.m[1][1]) * 2.0;
    q.w = (basis.m[1][0] - basis.m[0][1]) / s;
    q.x = (basis.m[0][2] + basis.m[2][0]) / s;
    q.y = (basis.m[1][2] + basis.m[2][1]) / s;
    q.z = 0.25 * s;
  }
  out = q;
  return true;
}

} // namespace polanaearth::geo