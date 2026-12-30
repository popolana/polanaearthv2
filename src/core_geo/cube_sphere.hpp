// cube_sphere.hpp - cube-sphere face basis on the mean sphere.
//
// Face selection: the direction's dominant axis wins; exact ties break
// deterministically in the order X, then Y, then Z (first maximum in
// that order). This tie-break is the documented behavior for directions
// exactly on face edges or corners.
//
// Per-face UV convention (u, v in [-1, 1], cyclic axis order):
//   X faces: u axis +Y, v axis +Z   (p = sign * X + u * Y + v * Z)
//   Y faces: u axis +Z, v axis +X   (p = sign * Y + u * Z + v * X)
//   Z faces: u axis +X, v axis +Y   (p = sign * Z + u * X + v * Y)
// where sign = +1 for the positive face, -1 for the negative face.
//
// Round-trip guarantees (tested in tests/test_core_geo.cpp):
// - direction -> (face, uv) -> direction preserves the DIRECTION exactly
//   within tolerance, including at poles, face edges, and corners.
// - (face, uv) -> direction -> (face, uv) preserves u and v; at exact
//   face edges the dominant-axis tie-break may hop the result onto an
//   adjacent face with the same direction (deterministic, documented;
//   this is the ULP-boundary class).
#pragma once

#include "core_geo/math.hpp"

namespace polanaearth::geo {

enum CubeFace : int {
  kFacePosX = 0,
  kFaceNegX = 1,
  kFacePosY = 2,
  kFaceNegY = 3,
  kFacePosZ = 4,
  kFaceNegZ = 5,
  kCubeFaceCount = 6,
};

const char* cube_face_name(CubeFace face);

struct CubeUV {
  double u = 0.0;
  double v = 0.0;
};

// Direction (any non-zero length) -> face + UV in [-1, 1]. Returns false
// (outputs untouched) for non-finite or degenerate (near-zero) input.
bool cube_sphere_direction_to_uv(const Vec3& dir, CubeFace& face, CubeUV& uv);

// Face + UV (must be finite, |u| <= 1, |v| <= 1) -> normalized unit
// direction. Returns false (out untouched) otherwise.
bool cube_sphere_uv_to_direction(CubeFace face, const CubeUV& uv, Vec3& out);

} // namespace polanaearth::geo