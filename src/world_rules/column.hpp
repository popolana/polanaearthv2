// column.hpp - column surface rules over immutable DEM snapshot
// columns (Gate 04).
//
// Consumption contract (ARCHITECTURE.md section 1, module 3): this
// module consumes ONLY the public immutable DEM snapshot currency
// handed in by callers - data::DemColumn heights + coverage bits
// (data_layer/dem_stack.hpp is the public snapshot contract, NOT a
// data_layer internal). world_rules publishes NOTHING to disk and
// reads NOTHING itself; every geographic metadata (grid extent) is
// handed in by callers through ColumnGridDesc.
//
// Degrade-never-fabricate (INV-07 currency): the coverage bit is the
// degrade currency. Uncovered samples, sentinel heights, and probes
// outside the grid extent degrade LOUDLY (counted in the stats,
// surfaced through the status); ground is NEVER fabricated - no zero
// fills, no clamping of outside-extent probes onto boundary samples,
// no synthesized heights.
//
// Sample convention (DATA_FORMATS.md section 4): row 0 = north in
// decoded layers; column 0 = west. Each sample owns a dlat x dlon bin
// centered on the sample (bin-ownership nearest sampling,
// deterministic half-open bins - floor semantics at bin edges).
//
// INV-04 seam identity: column_surface_at_lonlat is the ONE pure
// point function both builders and queries derive surface heights
// through; adjacent chunks share the boundary location through the
// SAME phase-locked expression (cell index * cell width), so the
// adjacent-chunk edge height delta is EXACTLY 0 (seams.adjacent).
// The surface gz is the ONE lattice gz expression (lattice.hpp,
// INV-02) - never re-implemented here.
//
// Pure module: no I/O, no threads; bool + status/out-parameters;
// never throws. Validation is per-call by contract: every probe
// entry point re-validates the desc + column before sampling.
// column_desc_is_valid is a pure public validator for callers that
// need a one-shot check; a pre-validated probe entry point can be
// added in Gate 05 if the hot path needs it.
#pragma once

#include <cstddef>
#include <cstdint>

#include "data_layer/dem_stack.hpp"
#include "world_rules/lattice.hpp"

namespace polanaearth::world {

enum class ColumnError : std::uint8_t {
  None = 0,
  InvalidDesc = 1,          // non-finite extents, zero dims, zero or
                            // inverted extents, zero lon span, or a
                            // bin width (dlat/dlon) that rounds to
                            // 0.0 under denormal rounding
  DescColumnMismatch = 2,   // desc dims disagree with the column dims
  CorruptColumn = 3,        // size mismatch, bad coverage bit, non-finite height
  OutsideExtent = 4,        // probe outside the grid extent: loud hole
  UncoveredSample = 5,      // coverage bit 0: loud degrade (INV-07)
  NodataSample = 6,         // covered bit but the sentinel height: hole
  InvalidCell = 7,          // cell cannot yield a valid center (index
                            // out of the grid, or center beyond the
                            // 89.9 soft pole wall)
  NonFiniteProbe = 8,       // non-finite probe lon/lat
};

struct ColumnStatus {
  bool ok = false;
  ColumnError error = ColumnError::None;

  [[nodiscard]] constexpr bool has_error() const noexcept { return !ok; }
};

// The geographic description of a DemColumn grid, handed in by
// callers (world_rules never reads disk; it never invents extents).
// Convention: row 0 = north (row 0 spans lat_max downward), column 0
// = west. An extent with lon_min > lon_max is a WRAP extent crossing
// the antimeridian (it covers [lon_min, 180] U [-180, lon_max]).
struct ColumnGridDesc {
  std::uint32_t width = 0;   // samples per row; must match the column
  std::uint32_t height = 0;  // rows
  double lon_min_deg = 0.0;
  double lon_max_deg = 0.0;
  double lat_min_deg = 0.0;
  double lat_max_deg = 0.0;
};

// One resolved surface sample of the column.
struct ColumnSurfaceSample {
  bool covered = false;
  double height_m = 0.0;  // absolute MSL; meaningful only when covered
  std::int32_t gz = 0;    // absolute-MSL gz (INV-04, lattice expression)
  std::uint32_t sample_row = 0;
  std::uint32_t sample_col = 0;
};

// Loud-degrade accounting (INV-07): counted holes, never fabrication.
struct ColumnSurfaceStats {
  std::size_t probes = 0;
  std::size_t covered = 0;
  std::size_t uncovered = 0;       // coverage-bit-0 holes (counted)
  std::size_t nodata = 0;          // sentinel-height holes (counted)
  std::size_t outside_extent = 0;  // outside-extent holes (counted)
};

// Validation (pure, per-call): desc sanity (finite extents, nonzero
// dims, |lat| <= 90, strict lat_min < lat_max, lon_min != lon_max,
// lon values within [-180, 180]), positive lon span (the 180/-180
// full-wrap zero-span class is rejected), positive bin widths after
// division (a denormal-scale extent divided by width/height >= 2 can
// round dlat/dlon to 0.0; the guard rejects that class loudly before
// any bin division can yield NaN/Inf), desc dims == column dims,
// column payload sane (heights finite, coverage bits 0/1, sized
// width*height). Rejects with an error code; out status carries it.
[[nodiscard]] ColumnStatus column_desc_is_valid(
    const ColumnGridDesc& desc, const data::DemColumn& column);

// The pure point sampling function (the INV-04 seam function): the
// surface sample nearest (lon, lat) via bin ownership (row 0 =
// north). Inclusive extent inclusion; the boundary samples absorb
// the extent edges. Uncovered / sentinel / outside-extent probes
// degrade LOUDLY: the status carries the error code, the stats count
// the hole, and out_sample is left untouched (never fabricated).
// On success out_sample carries the absolute-MSL height and its
// lattice gz (the ONE lattice expression).
[[nodiscard]] ColumnStatus column_surface_at_lonlat(
    const ColumnGridDesc& desc, const data::DemColumn& column,
    double lon_deg, double lat_deg, ColumnSurfaceSample& out_sample,
    ColumnSurfaceStats& out_stats);

// The cell surface rule: the sample nearest the cell CENTER (the ONE
// lattice center expression, INV-02 - no variant center definition).
// Same degrade discipline as column_surface_at_lonlat.
[[nodiscard]] ColumnStatus column_surface_for_cell(
    const ColumnGridDesc& desc, const data::DemColumn& column,
    const LatticeCell& cell, ColumnSurfaceSample& out_sample,
    ColumnSurfaceStats& out_stats);

}  // namespace polanaearth::world