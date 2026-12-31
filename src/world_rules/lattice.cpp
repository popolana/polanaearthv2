// lattice.cpp - world-fixed phase-locked lattice expressions (Gate 04).
// Pure: no I/O, no threads, no allocation policy surprises; error
// signalling is bool + status/out-parameters; out-parameters are left
// untouched on failure; never throws.
#include "world_rules/lattice.hpp"

#include <cmath>

namespace polanaearth::world {

namespace {

// Terrarium decode domain bounds (DATA_FORMATS.md section 4): the
// encoded range is [-32768, +32767.996]; a quantizable height must
// lie in [-32768.0, +32768.0). Named file-local constants citing
// their source (rule 8): the data_layer sentinel constant is NOT
// imported here because the lattice module never consumes DEM
// currency directly (column.hpp does).
constexpr double kDemDomainMinM = -32768.0;
constexpr double kDemDomainMaxExclusiveM = 32768.0;

// Normalize lon into [0, 360) (the lattice phase convention: phase
// origin lon = 0, eastward). fmod is exact for finite inputs; the
// two adjustments below cover the -0.0/360 rounding edges.
double normalize_lon_0_360(double lon_deg) noexcept {
  double lon = std::fmod(lon_deg, 360.0);
  if (lon < 0.0) {
    lon += 360.0;
  }
  if (lon >= 360.0) {
    lon = 0.0;
  }
  return lon;
}

}  // namespace

bool lattice_lonlat_is_valid(double lon_deg, double lat_deg) noexcept {
  if (!std::isfinite(lon_deg) || !std::isfinite(lat_deg)) {
    return false;
  }
  return std::fabs(lat_deg) <= geo::kPoleSoftLimitDeg;
}

bool lattice_lonlat_within_atlas_bound(double lon_deg,
                                       double lat_deg) noexcept {
  if (!lattice_lonlat_is_valid(lon_deg, lat_deg)) {
    return false;
  }
  return std::fabs(lat_deg) <= kLatticeAtlasBoundLatDeg;
}

LatticeStatus lattice_cell_from_lonlat(double lon_deg, double lat_deg,
                                       LatticeCell& out_cell) {
  LatticeStatus status;
  if (!std::isfinite(lon_deg) || !std::isfinite(lat_deg)) {
    status.error = LatticeError::NonFiniteInput;
    return status;
  }
  if (std::fabs(lat_deg) > geo::kPoleSoftLimitDeg) {
    status.error = LatticeError::PoleWallExceeded;
    return status;
  }
  const double lon01 = normalize_lon_0_360(lon_deg);
  const double lon_f = lon01 / kLatticeCellDeg;
  const double lat_f = lat_deg / kLatticeCellDeg;
  LatticeCell cell;
  cell.lon_index = static_cast<std::int64_t>(std::floor(lon_f));
  cell.lat_index = static_cast<std::int64_t>(std::floor(lat_f));
  if (!lattice_cell_is_valid(cell)) {
    // Unreachable for validated inputs (lon01 < 360, |lat| <= 89.9);
    // kept loud so a future constant change cannot smuggle a bad index.
    status.error = LatticeError::CellIndexOutOfRange;
    return status;
  }
  out_cell = cell;
  status.ok = true;
  return status;
}

LatticeStatus lattice_cell_center_lonlat(const LatticeCell& cell,
                                         geo::GeodeticPoint& out_center) {
  LatticeStatus status;
  if (!lattice_cell_is_valid(cell)) {
    status.error = LatticeError::CellIndexOutOfRange;
    return status;
  }
  const double lon_raw =
      (static_cast<double>(cell.lon_index) + 0.5) * kLatticeCellDeg;
  const double lat_raw =
      (static_cast<double>(cell.lat_index) + 0.5) * kLatticeCellDeg;
  if (!std::isfinite(lon_raw) || !std::isfinite(lat_raw)) {
    status.error = LatticeError::NonFiniteInput;
    return status;
  }
  if (std::fabs(lat_raw) > geo::kPoleSoftLimitDeg) {
    // Cells exist as addresses up to the pole, but a center beyond
    // the soft wall cannot be expressed as geodetic input (loud).
    status.error = LatticeError::PoleWallExceeded;
    return status;
  }
  geo::GeodeticPoint center;
  center.lon_deg = geo::normalize_lon_deg(lon_raw);
  center.lat_deg = lat_raw;
  out_center = center;
  status.ok = true;
  return status;
}

LatticeStatus lattice_gz_from_height_m(double height_m,
                                       std::int32_t& out_gz) {
  LatticeStatus status;
  if (!std::isfinite(height_m)) {
    status.error = LatticeError::NonFiniteInput;
    return status;
  }
  if (height_m < kDemDomainMinM || height_m >= kDemDomainMaxExclusiveM) {
    status.error = LatticeError::HeightOutOfRange;
    return status;
  }
  // Floor semantics (never trunc): voxel k spans
  // [k * kVoxelSizeM, (k + 1) * kVoxelSizeM).
  const double gz_f = std::floor(height_m / kVoxelSizeM);
  out_gz = static_cast<std::int32_t>(gz_f);
  status.ok = true;
  return status;
}

LatticeStatus lattice_gz_height_range_m(std::int32_t gz, double& out_min_m,
                                        double& out_max_m) {
  LatticeStatus status;
  // The whole voxel must lie inside the Terrarium decode domain:
  // gz >= -32768 and (gz + 1) <= 32768, i.e. gz in [-32768, 32767].
  if (static_cast<std::int64_t>(gz) <
          static_cast<std::int64_t>(kDemDomainMinM) ||
      static_cast<std::int64_t>(gz) + 1 >
          static_cast<std::int64_t>(kDemDomainMaxExclusiveM)) {
    status.error = LatticeError::HeightOutOfRange;
    return status;
  }
  const double min_m = static_cast<double>(gz) * kVoxelSizeM;
  const double max_m = (static_cast<double>(gz) + 1.0) * kVoxelSizeM;
  out_min_m = min_m;
  out_max_m = max_m;
  status.ok = true;
  return status;
}

LatticeStatus lattice_cell_width_m_at_lat(double lat_deg,
                                          double& out_width_m) {
  LatticeStatus status;
  if (!std::isfinite(lat_deg)) {
    status.error = LatticeError::NonFiniteInput;
    return status;
  }
  if (std::fabs(lat_deg) > geo::kPoleSoftLimitDeg) {
    status.error = LatticeError::PoleWallExceeded;
    return status;
  }
  // C2: ONE reference cos(45 deg) via the core_geo single source.
  out_width_m =
      kLatticeCellDeg * geo::meters_per_degree_lon_at_lat(lat_deg);
  status.ok = true;
  return status;
}

LatticeStatus lattice_cell_lon_width_deg_at_lat(double lat_deg,
                                                double& out_width_deg) {
  LatticeStatus status;
  if (!std::isfinite(lat_deg)) {
    status.error = LatticeError::NonFiniteInput;
    return status;
  }
  if (std::fabs(lat_deg) > geo::kPoleSoftLimitDeg) {
    status.error = LatticeError::PoleWallExceeded;
    return status;
  }
  // INV-05: the angular width is the SAME at every latitude - there
  // is no per-row cos anywhere; the loud validation exists so callers
  // cannot paper over bad input with a per-row width.
  out_width_deg = kLatticeCellDeg;
  status.ok = true;
  return status;
}

LatticeStatus lattice_lon_neighbor(std::int64_t lon_index,
                                   std::int64_t& out_neighbor) {
  LatticeStatus status;
  if (lon_index < 0 || lon_index >= kLatticeLonCellCount) {
    status.error = LatticeError::CellIndexOutOfRange;
    return status;
  }
  out_neighbor = (lon_index + 1) % kLatticeLonCellCount;
  status.ok = true;
  return status;
}

}  // namespace polanaearth::world