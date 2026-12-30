// test_core_geo.cpp - self-checking unit tests for core_geo (Gate 01).
//
// One binary, four registered suites (ctest names pinned in docs/PLAN.md
// Gate 01): core_geo.math, core_geo.geodetic, core_geo.enu,
// core_geo.conventions. Run with a suite name argument to run one suite,
// or with no argument to run every registered suite. Exit code 0 on
// pass. No threads (Gate 01 has none).
//
// Discipline notes:
// - INV-13: determinism compares are field-wise; never memcmp structs.
// - INV-01: canonical math is double; round-trip bounds are named
//   constants below, never inline literals.
// - INV-23: derived constants are cross-checked against the mean
//   radius, never against hardcoded duplicates.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

#include "core_geo/conventions.hpp"
#include "core_geo/cube_sphere.hpp"
#include "core_geo/ecef.hpp"
#include "core_geo/earth.hpp"
#include "core_geo/enu.hpp"
#include "core_geo/ephemeris.hpp"
#include "core_geo/geodetic.hpp"
#include "core_geo/math.hpp"
#include "core_geo/version.hpp"

using namespace polanaearth::geo;

// ---------------------------------------------------------------------------
// Tiny check framework
// ---------------------------------------------------------------------------

static int g_failures = 0;
static int g_checks = 0;

static void report_failure(const char* suite, const char* expr, const char* file,
                           int line) {
  ++g_failures;
  std::printf("FAIL [%s] %s (%s:%d)\n", suite, expr, file, line);
}

static void check_true(const char* suite, bool cond, const char* expr,
                       const char* file, int line) {
  ++g_checks;
  if (!cond) {
    report_failure(suite, expr, file, line);
  }
}

static void check_near(const char* suite, double got, double want, double tol,
                       const char* expr, const char* file, int line) {
  ++g_checks;
  if (!std::isfinite(got) || std::fabs(got - want) > tol) {
    ++g_failures;
    std::printf("FAIL [%s] %s: got %.17g want %.17g tol %.3g (%s:%d)\n", suite,
                expr, got, want, tol, file, line);
  }
}

