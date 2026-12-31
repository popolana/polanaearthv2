// lattice.hpp - world-fixed phase-locked lattice addressing (Gate 04).
//
// Q1 (ARCHITECTURE.md): the lattice is WORLD-FIXED - absolute lon/lat
// cells with an absolute-MSL gz. C2 (INV-05): phase and cell-width
// derivation use ONE global fixed reference cos(45 deg) at EVERY
// latitude, tier, anchor; no per-row cos, no per-anchor reference.
// The lattice cell angular width is the SAME at every latitude (zero
// per-row drift); the PHYSICAL width varies with latitude as
// cos(lat)/cos(45) - bounded, deterministic, and absorbed because
// lattice cells are address units, not meters; great-circle meters
// are used for band distances (tiers.hpp).
//
// INV-04: gz quantization is ABSOLUTE MSL (floor semantics over the
// whole domain, never per-chunk relative); adjacent-chunk edge height
// delta is exactly 0 because both sides re-derive the SAME expression
// tree (INV-02/INV-03 - the queried==meshed seam).
//
// The three latitude limits are DISTINCT and never conflated
// (ARCHITECTURE.md section 7):
//   - 89.9 deg: walk soft wall (core_geo kPoleSoftLimitDeg, single
//     source, never duplicated here);
//   - 85.05112878 deg: Web Mercator DEM clamp (constants.hpp
//     kMercatorDemClampLatDeg);
//   - 84.9 deg: voxel lattice / atlas bound (constants.hpp
//     kLatticeAtlasBoundLatDeg).
//
// Reserved future seam (design-only, do NOT implement early -
// ARCHITECTURE.md section 7): the canonical editable cell ID
// (tier-0 cell address + absolute-MSL gz) shared by future dig/build.
// The types below are its intended ingredients; the struct itself is
// intentionally absent at Gate 04.
//
// Pure module: no I/O, no GPU, no windowing, no network, no threads,
// no third-party dependency. Error signalling is bool + status/
// out-parameters; corrupt inputs are rejected with an error code,
// never silently accepted, never thrown across module boundaries.
#pragma once

#include <cstdint>

#include "core_geo/geodetic.hpp"
#include "world_rules/constants.hpp"

namespace polanaearth::world {

enum class LatticeError : std::uint8_t {
  None = 0,
  NonFiniteInput = 1,      // NaN/Inf lon, lat, or height
  PoleWallExceeded = 2,    // |lat| > 89.9 (core_geo soft pole wall)
  LatticeBoundExceeded = 3,  // |lat| > 84.9 (lattice-atlas bound)
  CellIndexOutOfRange = 4,   // hand-built cell index outside the grid
  HeightOutOfRange = 5,      // outside the Terrarium decode domain
};

struct LatticeStatus {
  bool ok = false;
  LatticeError error = LatticeError::None;

