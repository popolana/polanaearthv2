// math.hpp - plain double vector/matrix/quaternion math for core_geo.
// Plain structs and inline math only: no heap allocation anywhere in
// this header (no allocation-policy surprises). Error signalling is
// bool + out-parameters; out-parameters are left untouched on failure.
#pragma once

#include <cmath>

namespace polanaearth::geo {

// ---------------------------------------------------------------------------
// Vectors
// ---------------------------------------------------------------------------

struct Vec2 {
  double x = 0.0;
  double y = 0.0;
};

struct Vec3 {
  double x = 0.0;
  double y = 0.0;
  double z = 0.0;
};

struct Vec4 {
  double x = 0.0;
  double y = 0.0;
  double z = 0.0;
  double w = 0.0;
};

inline Vec3 vec3_add(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 vec3_sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 vec3_scale(Vec3 a, double s) { return {a.x * s, a.y * s, a.z * s}; }
inline double vec3_dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 vec3_cross(Vec3 a, Vec3 b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline double vec3_length_sq(Vec3 a) { return vec3_dot(a, a); }
inline double vec3_length(Vec3 a) { return std::sqrt(vec3_length_sq(a)); }

// Tiny-length threshold: anything shorter is degenerate for our scales.
inline constexpr double kMathTinyLength = 1.0e-12;

// Normalize; returns false (out untouched) for non-finite input or a
// length below kMathTinyLength.
inline bool vec3_normalize(Vec3 a, Vec3& out) {
  if (!std::isfinite(a.x) || !std::isfinite(a.y) || !std::isfinite(a.z)) {
    return false;
  }
  const double len = vec3_length(a);
  if (!(len > kMathTinyLength)) {
    return false;
  }
  out = vec3_scale(a, 1.0 / len);
  return true;
}

inline Vec4 vec4_add(Vec4 a, Vec4 b) {
  return {a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w};
}
inline double vec4_dot(Vec4 a, Vec4 b) {
  return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
}

// ---------------------------------------------------------------------------
// Matrices. Row-major storage: m[row][col]. apply() computes M * v.
// ---------------------------------------------------------------------------

struct Mat3 {
  double m[3][3] = {{0.0, 0.0, 0.0}, {0.0, 0.0, 0.0}, {0.0, 0.0, 0.0}};
};

struct Mat4 {
  double m[4][4] = {{0.0, 0.0, 0.0, 0.0}, {0.0, 0.0, 0.0, 0.0},
                    {0.0, 0.0, 0.0, 0.0}, {0.0, 0.0, 0.0, 0.0}};
};

inline Mat3 mat3_identity() {
  Mat3 r;
  r.m[0][0] = 1.0;
  r.m[1][1] = 1.0;
  r.m[2][2] = 1.0;
  return r;
}

inline Mat3 mat3_mul(Mat3 a, Mat3 b) {
  Mat3 r;
  for (int i = 0; i < 3; ++i) {
    for (int j = 0; j < 3; ++j) {
      double s = 0.0;
      for (int k = 0; k < 3; ++k) {
        s += a.m[i][k] * b.m[k][j];
      }
      r.m[i][j] = s;
    }
  }
  return r;
}

inline Vec3 mat3_apply(Mat3 a, Vec3 v) {
  return {a.m[0][0] * v.x + a.m[0][1] * v.y + a.m[0][2] * v.z,
          a.m[1][0] * v.x + a.m[1][1] * v.y + a.m[1][2] * v.z,
          a.m[2][0] * v.x + a.m[2][1] * v.y + a.m[2][2] * v.z};
}

inline Mat4 mat4_identity() {
  Mat4 r;
  r.m[0][0] = 1.0;
  r.m[1][1] = 1.0;
  r.m[2][2] = 1.0;
  r.m[3][3] = 1.0;
  return r;
}

inline Mat4 mat4_mul(Mat4 a, Mat4 b) {
  Mat4 r;
  for (int i = 0; i < 4; ++i) {
    for (int j = 0; j < 4; ++j) {
      double s = 0.0;
      for (int k = 0; k < 4; ++k) {
        s += a.m[i][k] * b.m[k][j];
      }
      r.m[i][j] = s;
    }
  }
  return r;
}

inline Vec4 mat4_apply(Mat4 a, Vec4 v) {
  return {a.m[0][0] * v.x + a.m[0][1] * v.y + a.m[0][2] * v.z + a.m[0][3] * v.w,
          a.m[1][0] * v.x + a.m[1][1] * v.y + a.m[1][2] * v.z + a.m[1][3] * v.w,
          a.m[2][0] * v.x + a.m[2][1] * v.y + a.m[2][2] * v.z + a.m[2][3] * v.w,
          a.m[3][0] * v.x + a.m[3][1] * v.y + a.m[3][2] * v.z + a.m[3][3] * v.w};
}

// ---------------------------------------------------------------------------
// Quaternion (x, y, z, w), right-handed, unit-length for rotations.
// ---------------------------------------------------------------------------

struct Quat {
  double x = 0.0;
  double y = 0.0;
  double z = 0.0;
  double w = 1.0;
};

inline Quat quat_identity() { return {}; }

inline Quat quat_mul(Quat a, Quat b) {
  Quat r;
  r.w = a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z;
  r.x = a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y;
  r.y = a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x;
  r.z = a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w;
  return r;
}

// Rotate vector v by quaternion q (assumes unit q; result not re-normalized).
inline Vec3 quat_rotate(Quat q, Vec3 v) {
  // t = 2 * cross(q.xyz, v); v' = v + w * t + 2 * cross(q.xyz, t)
  const Vec3 qv = {q.x, q.y, q.z};
  const Vec3 t = vec3_scale(vec3_cross(qv, v), 2.0);
  return vec3_add(vec3_add(v, vec3_scale(t, q.w)), vec3_scale(vec3_cross(qv, t), 1.0));
}

// Axis-angle quaternion; axis need not be normalized when non-degenerate.
inline bool quat_from_axis_angle(Vec3 axis, double angle_rad, Quat& out) {
  if (!std::isfinite(angle_rad)) {
    return false;
  }
  Vec3 n;
  if (!vec3_normalize(axis, n)) {
    return false;
  }
  const double half = angle_rad * 0.5;
  const double s = std::sin(half);
  out = {n.x * s, n.y * s, n.z * s, std::cos(half)};
  return true;
}

// Build a rotation quaternion from a forward direction and an up hint.
// Convention: the rotated +Z axis lands on forward (normalized); the
// rotated +Y axis stays as close to up_hint as possible (right-handed
// basis: right = normalize(cross(up_hint, forward))). Returns false (out
// untouched) for non-finite input, degenerate forward, or forward
// parallel to up_hint.
bool quat_from_look_direction(Vec3 forward, Vec3 up_hint, Quat& out);

// Convert a rotation matrix (columns are the images of x, y, z) to a
// unit quaternion. Returns false (out untouched) for non-finite input.
bool quat_from_mat3(Mat3 basis, Quat& out);

} // namespace polanaearth::geo