#define CHECK(cond) check_true(g_suite, (cond), #cond, __FILE__, __LINE__)
#define CHECK_NEAR(got, want, tol) \
  check_near(g_suite, (got), (want), (tol), #got, __FILE__, __LINE__)

static const char* g_suite = "?";

// ---------------------------------------------------------------------------
// Named design constants for this file (INV-23 style: named, commented)
// ---------------------------------------------------------------------------

// Sub-millimeter round-trip bound on the mean sphere (Gate 01 target).
// Double ECEF round-trips are far tighter than this in practice; the
// bound is deliberately generous so the suite tests the MODEL, not ULP.
static constexpr double kGeodeticRoundTripBoundM = 1.0e-3;

// Number of samples for the global-scale round-trip grid.
static constexpr int kGridLatSteps = 35; // -85 .. +85 step 5
static constexpr int kGridLonSteps = 25; // -180 .. +180 step 15

// Long-flight drift: number of integration steps and the per-step bound.
static constexpr int kLongFlightSteps = 10000;
static constexpr double kLongFlightStepBoundM = 1.0e-3;

// ---------------------------------------------------------------------------
// Suite: core_geo.math
// ---------------------------------------------------------------------------

static void suite_math() {
  g_suite = "core_geo.math";

  // --- version constants (single source, Q8/Q9) ---
  CHECK(kGateVersion == 1);
  CHECK(std::strcmp(kGeneratorVersion, "v2-gate01") == 0);

  // --- vec2/vec3/vec4 ---
  {
    const Vec2 a{1.0, 2.0};
    CHECK(a.x == 1.0 && a.y == 2.0);
    const Vec3 v1{1.0, 0.0, 0.0};
    const Vec3 v2{0.0, 1.0, 0.0};
    CHECK_NEAR(vec3_dot(v1, v2), 0.0, 0.0);
    const Vec3 cr = vec3_cross(v1, v2);
    CHECK_NEAR(cr.z, 1.0, 0.0);
    CHECK_NEAR(vec3_length(vec3_add(v1, v2)), std::sqrt(2.0), 1.0e-15);
    // Degenerate and non-finite rejection, out untouched.
    const Vec3 sentinel{9.0, 9.0, 9.0};
    Vec3 n = sentinel;
    CHECK(!vec3_normalize(Vec3{0.0, 0.0, 0.0}, n));
    CHECK(n.x == sentinel.x && n.y == sentinel.y && n.z == sentinel.z);
    CHECK(!vec3_normalize(Vec3{std::nan(""), 0.0, 1.0}, n));
    CHECK(n.x == sentinel.x);
    // Success path after the rejection checks.
    CHECK(vec3_normalize(Vec3{3.0, 0.0, 4.0}, n));
    CHECK_NEAR(vec3_length(n), 1.0, 1.0e-15);
    const Vec4 w{1.0, 2.0, 3.0, 4.0};
    CHECK_NEAR(vec4_dot(w, w), 30.0, 0.0);
  }

  // --- mat3/mat4 ---
  {
    const Mat3 id = mat3_identity();
    const Vec3 v{1.0, 2.0, 3.0};
    const Vec3 iv = mat3_apply(id, v);
    CHECK_NEAR(iv.x, 1.0, 0.0);
    CHECK_NEAR(iv.y, 2.0, 0.0);
    CHECK_NEAR(iv.z, 3.0, 0.0);
    // 90-degree rotation about Z: (1,0,0) -> (0,1,0).
    Mat3 rz;
    rz.m[0][0] = 0.0;
    rz.m[0][1] = -1.0;
    rz.m[1][0] = 1.0;
    rz.m[1][1] = 0.0;
    rz.m[2][2] = 1.0;
    const Vec3 r = mat3_apply(rz, Vec3{1.0, 0.0, 0.0});
    CHECK_NEAR(r.x, 0.0, 1.0e-15);
    CHECK_NEAR(r.y, 1.0, 1.0e-15);
    const Mat3 mm = mat3_mul(rz, mat3_identity());
    CHECK_NEAR(mm.m[1][0], 1.0, 0.0);
    const Mat4 id4 = mat4_identity();
    const Vec4 v4 = mat4_apply(id4, Vec4{1.0, 2.0, 3.0, 4.0});
    CHECK_NEAR(v4.w, 4.0, 0.0);
    CHECK_NEAR(mat4_mul(id4, id4).m[3][3], 1.0, 0.0);
  }

  // --- quaternion basics ---
  {
    Quat q;
    CHECK(quat_from_axis_angle(Vec3{0.0, 0.0, 1.0}, kPi * 0.5, q));
    const Vec3 rot = quat_rotate(q, Vec3{1.0, 0.0, 0.0});
    CHECK_NEAR(rot.x, 0.0, 1.0e-15);
    CHECK_NEAR(rot.y, 1.0, 1.0e-15);
    // Identity quaternion leaves vectors alone.
    CHECK_NEAR(quat_rotate(quat_identity(), Vec3{1.0, 2.0, 3.0}).z, 3.0, 0.0);
    // Degenerate axis and non-finite angle reject, out untouched.
    const Quat sentinel{1.0, 1.0, 1.0, 1.0};
    q = sentinel;
    CHECK(!quat_from_axis_angle(Vec3{0.0, 0.0, 0.0}, 1.0, q));
    CHECK(q.x == sentinel.x && q.w == sentinel.w);
    q = sentinel;
    CHECK(!quat_from_axis_angle(Vec3{0.0, 0.0, 1.0}, std::nan(""), q));
    CHECK(q.x == sentinel.x && q.w == sentinel.w);

    // Look-direction build: forward +Z with up +Y is the identity frame.
    Quat look;
    CHECK(quat_from_look_direction(Vec3{0.0, 0.0, 1.0}, Vec3{0.0, 1.0, 0.0}, look));
    const Vec3 lz = quat_rotate(look, Vec3{0.0, 0.0, 1.0});
    CHECK_NEAR(lz.z, 1.0, 1.0e-12);
    // Forward +X with up +Y: rotated +Z lands on +X, rotated +Y stays up.
    CHECK(quat_from_look_direction(Vec3{1.0, 0.0, 0.0}, Vec3{0.0, 1.0, 0.0}, look));
    const Vec3 lx = quat_rotate(look, Vec3{0.0, 0.0, 1.0});
    const Vec3 ly = quat_rotate(look, Vec3{0.0, 1.0, 0.0});
    CHECK_NEAR(lx.x, 1.0, 1.0e-12);
    CHECK_NEAR(ly.y, 1.0, 1.0e-12);
    // Parallel forward/up rejects, out untouched.
    look = sentinel;
    CHECK(!quat_from_look_direction(Vec3{0.0, 1.0, 0.0}, Vec3{0.0, 1.0, 0.0}, look));
    CHECK(look.w == sentinel.w);
    look = sentinel;
    CHECK(!quat_from_look_direction(Vec3{std::nan(""), 0.0, 1.0},
                                    Vec3{0.0, 1.0, 0.0}, look));
    CHECK(look.w == sentinel.w);
  }

  // --- cube-sphere round-trips ---
  {
    // Sampled directions: grid over the sphere, plus axes (poles of the
    // cube), corners, and edge midpoints (exact tie classes).
    for (int i = 0; i <= 8; ++i) {
      for (int j = 0; j <= 8; ++j) {
        const double phi = -kPi * 0.5 + (kPi * static_cast<double>(i)) / 8.0;
        const double theta = -kPi + (2.0 * kPi * static_cast<double>(j)) / 8.0;
        const Vec3 d{std::cos(phi) * std::cos(theta),
                     std::cos(phi) * std::sin(theta),
                     std::sin(phi)};
        CubeFace face = kFacePosX;
        CubeUV uv;
        CHECK(cube_sphere_direction_to_uv(d, face, uv));
        Vec3 back;
        CHECK(cube_sphere_uv_to_direction(face, uv, back));
        // Direction round-trip preserved everywhere, including ties.
        CHECK_NEAR(vec3_length(vec3_sub(back, d)), 0.0, 1.0e-12);
        // Determinism: the same input always yields the same face/uv.
        CubeFace face2 = kFaceNegZ;
        CubeUV uv2;
        CHECK(cube_sphere_direction_to_uv(d, face2, uv2));
        CHECK(face == face2); // field-wise, never memcmp (INV-13)
        CHECK(uv.u == uv2.u && uv.v == uv2.v);
      }
    }
    // Axis directions (exact multiples): each maps to its own face center.
    struct AxisCase {
      Vec3 dir;
      CubeFace face;
    };
    static constexpr AxisCase kAxisCases[] = {
        {{1.0, 0.0, 0.0}, kFacePosX},   {{-1.0, 0.0, 0.0}, kFaceNegX},
        {{0.0, 1.0, 0.0}, kFacePosY},   {{0.0, -1.0, 0.0}, kFaceNegY},
        {{0.0, 0.0, 1.0}, kFacePosZ},   {{0.0, 0.0, -1.0}, kFaceNegZ},
        {{1.0, 1.0, 1.0}, kFacePosX},   // corner: tie breaks X first
        {{-1.0, -1.0, -1.0}, kFaceNegX},
        {{1.0, 1.0, 0.0}, kFacePosX},   // edge midpoint: tie breaks X
        {{0.0, 1.0, 1.0}, kFacePosY},   // tie breaks Y over Z
        {{1.0, 0.0, 1.0}, kFacePosX},   // tie breaks X over Z
    };
    for (const AxisCase& c : kAxisCases) {
      CubeFace face = kFaceNegZ;
      CubeUV uv;
      CHECK(cube_sphere_direction_to_uv(c.dir, face, uv));
      CHECK(face == c.face);
      CHECK(uv.u >= -1.0 && uv.u <= 1.0 && uv.v >= -1.0 && uv.v <= 1.0);
      Vec3 back;
      CHECK(cube_sphere_uv_to_direction(face, uv, back));
      Vec3 unit;
      CHECK(vec3_normalize(c.dir, unit));
      CHECK_NEAR(vec3_length(vec3_sub(back, unit)), 0.0, 1.0e-12);
    }
    // ULP-boundary class: tie direction (1,1,0) vs a 1-ULP perturbation
    // (1, 1+4*eps, 0). The perturbed direction flips the dominant axis
    // to Y deterministically; both preserve direction on round-trip.
    const double eps = 2.220446049250313e-16; // double ULP near 1.0
    const Vec3 tie{1.0, 1.0, 0.0};
    const Vec3 pert{1.0, 1.0 + 4.0 * eps, 0.0};
    CubeFace ft = kFaceNegZ;
    CubeUV ut;
    CHECK(cube_sphere_direction_to_uv(tie, ft, ut));
    CHECK(ft == kFacePosX); // documented tie-break: X beats Y
    CubeFace fp = kFaceNegZ;
    CubeUV up2;
    CHECK(cube_sphere_direction_to_uv(pert, fp, up2));
    CHECK(fp == kFacePosY); // y now strictly dominates
    Vec3 tb;
    Vec3 pb;
    CHECK(cube_sphere_uv_to_direction(ft, ut, tb));
    CHECK(cube_sphere_uv_to_direction(fp, up2, pb));
    Vec3 tie_u;
    Vec3 pert_u;
    CHECK(vec3_normalize(tie, tie_u));
    CHECK(vec3_normalize(pert, pert_u));
    CHECK_NEAR(vec3_length(vec3_sub(tb, tie_u)), 0.0, 1.0e-12);
    CHECK_NEAR(vec3_length(vec3_sub(pb, pert_u)), 0.0, 1.0e-12);
    // uv -> direction -> uv preserves u/v strictly inside the face; at
    // exact edges the dominant-axis tie-break may hop to an adjacent
    // face with the same direction (deterministic, documented).
    static constexpr CubeUV kInteriorUVs[] = {
        {0.0, 0.0}, {0.5, -0.5}, {-0.25, 0.75}, {0.999, -0.999},
    };
    for (int fi = static_cast<int>(kFacePosX); fi < static_cast<int>(kCubeFaceCount); ++fi) {
      const CubeFace f = static_cast<CubeFace>(fi);
      for (const CubeUV& uv : kInteriorUVs) {
        Vec3 dir;
        CHECK(cube_sphere_uv_to_direction(f, uv, dir));
        CubeFace rf = kFaceNegZ;
        CubeUV ruv;
        CHECK(cube_sphere_direction_to_uv(dir, rf, ruv));
        CHECK(rf == f);
        CHECK_NEAR(ruv.u, uv.u, 1.0e-12);
        CHECK_NEAR(ruv.v, uv.v, 1.0e-12);
      }
    }
    // Rejections leave outputs untouched.
    CubeFace face = kFacePosY;
    CubeUV uv{0.25, 0.25};
    CHECK(!cube_sphere_direction_to_uv(Vec3{0.0, 0.0, 0.0}, face, uv));
    CHECK(face == kFacePosY && uv.u == 0.25 && uv.v == 0.25);
    CHECK(!cube_sphere_direction_to_uv(Vec3{std::nan(""), 1.0, 0.0}, face, uv));
    Vec3 dir_out{5.0, 6.0, 7.0};
    CHECK(!cube_sphere_uv_to_direction(static_cast<CubeFace>(9), {0.0, 0.0}, dir_out));
    CHECK(!cube_sphere_uv_to_direction(kFacePosX, {1.5, 0.0}, dir_out));
    CHECK(dir_out.x == 5.0 && dir_out.y == 6.0 && dir_out.z == 7.0);
    CHECK(uv.u == 0.25 && uv.v == 0.25);
    CHECK(std::strcmp(cube_face_name(kFacePosX), "+X") == 0);
  }

  // --- derived-constant cross-checks (INV-23) ---
  {
    // One degree of latitude on the mean sphere is exactly the derived
    // constant: arc = R * (pi/180). Cross-check the DERIVED value
    // against geometry, never against a hardcoded duplicate.
    const GeodeticPoint a{0.0, 0.0};
    const GeodeticPoint b{1.0, 0.0};
    double dist = 0.0;
    CHECK(geodetic_great_circle_m(a, b, dist));
    CHECK_NEAR(dist, kMetersPerDegreeLat, kMetersPerDegreeLat * 1.0e-9);
    // The cross-check helper agrees with the geometry.
    double abs_err = -1.0;
    CHECK(crosscheck_meters_per_degree(kMetersPerDegreeLat, 1.0e-12, abs_err));
    CHECK(abs_err == 0.0);
    // A wrong quoted constant (ellipsoid-style meridian degree, NOT a
    // mean-sphere value) is rejected by the cross-check.
    CHECK(!crosscheck_meters_per_degree(111319.49079327358, 1.0e-9, abs_err));
    // Non-finite quoted value and bad tolerance reject.
    CHECK(!crosscheck_meters_per_degree(std::nan(""), 1.0e-9, abs_err));
    CHECK(!crosscheck_meters_per_degree(1000.0, 0.0, abs_err));
    // C2 one-reference-cos: at 45 deg the width equals the derived
    // constant; at the equator it is ~1.41x wider (checkpoint (a)).
    CHECK_NEAR(meters_per_degree_lon_at_lat(45.0), kMetersPerDegreeLat, 1.0e-9);
    CHECK_NEAR(meters_per_degree_lon_at_lat(0.0),
               kMetersPerDegreeLat / std::cos(kReferenceLatDeg * kDegToRad),
               1.0e-9);
    // Half-turn along the equator is pi * R.
    double half = 0.0;
    CHECK(geodetic_great_circle_m(GeodeticPoint{0.0, 0.0}, GeodeticPoint{180.0, 0.0},
                                  half));
    CHECK_NEAR(half, kPi * kEarthMeanRadiusM, kPi * kEarthMeanRadiusM * 1.0e-9);
  }

  // --- ephemeris seam goldens (registered under core_geo.math; the
  // suite list stays at exactly four entries). Goldens are named with
  // derivations (INV-23 discipline; never bare inline literals). The
  // analytic goldens are acos of exactly clamped values, so the
  // tolerances are configuration-independent (Debug == Release). ---
  {
    // Tolerance for exact-analytic azimuth/elevation goldens.
    static constexpr double kExactTolDeg = 1.0e-9;

    // Noon golden: lat 45, dec 0, ha 0 (equinox solar noon). cos_az
    // clamps to -1 and acos(-1) = pi exactly, so azimuth is 180 deg
    // (due south, from north clockwise); elevation = 90 - |lat - dec|
    // = 45 deg.
    double elev = 0.0;
    double azim = 0.0;
    CHECK(solar_elevation_azimuth(0.0, 45.0, 0.0, elev, azim));
    CHECK_NEAR(azim, 180.0, kExactTolDeg);
    CHECK_NEAR(elev, 45.0, kExactTolDeg);

    // West golden: proves the sin(ha) > 0 reflection branch. lat 0,
    // dec 0, ha +90: cos_az = 0 exactly, acos(0) = 90, reflected to
    // 360 - 90 = 270 (due west).
    elev = 0.0;
    azim = 0.0;
    CHECK(solar_elevation_azimuth(0.0, 0.0, 90.0, elev, azim));
    CHECK_NEAR(azim, 270.0, kExactTolDeg);

    // Sunrise golden: lat 0, dec +kSolarMeanObliquityDeg, ha -90
    // (northern-summer sunrise, north of east). Azimuth is
    // acos(sin(23.44 deg)) ~ 66.55 deg; elevation is ~0 (sun on the
    // horizon, sin_elev ~ 1e-17 from cos(-90 deg) rounding).
    elev = 0.0;
    azim = 0.0;
    CHECK(solar_elevation_azimuth(kSolarMeanObliquityDeg, 0.0, -90.0, elev, azim));
    CHECK_NEAR(azim, 66.5, 0.15);
    CHECK_NEAR(elev, 0.0, kExactTolDeg);

    // Solar-time goldens: mean solar time = utc + lon/15 (mod 24).
    // Greenwich (lon 0) at 12 UTC is solar noon 12.0.
    static constexpr double kSolarTimeTolH = 1.0e-9;
    double hours = 0.0;
    CHECK(solar_time_hours_from_lon(0.0, 12.0, hours));
    CHECK_NEAR(hours, 12.0, kSolarTimeTolH);
    CHECK(solar_time_hours_from_lon(15.0, 11.0, hours));
    CHECK_NEAR(hours, 12.0, kSolarTimeTolH);
    CHECK(solar_time_hours_from_lon(-180.0, 12.0, hours));
    CHECK_NEAR(hours, 0.0, kSolarTimeTolH);
    // Wrap edge: lon -179, utc 0 -> -179/15 + 24 = 12 + 1/15 hours.
    CHECK(solar_time_hours_from_lon(-179.0, 0.0, hours));
    CHECK_NEAR(hours, 12.0 + 1.0 / 15.0, kSolarTimeTolH);

    // Rejections leave outputs untouched (v1 pattern).
    const double sent_hours = 7.5;
    double h_out = sent_hours;
    CHECK(!solar_time_hours_from_lon(std::nan(""), 0.0, h_out));
    CHECK(!solar_time_hours_from_lon(
        0.0, std::numeric_limits<double>::infinity(), h_out));
    CHECK(h_out == sent_hours);
    const double sent_elev = 11.0;
    const double sent_azim = 22.0;
    double e_out = sent_elev;
    double a_out = sent_azim;
    CHECK(!solar_elevation_azimuth(0.0, 0.0, std::nan(""), e_out, a_out));
    CHECK(!solar_elevation_azimuth(std::nan(""), 0.0, 0.0, e_out, a_out));
    CHECK(e_out == sent_elev && a_out == sent_azim);
    // Beyond the soft pole wall (|lat| > kPoleSoftLimitDeg) rejects.
    CHECK(!solar_elevation_azimuth(0.0, 89.95, 0.0, e_out, a_out));
    CHECK(!solar_elevation_azimuth(0.0, -90.0, 0.0, e_out, a_out));
    CHECK(e_out == sent_elev && a_out == sent_azim);
    // Exactly at the wall is accepted.
    CHECK(solar_elevation_azimuth(0.0, kPoleSoftLimitDeg, 0.0, e_out, a_out));
  }
}

// ---------------------------------------------------------------------------
// Suite: core_geo.geodetic
// ---------------------------------------------------------------------------

static void suite_geodetic() {
  g_suite = "core_geo.geodetic";

  // --- global-scale round-trip: geodetic -> ECEF -> geodetic ---
  {
    double worst = 0.0;
    for (int i = 0; i < kGridLatSteps; ++i) {
      const double lat = -85.0 + 5.0 * static_cast<double>(i);
      for (int j = 0; j < kGridLonSteps; ++j) {
        const double lon = -180.0 + 15.0 * static_cast<double>(j);
        const GeodeticPoint g{lon, lat};
        EcefPoint e;
        CHECK(ecef_from_geodetic_mean(g, e));
        GeodeticPoint back;
        CHECK(ecef_to_geodetic_mean(e, back));
        double err = 0.0;
        CHECK(geodetic_great_circle_m(g, back, err));
        if (err > worst) {
          worst = err;
        }
      }
    }
    CHECK(worst < kGeodeticRoundTripBoundM);
    // Longitude wrap: +180 and -180 are the same meridian.
    GeodeticPoint wrapped;
    EcefPoint e;
    CHECK(ecef_from_geodetic_mean(GeodeticPoint{180.0, 10.0}, e));
    CHECK(ecef_to_geodetic_mean(e, wrapped));
    CHECK_NEAR(wrapped.lon_deg, -180.0, 1.0e-12);
    CHECK_NEAR(wrapped.lat_deg, 10.0, 1.0e-12);
  }

  // --- long-flight drift over an integrated great-circle path (INV-01) ---
  {
    // Path crosses the antimeridian: lon -170 -> +170.
    const GeodeticPoint start{-170.0, 70.0};
    const GeodeticPoint end{170.0, -60.0};
    Vec3 us;
    Vec3 ue;
    {
      const double la = start.lat_deg * kDegToRad;
      const double lo = start.lon_deg * kDegToRad;
      us = {std::cos(la) * std::cos(lo), std::cos(la) * std::sin(lo), std::sin(la)};
      const double lb = end.lat_deg * kDegToRad;
      const double lob = end.lon_deg * kDegToRad;
      ue = {std::cos(lb) * std::cos(lob), std::cos(lb) * std::sin(lob), std::sin(lb)};
    }
    double max_err = 0.0;
    for (int step = 0; step <= kLongFlightSteps; ++step) {
      const double t = static_cast<double>(step) / kLongFlightSteps;
      // Exact great-circle point: normalized chord interpolation.
      Vec3 u;
      CHECK(vec3_normalize(vec3_add(vec3_scale(us, 1.0 - t), vec3_scale(ue, t)), u));
      const GeodeticPoint exact{
          std::atan2(u.y, u.x) * kRadToDeg, std::asin(u.z) * kRadToDeg};
      // Canonical double path: ECEF round-trip must not drift per step.
      EcefPoint e;
      CHECK(ecef_from_geodetic_mean(exact, e));
      GeodeticPoint back;
      CHECK(ecef_to_geodetic_mean(e, back));
      double err = 0.0;
      CHECK(geodetic_great_circle_m(exact, back, err));
      if (err > max_err) {
        max_err = err;
      }
      CHECK(max_err < kLongFlightStepBoundM);
    }
    // Endpoints of the path round-trip too.
    double err_start = 0.0;
    EcefPoint es;
    GeodeticPoint bs;
    CHECK(ecef_from_geodetic_mean(start, es));
    CHECK(ecef_to_geodetic_mean(es, bs));
    CHECK(geodetic_great_circle_m(start, bs, err_start));
    CHECK(err_start < kGeodeticRoundTripBoundM);
  }

  // --- rejection leaves outputs untouched (v1 pattern) ---
  {
    const EcefPoint sentinel{7.0, 8.0, 9.0};
    EcefPoint out = sentinel;
    // Soft pole wall: |lat| > 89.9 rejects.
    CHECK(!ecef_from_geodetic_mean(GeodeticPoint{0.0, 89.95}, out));
    CHECK(out.x == sentinel.x && out.y == sentinel.y && out.z == sentinel.z);
    CHECK(!ecef_from_geodetic_mean(GeodeticPoint{0.0, -90.0}, out));
    CHECK(out.x == sentinel.x);
    // Exactly at the wall is accepted.
    CHECK(ecef_from_geodetic_mean(GeodeticPoint{0.0, 89.9}, out));
    // Non-finite rejects.
    CHECK(!ecef_from_geodetic_mean(GeodeticPoint{std::nan(""), 0.0}, out));
    CHECK(!ecef_from_geodetic_mean(GeodeticPoint{0.0, std::numeric_limits<double>::infinity()}, out));
    // Bad radius rejects.
    GeodeticPoint g{10.0, 20.0};
    out = sentinel;
    CHECK(!ecef_from_geodetic(g, 0.0, out));
    CHECK(!ecef_from_geodetic(g, -1.0, out));
    CHECK(!ecef_from_geodetic(g, std::nan(""), out));
    CHECK(out.x == sentinel.x);

    // ECEF -> geodetic rejections.
    const GeodeticPoint gsentinel{-1.0, -2.0};
    GeodeticPoint gout = gsentinel;
    // Point beyond the soft pole wall (lat 89.95 on the mean sphere).
    const double la = 89.95 * kDegToRad;
    const EcefPoint near_pole{kEarthMeanRadiusM * std::cos(la), 0.0,
                              kEarthMeanRadiusM * std::sin(la)};
    CHECK(!ecef_to_geodetic_mean(near_pole, gout));
    CHECK(gout.lon_deg == gsentinel.lon_deg && gout.lat_deg == gsentinel.lat_deg);
    // Origin and non-finite reject.
    CHECK(!ecef_to_geodetic_mean(EcefPoint{0.0, 0.0, 0.0}, gout));
    CHECK(gout.lat_deg == gsentinel.lat_deg);
    CHECK(!ecef_to_geodetic_mean(EcefPoint{std::nan(""), 0.0, 1.0}, gout));
    // Great-circle rejects invalid points, out untouched.
    double dist = 123.0;
    CHECK(!geodetic_great_circle_m(GeodeticPoint{0.0, 91.0}, GeodeticPoint{0.0, 0.0},
                                   dist));
    CHECK(dist == 123.0);
  }
}

// ---------------------------------------------------------------------------
// Suite: core_geo.enu
// ---------------------------------------------------------------------------

static void suite_enu() {
  g_suite = "core_geo.enu";

  static constexpr double kLatitudes[] = {-89.9, -85.0, -45.0, -10.0, 0.0,
                                          10.0,  45.0,  85.0,  89.9};
  static constexpr double kLongitudes[] = {-170.0, -45.0, 0.0, 45.0, 179.0};

  // --- basis orthonormality and sanity at several latitudes ---
  for (double lat : kLatitudes) {
    for (double lon : kLongitudes) {
      EnuFrame frame;
      CHECK(enu_frame_from_geodetic(GeodeticPoint{lon, lat}, frame));
      // Unit basis.
      CHECK_NEAR(vec3_length(frame.east), 1.0, 1.0e-12);
      CHECK_NEAR(vec3_length(frame.north), 1.0, 1.0e-12);
      CHECK_NEAR(vec3_length(frame.up), 1.0, 1.0e-12);
      // Mutually orthogonal (field-wise dot products, never memcmp).
      CHECK_NEAR(vec3_dot(frame.east, frame.north), 0.0, 1.0e-12);
      CHECK_NEAR(vec3_dot(frame.east, frame.up), 0.0, 1.0e-12);
      CHECK_NEAR(vec3_dot(frame.north, frame.up), 0.0, 1.0e-12);
      // Up is radial.
      Vec3 radial;
      CHECK(vec3_normalize(
          Vec3{frame.origin.x, frame.origin.y, frame.origin.z}, radial));
      CHECK_NEAR(vec3_dot(frame.up, radial), 1.0, 1.0e-12);
      // East is always perpendicular to the polar axis.
      CHECK_NEAR(vec3_dot(frame.east, Vec3{0.0, 0.0, 1.0}), 0.0, 1.0e-12);
      // North always points toward the pole: within the soft walls,
      // north.z = cos(lat) >= 0 at every latitude, both hemispheres.
      CHECK(frame.north.z >= -1.0e-12);
    }
  }

  // --- exact sanity at (lon 0, lat 0) ---
  {
    EnuFrame f;
    CHECK(enu_frame_from_geodetic(GeodeticPoint{0.0, 0.0}, f));
    CHECK_NEAR(f.east.x, 0.0, 0.0);
    CHECK_NEAR(f.east.y, 1.0, 0.0);
    CHECK_NEAR(f.east.z, 0.0, 0.0);
    CHECK_NEAR(f.north.x, 0.0, 0.0);
    CHECK_NEAR(f.north.y, 0.0, 0.0);
    CHECK_NEAR(f.north.z, 1.0, 0.0);
    CHECK_NEAR(f.up.x, 1.0, 0.0);
  }

  // --- near-pole acceptance (|lat| <= 89.9) ---
  {
    EnuFrame f;
    CHECK(enu_frame_from_geodetic(GeodeticPoint{0.0, 89.9}, f));
    CHECK_NEAR(f.north.z, std::cos(89.9 * kDegToRad), 1.0e-12);
    // Beyond the wall rejects, out untouched.
    const EnuFrame sentinel;
    EnuFrame out = sentinel;
    CHECK(!enu_frame_from_geodetic(GeodeticPoint{0.0, 89.95}, out));
    CHECK(out.up.x == sentinel.up.x && out.north.z == sentinel.north.z);
    CHECK(!enu_frame_from_geodetic(GeodeticPoint{std::nan(""), 0.0}, out));
  }

  // --- local <-> world delta round-trips ---
  {
    EnuFrame f;
    CHECK(enu_frame_from_geodetic(GeodeticPoint{-120.0, 55.0}, f));
    static constexpr Vec3 kDeltas[] = {
        {100.0, 0.0, 0.0}, {0.0, 250.0, 0.0}, {0.0, 0.0, 40.0},
        {-13.5, 7.25, -2.0},
    };
    for (const Vec3& d : kDeltas) {
      const Vec3 world = enu_local_to_world_delta(f, d);
      const Vec3 back = enu_world_to_local_delta(f, world);
      CHECK_NEAR(back.x, d.x, 1.0e-9);
      CHECK_NEAR(back.y, d.y, 1.0e-9);
      CHECK_NEAR(back.z, d.z, 1.0e-9);
    }
    // Point round-trip: 100 m east, 50 m north, 20 m up from origin.
    const Vec3 offset{100.0, 50.0, 20.0};
    const EcefPoint p = enu_local_to_point(f, offset);
    Vec3 local;
    CHECK(enu_point_to_local(f, p, local));
    CHECK_NEAR(local.x, offset.x, 1.0e-9);
    CHECK_NEAR(local.y, offset.y, 1.0e-9);
    CHECK_NEAR(local.z, offset.z, 1.0e-9);
    // Non-finite point rejects, out untouched.
    const Vec3 sentinel{1.0, 2.0, 3.0};
    Vec3 out = sentinel;
    CHECK(!enu_point_to_local(f, EcefPoint{std::nan(""), 0.0, 0.0}, out));
    CHECK(out.x == sentinel.x);
  }
}

// ---------------------------------------------------------------------------
// Suite: core_geo.conventions
// ---------------------------------------------------------------------------

static void suite_conventions() {
  g_suite = "core_geo.conventions";

  // --- legacy -> v2 mapping, applied exactly once (INV-21) ---
  {
    double p = 0.0;
    CHECK(legacy_pitch_to_v2(90.0, p));
    CHECK_NEAR(p, kPitchHorizonDeg, 0.0); // legacy 90 = horizon
    CHECK(legacy_pitch_to_v2(45.0, p));
    CHECK_NEAR(p, 45.0, 0.0);
    CHECK(legacy_pitch_to_v2(135.0, p));
    CHECK_NEAR(p, -45.0, 0.0);
    // Wall values: legacy 1 -> +89 zenith, legacy 179 -> -89 nadir.
    CHECK(legacy_pitch_to_v2(1.0, p));
    CHECK_NEAR(p, kPitchZenithWallDeg, 0.0);
    CHECK(legacy_pitch_to_v2(179.0, p));
    CHECK_NEAR(p, kPitchNadirWallDeg, 0.0);
  }

  // --- pole rejection leaves outputs untouched ---
  {
    const double sentinel_pitch = 123.0;
    double p = sentinel_pitch;
    CHECK(!legacy_pitch_to_v2(0.0, p));   // zenith wall crossed
    CHECK(p == sentinel_pitch);
    CHECK(!legacy_pitch_to_v2(0.5, p));   // maps to 89.5 > 89
    CHECK(p == sentinel_pitch);
    CHECK(!legacy_pitch_to_v2(180.0, p)); // nadir wall crossed
    CHECK(p == sentinel_pitch);
    CHECK(!legacy_pitch_to_v2(179.5, p));
    CHECK(p == sentinel_pitch);
    CHECK(!legacy_pitch_to_v2(-1.0, p));
    CHECK(p == sentinel_pitch);
    CHECK(!legacy_pitch_to_v2(std::nan(""), p));
    CHECK(p == sentinel_pitch);
    CHECK(!legacy_pitch_to_v2(std::numeric_limits<double>::infinity(), p));
    CHECK(p == sentinel_pitch);
    // Boundary helper: same rejection, whole struct untouched.
    const ViewAngles sentinel_view{-42.0, 17.0};
    ViewAngles out = sentinel_view;
    CHECK(!legacy_angles_to_view(0.0, 0.0, out));
    CHECK(out.pitch_deg == sentinel_view.pitch_deg &&
          out.yaw_deg == sentinel_view.yaw_deg);
    CHECK(!legacy_angles_to_view(90.0, std::nan(""), out));
    CHECK(out.pitch_deg == sentinel_view.pitch_deg);
  }

  // --- exactly-once discipline: double conversion is detectably wrong ---
  {
    // Legacy 60 converts once to v2 pitch 30. Feeding the v2 value back
    // through the legacy path yields 60 again: double conversion is
    // detectably wrong, which is why INV-21 pins single conversion.
    double once = 0.0;
    CHECK(legacy_pitch_to_v2(60.0, once));
    CHECK_NEAR(once, 30.0, 0.0);
    double twice = 0.0;
    CHECK(legacy_pitch_to_v2(once, twice));
    CHECK_NEAR(twice, 60.0, 0.0);
    CHECK(twice != once);
    // The boundary helper applies the conversion exactly once:
    // legacy 90 -> v2 0 (horizon), forward points north at yaw 0.
    ViewAngles view;
    CHECK(legacy_angles_to_view(90.0, 0.0, view));
    CHECK_NEAR(view.pitch_deg, 0.0, 0.0);
    CHECK_NEAR(view.yaw_deg, 0.0, 0.0);
    const Vec3 fwd = view_forward_enu(view);
    CHECK_NEAR(fwd.x, 0.0, 1.0e-12); // east
    CHECK_NEAR(fwd.y, 1.0, 1.0e-12); // north
    CHECK_NEAR(fwd.z, 0.0, 1.0e-12);
  }

  // --- pitch/yaw round-trip through the forward vector ---
  {
    static constexpr ViewAngles kCases[] = {
        {0.0, 0.0},
        {45.0, 135.0},
        {-89.0, 270.0},
        {89.0, -90.0},
        {-30.0, -170.0},
    };
    for (const ViewAngles& a : kCases) {
      CHECK(view_angles_are_valid(a));
      const Vec3 fwd = view_forward_enu(a);
      CHECK_NEAR(vec3_length(fwd), 1.0, 1.0e-12);
      ViewAngles back;
      CHECK(view_angles_from_forward_enu(fwd, back));
      CHECK_NEAR(back.pitch_deg, a.pitch_deg, 1.0e-9);
      // Yaw compares modulo 360 (270 and -90 are the same heading).
      CHECK_NEAR(normalize_yaw_deg(back.yaw_deg), normalize_yaw_deg(a.yaw_deg),
                 1.0e-9);
    }
    // Yaw 90 = east, yaw 180 = south (heading convention).
    ViewAngles east{0.0, 90.0};
    Vec3 ef = view_forward_enu(east);
    CHECK_NEAR(ef.x, 1.0, 1.0e-12);
    CHECK_NEAR(ef.y, 0.0, 1.0e-12);
    // Degenerate straight-up forward rejects (soft walls exclude it).
    const ViewAngles sentinel{-5.0, 5.0};
    ViewAngles out = sentinel;
    CHECK(!view_angles_from_forward_enu(Vec3{0.0, 0.0, 1.0}, out));
    CHECK(out.pitch_deg == sentinel.pitch_deg && out.yaw_deg == sentinel.yaw_deg);
    CHECK(!view_angles_from_forward_enu(Vec3{std::nan(""), 0.0, 0.0}, out));
  }

  // --- v2 -> legacy -> v2 round-trip ---
  {
    static constexpr double kPitches[] = {-89.0, -45.0, 0.0, 30.0, 89.0};
    for (double v2 : kPitches) {
      double legacy = 0.0;
      CHECK(v2_pitch_to_legacy(v2, legacy));
      double back = 0.0;
      CHECK(legacy_pitch_to_v2(legacy, back));
      CHECK_NEAR(back, v2, 0.0);
    }
    // Out-of-wall v2 pitch rejects, out untouched.
    double legacy = 42.0;
    CHECK(!v2_pitch_to_legacy(89.5, legacy));
    CHECK(legacy == 42.0);
    CHECK(!v2_pitch_to_legacy(-90.0, legacy));
    CHECK(legacy == 42.0);
  }

  // --- yaw normalization ---
  {
    CHECK_NEAR(normalize_yaw_deg(-90.0), 270.0, 0.0);
    CHECK_NEAR(normalize_yaw_deg(360.0 + 45.0), 45.0, 0.0);
    CHECK_NEAR(normalize_yaw_deg(0.0), 0.0, 0.0);
  }

  // --- validity ranges ---
  {
    CHECK(view_angles_are_valid(ViewAngles{89.0, 0.0}));
    CHECK(view_angles_are_valid(ViewAngles{-89.0, 359.0}));
    CHECK(!view_angles_are_valid(ViewAngles{89.5, 0.0}));
    CHECK(!view_angles_are_valid(ViewAngles{0.0, std::nan("")}));
  }
}

// ---------------------------------------------------------------------------
// Main: suite dispatch. No argument runs every registered suite.
// ---------------------------------------------------------------------------

struct SuiteEntry {
  const char* name;
  void (*fn)();
};

static constexpr SuiteEntry kSuites[] = {
    {"core_geo.math", suite_math},
    {"core_geo.geodetic", suite_geodetic},
    {"core_geo.enu", suite_enu},
    {"core_geo.conventions", suite_conventions},
};

int main(int argc, char** argv) {
  if (argc > 2) {
    std::printf("usage: test_core_geo [suite-name]\n");
    return 1;
  }
  int run_failures = 0;
  int run_checks = 0;
  if (argc == 2) {
    bool found = false;
    for (const SuiteEntry& s : kSuites) {
      if (std::strcmp(argv[1], s.name) == 0) {
        found = true;
        s.fn();
        break;
      }
    }
    if (!found) {
      std::printf("unknown suite: %s\n", argv[1]);
      std::printf("registered suites:\n");
      for (const SuiteEntry& s : kSuites) {
        std::printf("  %s\n", s.name);
      }
      return 1;
    }
  } else {
    for (const SuiteEntry& s : kSuites) {
      s.fn();
    }
  }
  run_failures = g_failures;
  run_checks = g_checks;
  std::printf("%s: %d checks, %d failures\n", argc == 2 ? argv[1] : "all suites",
              run_checks, run_failures);
  return run_failures == 0 ? 0 : 1;
}