  [[nodiscard]] constexpr bool has_error() const noexcept { return !ok; }
};

// A lattice cell address: absolute lon/lat cell indices at the
// finest tier (tier 0).
// - lon_index in [0, kLatticeLonCellCount): phase origin lon = 0,
//   eastward; the index space is cyclic at the 0/360 meridian.
// - lat_index is signed: floor(lat / dlat), rows measured from the
//   equator; valid range [-kLatticeLatRowCount/2, kLatticeLatRowCount/2).
struct LatticeCell {
  std::int64_t lon_index = 0;
  std::int64_t lat_index = 0;
};

[[nodiscard]] constexpr bool operator==(const LatticeCell a,
                                        const LatticeCell b) noexcept {
  return a.lon_index == b.lon_index && a.lat_index == b.lat_index;
}

// True when (lon_deg, lat_deg) are finite and |lat_deg| <=
// geo::kPoleSoftLimitDeg (89.9). The lon value may be any finite
// number (it is wrapped by the expressions below).
[[nodiscard]] bool lattice_lonlat_is_valid(double lon_deg,
                                           double lat_deg) noexcept;

// True when the point is inside the lattice-atlas bound as well:
// finite, |lat| <= 84.9 (kLatticeAtlasBoundLatDeg). Distinct predicate
// from the 89.9 soft wall - the two limits are never conflated.
[[nodiscard]] bool lattice_lonlat_within_atlas_bound(
    double lon_deg, double lat_deg) noexcept;

// --- The ONE expression tree (INV-02) ------------------------------------
// Builders AND queries MUST derive cell addresses, cell centers, and
// gz through these exact primitives - verbatim, no variants, no
// re-implementation. test_world_rules lattice.expr_identity proves
// the identity over dense boundary grids (builder-style expression
// vs query-style re-derivation).

// The cell-address expression:
//   lon01 = lon normalized into [0, 360)
//   lon_index = floor(lon01 / kLatticeCellDeg)
//   lat_index = floor(lat / kLatticeCellDeg)
// Rejects (out untouched): NonFiniteInput, PoleWallExceeded.
[[nodiscard]] LatticeStatus lattice_cell_from_lonlat(double lon_deg,
                                                     double lat_deg,
                                                     LatticeCell& out_cell);

// The cell-center expression (the ONE center definition, consumed by
// the tier rule and the column surface rule - no variants):
//   lon_c = geo::normalize_lon_deg((lon_index + 0.5) * kLatticeCellDeg)
//   lat_c = (lat_index + 0.5) * kLatticeCellDeg
// Rejects (out untouched): CellIndexOutOfRange (hand-built index out
// of the grid), NonFiniteInput (impossible for a valid index, kept
// for the boundary discipline), PoleWallExceeded (a cell whose center
// lies beyond the 89.9 soft wall - cells exist as addresses up to the
// pole, but centers beyond the wall cannot be expressed).
[[nodiscard]] LatticeStatus lattice_cell_center_lonlat(
    const LatticeCell& cell, geo::GeodeticPoint& out_center);

// The absolute-MSL gz expression (INV-04):
//   gz = floor(height_m / kVoxelSizeM)
// Floor semantics (NEVER trunc): voxel k spans [k * kVoxelSizeM,
// (k + 1) * kVoxelSizeM); negative MSL (Dead Sea class) quantizes
// symmetrically below zero. The height domain is the Terrarium decode
// domain [-32768, +32768) (DATA_FORMATS.md section 4); anything
// outside is rejected (HeightOutOfRange), never silently accepted.
// The nodata sentinel -32768.0 IS inside the domain and quantizes to
// gz -32768; sentinel HEIGHTS are holes by coverage discipline
// (column.hpp), never by quantization.
[[nodiscard]] LatticeStatus lattice_gz_from_height_m(double height_m,
                                                     std::int32_t& out_gz);

// Inverse of the gz expression: the half-open absolute-MSM height
// range of voxel gz, [gz * kVoxelSizeM, (gz + 1) * kVoxelSizeM).
// Rejects (out untouched): HeightOutOfRange (gz outside the
// quantizable domain of the Terrarium decode range).
[[nodiscard]] LatticeStatus lattice_gz_height_range_m(std::int32_t gz,
                                                      double& out_min_m,
                                                      double& out_max_m);

// --- C2 one-reference-cos cell-width expressions -------------------------

// Physical cell width (m) of a tier-0 cell at latitude lat:
//   width_m = kLatticeCellDeg * geo::meters_per_degree_lon_at_lat(lat)
// where meters_per_degree_lon_at_lat is the core_geo C2 form
// kMetersPerDegreeLat * cos(lat)/cos(45 deg) (single source, never
// forked). The reference cos(45 deg) is used at EVERY latitude, tier,
// anchor (C2): no per-row cos, no per-anchor reference.
// Explicit checkpoints (C2, tested by seams.adjacent):
//   equator approach: ~1.41x wider physical cells than at 45 deg;
//   pole approach: lon cells converge physically but stay fixed-width
//   in the lattice (the angular width below never varies).
// Rejects (out untouched): NonFiniteInput, PoleWallExceeded.
[[nodiscard]] LatticeStatus lattice_cell_width_m_at_lat(double lat_deg,
                                                        double& out_width_m);

// The angular cell width (deg) at latitude lat: ALWAYS kLatticeCellDeg
// (INV-05 zero per-row drift: no per-row cos exists anywhere). The
// check is loud (invalid lat rejected) so callers cannot paper over
// bad input with a per-row width.
[[nodiscard]] LatticeStatus lattice_cell_lon_width_deg_at_lat(
    double lat_deg, double& out_width_deg);

// The lon index cyclically adjacent to lon_index (the index space
// [0, kLatticeLonCellCount) is cyclic at the 0/360 meridian; the
// antimeridian at index kLatticeLonCellCount/2 is a plain +1 step -
// phase-locked, no wrap there (C2 antimeridian phase continuity).
// Rejects (out untouched): CellIndexOutOfRange.
[[nodiscard]] LatticeStatus lattice_lon_neighbor(std::int64_t lon_index,
                                                 std::int64_t& out_neighbor);

// Floor division (b > 0): the sign-correct integer floor used by the
// tier subdivision (tiers.hpp) and the cave resolution block
// (caves.hpp). Precondition: b > 0 (callers validate).
[[nodiscard]] constexpr std::int64_t lattice_floor_div_i64(
    std::int64_t a, std::int64_t b) noexcept {
  const std::int64_t q = a / b;
  const std::int64_t r = a % b;
  return (r != 0 && ((r < 0) != (b < 0))) ? q - 1 : q;
}

// True when cell is a valid lattice cell address (lon_index in
// [0, kLatticeLonCellCount), lat_index in
// [-kLatticeLatRowCount/2, kLatticeLatRowCount/2)).
[[nodiscard]] constexpr bool lattice_cell_is_valid(const LatticeCell cell) noexcept {
  return cell.lon_index >= 0 &&
         cell.lon_index < kLatticeLonCellCount &&
         cell.lat_index >= -(kLatticeLatRowCount / 2) &&
         cell.lat_index < (kLatticeLatRowCount / 2);
}

}  // namespace polanaearth::world