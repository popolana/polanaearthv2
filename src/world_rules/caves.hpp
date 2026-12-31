// caves.hpp - the pure cave/world-field predicate (Gate 04).
//
// Default OFF (INV-14 flag-OFF parity): WorldFieldParams defaults
// caves_enabled = false; with the flag OFF the world field is
// uniformly solid (no carving; the builder carve pass is skipped -
// the flag-OFF byte identity measured at Gate 13). The predicate
// SHAPE never changes with the flag (INV-19 purity).
//
// Q7 budget shape (ARCHITECTURE.md Q7 - pinned numeric ceilings,
// stated before implementation, rule 8):
//   - world-field evaluation (cave predicate + noise): target <= 8 ms
//     per chunk on one worker; HARD ceiling 16 ms per chunk.
//   - total chunk build with caves ON: target <= 14 ms per chunk;
//     hard ceiling 20 ms per chunk.
//   - measured by polana_bench at Gate 13; a miss reduces cave
//     evaluation RESOLUTION (2x2x2 voxel blocks,
//     kCaveResolutionReductionBlock) - NEVER the predicate shape
//     (INV-19 purity).
// Mandated techniques (all present below): band skipping (evaluate
// caves only below surface - 8 voxels, kCaveBandSkipVoxels),
// permutation-table value noise (no trig per sample), no allocation
// inside the predicate.
//
// INV-19 purity: the predicate consumes ONLY ECEF world positions
// (meters) - no lon/lat coordinate seam can enter, so pole/
// antimeridian isotropy holds by construction. No allocation, no
// threads, no I/O; deterministic.
#pragma once

#include <cstdint>

#include "core_geo/ecef.hpp"
#include "world_rules/constants.hpp"
#include "world_rules/lattice.hpp"

