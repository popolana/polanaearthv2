// caves.cpp - the pure cave/world-field predicate (Gate 04). Pure:
// no I/O, no threads, no allocation inside the predicate, no trig
// per sample (permutation-table value noise); bool + status/out-
// parameters; out-parameters left untouched on failure; never
// throws.
#include "world_rules/caves.hpp"

#include <cmath>

#include "core_geo/ecef.hpp"
#include "core_geo/math.hpp"

namespace polanaearth::world {

namespace {

// Terrarium decode domain bounds (DATA_FORMATS.md section 4); cited
// per rule 8 (the data_layer sentinel constant is not imported: the
// caves module consumes ECEF positions, not DEM currency directly).
constexpr double kDemDomainMinM = -32768.0;
constexpr double kDemDomainMaxExclusiveM = 32768.0;

// One permutation-table corner hash: p[(p[(p[z] + y) + x)] scaled to
// [0, 1]. Two's-complement masking of negative lattice coordinates
// is deterministic (e.g. -1 & 255 == 255).
constexpr double corner_value(std::int64_t x, std::int64_t y,
                              std::int64_t z) noexcept {
  const std::uint32_t a = kPermTable[static_cast<std::uint32_t>(z & 255)];
  const std::uint32_t b =
      kPermTable[(a + static_cast<std::uint32_t>(y & 255)) & 255];
  const std::uint32_t c =
      kPermTable[(b + static_cast<std::uint32_t>(x & 255)) & 255];
  return static_cast<double>(c) / 255.0;
}

// Linear interpolation (no trig): a + (b - a) * t.
constexpr double lerp(double a, double b, double t) noexcept {
  return a + (b - a) * t;
}

WorldFieldStatus validate_params_and_ecef(const WorldFieldParams& params,
                                          const geo::EcefPoint& ecef,
                                          WorldFieldStatus& out) {
  if (!std::isfinite(ecef.x) || !std::isfinite(ecef.y) ||
      !std::isfinite(ecef.z)) {
    out.error = WorldFieldError::NonFiniteInput;
    return out;
  }
  const double radial_sq =
      ecef.x * ecef.x + ecef.y * ecef.y + ecef.z * ecef.z;
  if (!std::isfinite(radial_sq) || radial_sq <= 0.0) {
    out.error = WorldFieldError::DegenerateRadius;
    return out;
  }
  if (!std::isfinite(params.noise_scale_inv_m) ||
      !(params.noise_scale_inv_m > 0.0)) {
    out.error = WorldFieldError::InvalidParams;
    return out;
  }
  if (!std::isfinite(params.cave_air_fraction) ||
      params.cave_air_fraction < 0.0 || params.cave_air_fraction > 1.0) {
    out.error = WorldFieldError::InvalidParams;
    return out;
  }
  if (params.noise_octaves < kCaveNoiseOctavesMin ||
      params.noise_octaves > kCaveNoiseOctavesMax) {
    out.error = WorldFieldError::InvalidParams;
    return out;
  }
  // Coordinate-envelope guard: the largest coordinate fed to the
  // floor() casts is sqrt(radial_sq) * scale * 2^(octaves - 1);
  // beyond kCaveNoiseCoordEnvelope that cast is not guaranteed
  // well-defined, so reject loudly (out untouched).
  const double max_coord =
      std::sqrt(radial_sq) * params.noise_scale_inv_m *
      std::ldexp(1.0, params.noise_octaves - 1);
  if (!(max_coord <= kCaveNoiseCoordEnvelope)) {
    out.error = WorldFieldError::InvalidParams;
    return out;
  }
  out.ok = true;
  return out;
}

}  // namespace

double cave_value_noise_3d(double x, double y, double z) noexcept {
  // No trig, no allocation: floor + perm-table hashes + trilinear
  // lerp only.
  const std::int64_t xi = static_cast<std::int64_t>(std::floor(x));
  const std::int64_t yi = static_cast<std::int64_t>(std::floor(y));
  const std::int64_t zi = static_cast<std::int64_t>(std::floor(z));
  const double fx = x - static_cast<double>(xi);
  const double fy = y - static_cast<double>(yi);
  const double fz = z - static_cast<double>(zi);

  const double c000 = corner_value(xi, yi, zi);
  const double c100 = corner_value(xi + 1, yi, zi);
  const double c010 = corner_value(xi, yi + 1, zi);
  const double c110 = corner_value(xi + 1, yi + 1, zi);
  const double c001 = corner_value(xi, yi, zi + 1);
  const double c101 = corner_value(xi + 1, yi, zi + 1);
  const double c011 = corner_value(xi, yi + 1, zi + 1);
  const double c111 = corner_value(xi + 1, yi + 1, zi + 1);

  const double c00 = lerp(c000, c100, fx);
  const double c10 = lerp(c010, c110, fx);
  const double c01 = lerp(c001, c101, fx);
  const double c11 = lerp(c011, c111, fx);
  const double c0 = lerp(c00, c10, fy);
  const double c1 = lerp(c01, c11, fy);
  return lerp(c0, c1, fz);
}

WorldFieldStatus cave_field_noise_ecef(const WorldFieldParams& params,
                                       const geo::EcefPoint& ecef,
                                       double& out_noise) {
  WorldFieldStatus status;
  const WorldFieldStatus validated =
      validate_params_and_ecef(params, ecef, status);
  if (validated.has_error()) {
    return validated;
  }
  // Multi-octave stack (DESIGN constant envelope): each octave 2x
  // frequency, half amplitude, normalized by the amplitude sum.
  double value = 0.0;
  double norm = 0.0;
  double amplitude = 1.0;
  double frequency = params.noise_scale_inv_m;
  for (std::int32_t octave = 0; octave < params.noise_octaves; ++octave) {
    value += amplitude * cave_value_noise_3d(ecef.x * frequency,
                                             ecef.y * frequency,
                                             ecef.z * frequency);
    norm += amplitude;
    amplitude *= 0.5;
    frequency *= 2.0;
  }
  out_noise = value / norm;
  status.ok = true;
  return status;
}

WorldFieldStatus cave_field_is_air_ecef(const WorldFieldParams& params,
                                        const geo::EcefPoint& ecef,
                                        bool& out_is_air) {
  WorldFieldStatus status;
  const WorldFieldStatus validated =
      validate_params_and_ecef(params, ecef, status);
  if (validated.has_error()) {
    return validated;
  }
  // Absolute-MSL bedrock floor (Gate 13): radial height above the
  // mean sphere below kBedrockTopMslM is solid bedrock - the seam-
  // free radial form, never a lon/lat form.
  const double radial = std::sqrt(ecef.x * ecef.x + ecef.y * ecef.y +
                                  ecef.z * ecef.z);
  const double height_m = radial - geo::kEarthMeanRadiusM;
  if (height_m < kBedrockTopMslM) {
    out_is_air = false;  // solid bedrock; cave evaluation skipped
    status.ok = true;
    return status;
  }
  double noise = 0.0;
  const WorldFieldStatus noise_status =
      cave_field_noise_ecef(params, ecef, noise);
  if (noise_status.has_error()) {
    return noise_status;
  }
  out_is_air = noise < params.cave_air_fraction;
  status.ok = true;
  return status;
}

WorldFieldStatus world_field_is_solid(const WorldFieldParams& params,
                                      const geo::EcefPoint& ecef,
                                      bool& out_solid) {
  WorldFieldStatus status;
  const WorldFieldStatus validated =
      validate_params_and_ecef(params, ecef, status);
  if (validated.has_error()) {
    return validated;
  }
  if (!params.caves_enabled) {
    // INV-14 flag-OFF parity: uniformly solid, no carving; the
    // builder carve pass is skipped entirely.
    out_solid = true;
    status.ok = true;
    return status;
  }
  bool is_air = false;
  const WorldFieldStatus air_status =
      cave_field_is_air_ecef(params, ecef, is_air);
  if (air_status.has_error()) {
    return air_status;
  }
  out_solid = !is_air;
  status.ok = true;
  return status;
}

WorldFieldStatus cave_field_is_air_geodetic(const WorldFieldParams& params,
                                            const geo::GeodeticPoint& g,
                                            double height_m,
                                            bool& out_is_air) {
  WorldFieldStatus status;
  if (!geo::geodetic_is_valid(g)) {
    status.error = WorldFieldError::GeodeticInvalid;
    return status;
  }
  if (!std::isfinite(height_m) || height_m < kDemDomainMinM ||
      height_m >= kDemDomainMaxExclusiveM) {
    status.error = WorldFieldError::HeightOutOfRange;
    return status;
  }
  // The SAME expression tree as the builder (INV-02): ECEF at
  // (mean sphere radius + absolute MSL height, C1).
  geo::EcefPoint ecef;
  if (!geo::ecef_from_geodetic(g, geo::kEarthMeanRadiusM + height_m, ecef)) {
    // Unreachable after the validations above (geodetic valid,
    // radius > 0); kept loud per the boundary discipline.
    status.error = WorldFieldError::DegenerateRadius;
    return status;
  }
  return cave_field_is_air_ecef(params, ecef, out_is_air);
}

}  // namespace polanaearth::world