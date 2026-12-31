// constants.hpp - world_rules pinned + derived constants (Gate 04).
//
// Rule 8 discipline: every PINNED number quotes its source (docs/
// ARCHITECTURE.md, docs/DATA_FORMATS.md) and is never re-derived or
// "corrected". Every NEW constant introduced by this gate is named
// and commented as a DESIGN constant. Every DERIVED constant is
// single-sourced from the core_geo constants (mean radius R =
// 6,371,000 m, C1; kMetersPerDegreeLat) - never a hardcoded duplicate
// (INV-23), and cross-checked by the helpers at the bottom of this
// header (tests/test_constants.cpp -> constants.crosscheck).
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>

#include "core_geo/earth.hpp"

namespace polanaearth::world {

// ---------------------------------------------------------------------------
// PINNED constants (quoted from docs; never re-derived)
// ---------------------------------------------------------------------------

// Latitude limit 2 of 3: the Web Mercator Terrarium DEM clamp (deg).
// Source: docs/ARCHITECTURE.md section 7 + C2 and docs/DATA_FORMATS.md
// section 4 ("latitude clamp 85.05112878"). Distinct from, and never
// conflated with, the 89.9 deg walk soft wall (core_geo
// kPoleSoftLimitDeg - the single source, never duplicated here) and
// the 84.9 deg lattice-atlas bound below.
inline constexpr double kMercatorDemClampLatDeg = 85.05112878;

// Latitude limit 3 of 3: the voxel lattice / atlas coverage bound
// (deg). Source: docs/ARCHITECTURE.md section 7 + C2 ("voxel lattice
// and DEM tiles are bounded to |lat| <= 84.9 deg (the verified atlas
// bound)").
inline constexpr double kLatticeAtlasBoundLatDeg = 84.9;

// ---------------------------------------------------------------------------
// DESIGN constants (introduced by Gate 04; named + commented)
// ---------------------------------------------------------------------------

// Lattice cell counts: phase-locked power-of-two grids (Q1). The
// antimeridian phase continuity (C2) requires 360 / dlon and
// 180 / dlat to be EXACT integers; powers of two are exactly
// representable in binary64 and keep every cell boundary an exact
// multiple of the cell width.
//   dlon = 360 / kLatticeLonCellCount = 0.001373291015625 deg (exact)
//   dlat = 180 / kLatticeLatRowCount  = the same value (square cells
//   in address space; C2 physical width varies with latitude).
inline constexpr std::int64_t kLatticeLonCellCount = 262144;  // 2^18
inline constexpr std::int64_t kLatticeLatRowCount = 131072;   // 2^17

// Voxel size for the absolute-MSL gz quantization (INV-04): voxel k
// spans the absolute-MSM height range [k * kVoxelSizeM,
// (k + 1) * kVoxelSizeM). DESIGN constant (Gate 04).
inline constexpr double kVoxelSizeM = 1.0;

// Bedrock (Gate 13 absolute-MSL bedrock floor): the absolute-MSM
// ceiling below which the world field is solid bedrock and cave
// evaluation is skipped. DESIGN constant (Gate 04); cross-checked as
// a derived gz in constants.crosscheck.
inline constexpr double kBedrockTopMslM = -1500.0;

// ---------------------------------------------------------------------------
// DERIVED constants (INV-23; single-sourced from core_geo, never
// hardcoded duplicates)
// ---------------------------------------------------------------------------

// Derived: the ONE lattice cell angular width (deg), dlon = dlat
// (square cells in address space). C2: the SAME width at EVERY
// latitude, tier, anchor - no per-row cos, no per-anchor reference.
// Derived from kLatticeLonCellCount (and identically from
// kLatticeLatRowCount; constants.crosscheck proves both).
inline constexpr double kLatticeCellDeg =
    360.0 / static_cast<double>(kLatticeLonCellCount);

// Derived: physical cell width (m) at the C2 reference latitude
// 45 deg. At 45 deg the cos(lat)/cos(45) factor is exactly 1, so the
// reference width is dlon * kMetersPerDegreeLat (kMetersPerDegreeLat
// is itself derived from the mean radius, core_geo earth.hpp).
inline constexpr double kLatticeCellWidthRefM =
    kLatticeCellDeg * geo::kMetersPerDegreeLat;

// Derived: walk jump impulse (m/s) from gravity and jump height
// (INV-23; consumed by Gate 10 walk_physics.derived):
//   v = sqrt(2 * g * h)
// kGravityMPerS2 and kJumpHeightM are DESIGN constants (Gate 04).
// The impulse is an inline const initialized at static-init time
// (std::sqrt is not constexpr on the MSVC toolset; the value is
// fixed for the process lifetime and never mutated).
inline constexpr double kGravityMPerS2 = 9.80665;
inline constexpr double kJumpHeightM = 1.2;
inline const double kJumpImpulseMPerS =
    std::sqrt(2.0 * kGravityMPerS2 * kJumpHeightM);

// ---------------------------------------------------------------------------
// INV-23 cross-check helpers (the core_geo conventions.hpp pattern:
// bool + out-parameter; on failure abs_err_out carries the measured
// absolute error; never throws)
// ---------------------------------------------------------------------------

// Cross-checks a quoted lattice cell angular width (deg) against the
// derived value 360 / kLatticeLonCellCount.
bool crosscheck_lattice_cell_deg(double quoted_deg, double rel_tol,
                                 double& abs_err_out);

// Cross-checks a quoted reference cell width (m) against the derived
// value kLatticeCellDeg * kMetersPerDegreeLat (never a hardcoded
// duplicate).
bool crosscheck_cell_width_ref_m(double quoted_width_m, double rel_tol,
                                 double& abs_err_out);

// Cross-checks a quoted jump impulse (m/s) against sqrt(2*g*h)
// derived from kGravityMPerS2 / kJumpHeightM (INV-23).
bool crosscheck_jump_impulse(double quoted_impulse_m_per_s, double rel_tol,
                             double& abs_err_out);

// Cross-checks a quoted bedrock-top gz against the lattice gz
// expression evaluated at kBedrockTopMslM (INV-04 + INV-23).
bool crosscheck_bedrock_top_gz(std::int32_t quoted_gz,
                               std::int32_t& abs_err_out);

// Cross-checks a quoted meters-per-degree-latitude value against the
// core_geo derived kMetersPerDegreeLat, reusing the core_geo helper
// conventions.hpp crosscheck_meters_per_degree (single source, never
// forked).
bool crosscheck_meters_per_deg(double quoted_m_per_deg, double rel_tol,
                               double& abs_err_out);

}  // namespace polanaearth::world