namespace polanaearth::world {

// ---------------------------------------------------------------------------
// PINNED constants (quoted from docs/ARCHITECTURE.md Q7; rule 8)
// ---------------------------------------------------------------------------

// Q7 world-field evaluation budget (ms per chunk, one worker).
inline constexpr double kWorldFieldTargetMsPerChunk = 8.0;
inline constexpr double kWorldFieldHardCeilingMsPerChunk = 16.0;

// Q7 total chunk build with caves ON budget (ms per chunk).
inline constexpr double kChunkBuildCavesOnTargetMsPerChunk = 14.0;
inline constexpr double kChunkBuildCavesOnHardCeilingMsPerChunk = 20.0;

// Q7 band-skip bound: caves are evaluated only below surface - 8
// voxels (the ONE evaluation bound; cave_band_skip_gz below).
inline constexpr std::int32_t kCaveBandSkipVoxels = 8;

// Q7 resolution-reduction fallback block: 2x2x2 voxel blocks. A
// budget miss reduces RESOLUTION only - never the predicate shape.
inline constexpr std::int32_t kCaveResolutionReductionBlock = 2;

// ---------------------------------------------------------------------------
// DESIGN constants (Gate 04; named + commented)
// ---------------------------------------------------------------------------

// Permutation-table generation seed (LCG Fisher-Yates rule cited
// below): the table was generated offline by this deterministic rule
// and embedded as a literal - no runtime initialization, no
// allocation. Bijectivity (all 256 values 0..255 exactly once) is
// asserted by world_fields.purity.
inline constexpr std::uint32_t kPermTableSeed = 20261231;

// Noise design constants (Gate 04): feature scale (inverse meters),
// carve fraction (noise below the fraction is cave air), default
// octave count, octave envelope.
inline constexpr double kCaveNoiseScaleInvMDefault = 1.0 / 512.0;
inline constexpr double kCaveAirFractionDefault = 0.30;
inline constexpr std::int32_t kCaveNoiseOctavesDefault = 2;
inline constexpr std::int32_t kCaveNoiseOctavesMin = 1;
inline constexpr std::int32_t kCaveNoiseOctavesMax = 4;

// Coordinate-envelope guard (boundary discipline): the octave stack
// feeds floor() coordinates up to |ECEF| * noise_scale_inv_m *
// 2^(noise_octaves - 1). Beyond 2^52 (the largest integer exactly
// representable in binary64) the floor-to-int64 cast is not
// guaranteed well-defined, so validate_params_and_ecef rejects any
// params/position pair whose largest coordinate exceeds this
// envelope. Default params sit far inside it (~25k: 6.4e6 m *
// (1/512) * 2).
inline constexpr double kCaveNoiseCoordEnvelope = 4503599627370496.0;

// The permutation table: bijective 0..255, generated offline by the
// documented deterministic rule (seed kPermTableSeed; LCG
// seed = (seed * 1103515245 + 12345) mod 2^31; Fisher-Yates from
// i = 255 down to 1 with j = seed mod (i + 1)). Embedded literal:
// pure data, no runtime init.
inline constexpr std::uint8_t kPermTable[256] = {
    158, 43, 179, 35, 7, 252, 126, 181, 17, 101, 52, 202, 46, 93, 134, 227,
    250, 127, 210, 23, 229, 222, 113, 130, 90, 4, 91, 185, 3, 105, 146, 39,
    5, 45, 60, 8, 242, 139, 1, 95, 150, 57, 61, 59, 65, 67, 203, 71, 63,
    166, 226, 251, 11, 129, 55, 58, 196, 132, 48, 118, 215, 243, 54, 122,
    173, 187, 214, 149, 107, 224, 233, 79, 37, 238, 218, 237, 206, 221, 177,
    86, 178, 62, 110, 162, 2, 87, 231, 125, 72, 26, 29, 148, 109, 155, 147,
    99, 119, 40, 117, 103, 84, 163, 25, 188, 14, 236, 97, 123, 165, 201, 83,
    199, 98, 193, 234, 235, 111, 6, 121, 171, 18, 28, 76, 254, 75, 131, 85,
    135, 145, 30, 89, 142, 69, 228, 137, 143, 186, 245, 133, 195, 230, 138,
    175, 153, 38, 42, 19, 213, 96, 94, 246, 136, 157, 159, 115, 120, 169,
    216, 9, 183, 49, 10, 244, 190, 78, 180, 112, 247, 194, 56, 53, 189, 31,
    140, 51, 239, 184, 102, 172, 255, 167, 44, 13, 191, 116, 114, 77, 12,
    176, 217, 100, 64, 0, 197, 27, 104, 208, 34, 24, 225, 164, 144, 21, 168,
    151, 82, 205, 209, 73, 223, 66, 220, 170, 68, 174, 152, 74, 80, 81, 249,
    20, 92, 33, 160, 22, 192, 15, 212, 240, 182, 207, 16, 41, 198, 253, 88,
    161, 154, 141, 32, 50, 156, 232, 204, 241, 108, 219, 128, 36, 200, 47,
    248, 106, 70, 211, 124};

// ---------------------------------------------------------------------------
// Field parameters and evaluation entry points
// ---------------------------------------------------------------------------

enum class WorldFieldError : std::uint8_t {
  None = 0,
  NonFiniteInput = 1,    // NaN/Inf ECEF or height
  InvalidParams = 2,     // non-finite scale/fraction, octaves out of
                         // the [1, 4] envelope, scale <= 0
  DegenerateRadius = 3,  // |ECEF| <= 0: not a world position
  HeightOutOfRange = 4,  // height outside the DEM decode domain
  GeodeticInvalid = 5,   // geodetic input non-finite or beyond the
                         // 89.9 soft pole wall
};

struct WorldFieldStatus {
  bool ok = false;
  WorldFieldError error = WorldFieldError::None;

