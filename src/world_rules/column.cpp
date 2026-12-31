// column.cpp - column surface rules over immutable DemColumn handles
// (Gate 04). Pure: no I/O, no threads; bool + status/out-parameters;
// out_sample is left untouched on failure (the stats still count the
// loud degrade - INV-07 accounting); never throws.
#include "world_rules/column.hpp"

#include <cmath>

#include "data_layer/dem_stack.hpp"

namespace polanaearth::world {

namespace {

// The grid geometry derived from the desc (pure):
struct GridGeometry {
  double dlon = 0.0;
  double dlat = 0.0;
  bool wrap = false;  // lon_min > lon_max: antimeridian-crossing extent
};

bool desc_sanity(const ColumnGridDesc& desc) noexcept {
  if (desc.width == 0 || desc.height == 0) {
    return false;
  }
  if (!std::isfinite(desc.lon_min_deg) || !std::isfinite(desc.lon_max_deg) ||
      !std::isfinite(desc.lat_min_deg) || !std::isfinite(desc.lat_max_deg)) {
    return false;
  }
  if (std::fabs(desc.lat_min_deg) > 90.0 ||
      std::fabs(desc.lat_max_deg) > 90.0) {
    return false;
  }
  if (desc.lat_min_deg >= desc.lat_max_deg) {
    // Zero or inverted lat extent (non-finite values were rejected
    // above); the lat-side counterpart of the zero lon extent check.
    return false;
  }
  if (desc.lon_min_deg == desc.lon_max_deg) {
    return false;  // zero lon extent
  }
  if (desc.lon_min_deg < -180.0 || desc.lon_min_deg > 180.0 ||
      desc.lon_max_deg < -180.0 || desc.lon_max_deg > 180.0) {
    return false;
  }
  return true;
}

ColumnStatus column_validate(const ColumnGridDesc& desc,
                             const data::DemColumn& column,
                             GridGeometry& out_geometry) {
  ColumnStatus status;
  if (!desc_sanity(desc)) {
    status.error = ColumnError::InvalidDesc;
    return status;
  }
  if (column.width != desc.width || column.height != desc.height) {
    status.error = ColumnError::DescColumnMismatch;
    return status;
  }
  const std::size_t sample_count =
      static_cast<std::size_t>(column.width) * column.height;
  if (column.heights.size() != sample_count ||
      column.covered.size() != sample_count) {
    status.error = ColumnError::CorruptColumn;
    return status;
  }
  for (std::size_t i = 0; i < sample_count; ++i) {
    if (column.covered[i] > 1) {
      status.error = ColumnError::CorruptColumn;
      return status;
    }
    if (!std::isfinite(column.heights[i])) {
      status.error = ColumnError::CorruptColumn;
      return status;
    }
  }
  const bool wrap = desc.lon_min_deg > desc.lon_max_deg;
  const double lon_span =
      wrap ? 360.0 - (desc.lon_min_deg - desc.lon_max_deg)
           : desc.lon_max_deg - desc.lon_min_deg;
  // Boundary discipline: the 180/-180 full-wrap class is the only
  // span == 0 case (lon values live in [-180, 180]; non-finite
  // extents were rejected by desc_sanity); <= 0.0 guards every
  // degenerate span. NOTE: a positive span with nonzero dims does
  // NOT imply a positive bin width - a denormal-scale extent divided
  // by width/height >= 2 can round to 0.0 (e.g. span =
  // numeric_limits<double>::denorm_min() divided by 2 lands exactly
  // halfway between 0.0 and the smallest denormal; round-half-to-
  // even yields 0.0). The explicit dlat/dlon > 0 guard below is the
  // actual boundary discipline for that class.
  if (!(lon_span > 0.0)) {
    status.error = ColumnError::InvalidDesc;
    return status;
  }
  out_geometry.dlat =
      (desc.lat_max_deg - desc.lat_min_deg) / desc.height;
  out_geometry.wrap = wrap;
  out_geometry.dlon = lon_span / desc.width;
  // Loud reject of denormal-rounded bin widths (strict rule 4 /
  // INV-07): dlat == 0.0 or dlon == 0.0 would poison every bin
  // division below (positive/0.0 = Inf, 0/0 = NaN; the floor casts
  // would be undefined behavior and the index clamps would silently
  // fabricate an index-0 sample with status.ok = true). Both
  // numerators are > 0 and finite and both dims are >= 1 (checked
  // above), so NaN is impossible here; the !() form stays loud.
  // With dlat/dlon > 0 the probe-side numerators are bounded
  // ((lon_probe - lon_min) <= lon_span, dlon ~= lon_span/width, so
  // col_f <= ~width + 1), keeping the floor casts well-defined.
  if (!(out_geometry.dlat > 0.0) || !(out_geometry.dlon > 0.0)) {
    status.error = ColumnError::InvalidDesc;
    return status;
  }
  status.ok = true;
  return status;
}

bool lonlat_inside_extent(const ColumnGridDesc& desc,
                          const GridGeometry& geometry, double lon_deg,
                          double lat_deg) noexcept {
  if (lat_deg < desc.lat_min_deg || lat_deg > desc.lat_max_deg) {
    return false;
  }
  if (geometry.wrap) {
    // Wrap extent: [lon_min, 180] U [-180, lon_max].
    return lon_deg >= desc.lon_min_deg || lon_deg <= desc.lon_max_deg;
  }
  return lon_deg >= desc.lon_min_deg && lon_deg <= desc.lon_max_deg;
}

}  // namespace

ColumnStatus column_desc_is_valid(const ColumnGridDesc& desc,
                                  const data::DemColumn& column) {
  GridGeometry geometry;
  return column_validate(desc, column, geometry);
}

ColumnStatus column_surface_at_lonlat(
    const ColumnGridDesc& desc, const data::DemColumn& column,
    double lon_deg, double lat_deg, ColumnSurfaceSample& out_sample,
    ColumnSurfaceStats& out_stats) {
  ColumnStatus status;
  GridGeometry geometry;
  const ColumnStatus validation = column_validate(desc, column, geometry);
  if (validation.has_error()) {
    // Rejected before any probe: stats are untouched (invalid input
    // is never counted as a hole - it is never probed).
    return validation;
  }
  if (!std::isfinite(lon_deg) || !std::isfinite(lat_deg)) {
    status.error = ColumnError::NonFiniteProbe;  // corrupt probe, loud
    return status;
  }

  out_stats.probes += 1;

  if (!lonlat_inside_extent(desc, geometry, lon_deg, lat_deg)) {
    // Degrade-never-fabricate (INV-07): an outside-extent probe is a
    // counted hole; boundary samples are NEVER clamped onto it.
    out_stats.outside_extent += 1;
    status.error = ColumnError::OutsideExtent;
    return status;
  }

  // Bin-ownership nearest sampling (row 0 = north, DATA_FORMATS.md
  // section 4): sample (r, c) owns the bin [lon_min + c*dlon,
  // lon_min + (c+1)*dlon) x (lat_max - (r+1)*dlat, lat_max - r*dlat].
  // Inclusive extent inclusion means floor() lands in-range; the
  // min() guards only absorb the fp edge of the last sample/bin.
  double lon_probe = lon_deg;
  if (geometry.wrap && lon_probe < desc.lon_min_deg) {
    lon_probe += 360.0;
  }
  const double col_f = (lon_probe - desc.lon_min_deg) / geometry.dlon;
  const double row_f = (desc.lat_max_deg - lat_deg) / geometry.dlat;
  std::int64_t col = static_cast<std::int64_t>(std::floor(col_f));
  std::int64_t row = static_cast<std::int64_t>(std::floor(row_f));
  if (col < 0) col = 0;
  if (row < 0) row = 0;
  if (col > static_cast<std::int64_t>(column.width) - 1) {
    col = static_cast<std::int64_t>(column.width) - 1;
  }
  if (row > static_cast<std::int64_t>(column.height) - 1) {
    row = static_cast<std::int64_t>(column.height) - 1;
  }
  const std::size_t index =
      static_cast<std::size_t>(row) * column.width +
      static_cast<std::size_t>(col);

  if (column.covered[index] == 0) {
    // Loud degrade (INV-07): counted hole, never fabricated.
    out_stats.uncovered += 1;
    status.error = ColumnError::UncoveredSample;
    return status;
  }
  if (data::is_dem_nodata(column.heights[index])) {
    // Covered bit but the sentinel height (DATA_FORMATS.md section
    // 4): unreachable as a real elevation -> counted hole.
    out_stats.nodata += 1;
    status.error = ColumnError::NodataSample;
    return status;
  }

  ColumnSurfaceSample sample;
  sample.covered = true;
  sample.height_m = column.heights[index];
  // The ONE lattice gz expression (INV-02/INV-04) - never
  // re-implemented here.
  const LatticeStatus gz_status =
      lattice_gz_from_height_m(sample.height_m, sample.gz);
  if (gz_status.has_error()) {
    status.error = ColumnError::CorruptColumn;  // covered sample outside
                                                // the DEM decode domain
    return status;
  }
  sample.sample_row = static_cast<std::uint32_t>(row);
  sample.sample_col = static_cast<std::uint32_t>(col);
  out_sample = sample;
  out_stats.covered += 1;
  status.ok = true;
  return status;
}

ColumnStatus column_surface_for_cell(const ColumnGridDesc& desc,
                                     const data::DemColumn& column,
                                     const LatticeCell& cell,
                                     ColumnSurfaceSample& out_sample,
                                     ColumnSurfaceStats& out_stats) {
  geo::GeodeticPoint center;
  const LatticeStatus center_status =
      lattice_cell_center_lonlat(cell, center);
  if (center_status.has_error()) {
    // Index out of the grid or center beyond the soft pole wall:
    // the cell cannot yield a valid center for column sampling.
    ColumnStatus status;
    status.error = ColumnError::InvalidCell;
    return status;
  }
  // Delegate to the ONE point-sampling function (no variant path).
  return column_surface_at_lonlat(desc, column, center.lon_deg,
                                  center.lat_deg, out_sample, out_stats);
}

}  // namespace polanaearth::world