  [[nodiscard]] constexpr bool has_error() const noexcept { return !ok; }
};

// Field parameters (pure value type). caves_enabled defaults OFF
// (INV-14).
struct WorldFieldParams {
  bool caves_enabled = false;  // INV-14 default OFF
  double noise_scale_inv_m = kCaveNoiseScaleInvMDefault;
  double cave_air_fraction = kCaveAirFractionDefault;
  std::int32_t noise_octaves = kCaveNoiseOctavesDefault;
};

// Pure single-octave 3D permutation-table value noise (no trig, no
// allocation): lattice values hashed through kPermTable, trilinear
// lerp. Input coordinates in noise units; output in [0, 1].
[[nodiscard]] double cave_value_noise_3d(double x, double y,
                                         double z) noexcept;

// The multi-octave world-field noise over an ECEF position
// (meters): octaves stack at 2x frequency with half amplitude each
// (DESIGN constant envelope). Validates params + ECEF. Rejects (out
// untouched): NonFiniteInput, InvalidParams, DegenerateRadius.
[[nodiscard]] WorldFieldStatus cave_field_noise_ecef(
    const WorldFieldParams& params, const geo::EcefPoint& ecef,
    double& out_noise);

// The pure cave/world-field predicate (INV-19): ECEF-only inputs -
// the field is a pure function of the ECEF world position, so no
// lon/lat coordinate seam can enter (pole/antimeridian isotropy by
// construction). Absolute-MSL bedrock floor (Gate 13): positions
// below kBedrockTopMslM (radial height above the mean sphere) are
// solid bedrock and skip cave evaluation. Otherwise the voxel is
// cave air when the field noise is below cave_air_fraction.
// NOTE: band skipping is the CALLER-side evaluation bound (the
// predicate is pure and knows no surface); see cave_should_evaluate.
// Rejects (out untouched): NonFiniteInput, InvalidParams,
// DegenerateRadius.
[[nodiscard]] WorldFieldStatus cave_field_is_air_ecef(
    const WorldFieldParams& params, const geo::EcefPoint& ecef,
    bool& out_is_air);

// The flag-honoring evaluation entry (INV-14): caves OFF (default)
// -> the field is uniformly solid (no carving; the builder carve
// pass is skipped - flag-OFF byte identity, Gate 13); caves ON ->
// the pure predicate applies. Rejects (out untouched): same as
// cave_field_is_air_ecef.
[[nodiscard]] WorldFieldStatus world_field_is_solid(
    const WorldFieldParams& params, const geo::EcefPoint& ecef,
    bool& out_solid);

// Convenience builder path (the SAME expression tree, INV-02):
// geodetic + absolute-MSM height -> ECEF at (mean sphere radius +
// height, C1) -> the ECEF-only predicate. Rejects (out untouched):
// NonFiniteInput, InvalidParams, HeightOutOfRange, DegenerateRadius.
[[nodiscard]] WorldFieldStatus cave_field_is_air_geodetic(
    const WorldFieldParams& params, const geo::GeodeticPoint& g,
    double height_m, bool& out_is_air);

// --- Q7 evaluation helpers (pure) ----------------------------------------

// Q7 band skipping (the ONE evaluation bound): cave evaluation
// applies only at or below (surface_gz - kCaveBandSkipVoxels).
[[nodiscard]] constexpr std::int32_t cave_band_skip_gz(
    std::int32_t surface_gz) noexcept {
  return surface_gz - kCaveBandSkipVoxels;
}

// True when a voxel at gz should be cave-evaluated given the column
// surface gz (false above the skip band - those voxels keep the
// surface material). Pure.
[[nodiscard]] constexpr bool cave_should_evaluate(std::int32_t gz,
                                                  std::int32_t surface_gz) noexcept {
  return gz <= cave_band_skip_gz(surface_gz);
}

// Q7 resolution-reduction fallback helper: the base gz of the
// kCaveResolutionReductionBlock^3 voxel block containing gz (floor
// division, sign-correct for negative MSL gz). A budget miss reduces
// RESOLUTION only - never the predicate shape (INV-19). Pure.
[[nodiscard]] constexpr std::int32_t cave_resolution_block_base_gz(
    std::int32_t gz) noexcept {
  const std::int64_t block = lattice_floor_div_i64(
      static_cast<std::int64_t>(gz), kCaveResolutionReductionBlock);
  return static_cast<std::int32_t>(block * kCaveResolutionReductionBlock);
}

}  // namespace polanaearth::world