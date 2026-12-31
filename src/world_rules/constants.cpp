// constants.cpp - world_rules constant cross-check helpers (Gate 04).
// Pure: no I/O, no threads, no allocation policy surprises; error
// signalling is bool + out-parameters (never thrown across module
// boundaries).
#include "world_rules/constants.hpp"

#include <cmath>

#include "core_geo/conventions.hpp"
#include "world_rules/lattice.hpp"

namespace polanaearth::world {

bool crosscheck_lattice_cell_deg(double quoted_deg, double rel_tol,
                                 double& abs_err_out) {
  if (!std::isfinite(quoted_deg) || !(rel_tol > 0.0) ||
      !std::isfinite(rel_tol)) {
    abs_err_out = std::nan("");
    return false;
  }
  const double err = std::fabs(quoted_deg - kLatticeCellDeg);
  abs_err_out = err;
  return err <= rel_tol * kLatticeCellDeg;
}

bool crosscheck_cell_width_ref_m(double quoted_width_m, double rel_tol,
                                 double& abs_err_out) {
  if (!std::isfinite(quoted_width_m) || !(rel_tol > 0.0) ||
      !std::isfinite(rel_tol)) {
    abs_err_out = std::nan("");
    return false;
  }
  const double err = std::fabs(quoted_width_m - kLatticeCellWidthRefM);
  abs_err_out = err;
  return err <= rel_tol * kLatticeCellWidthRefM;
}

bool crosscheck_jump_impulse(double quoted_impulse_m_per_s, double rel_tol,
                             double& abs_err_out) {
  if (!std::isfinite(quoted_impulse_m_per_s) || !(rel_tol > 0.0) ||
      !std::isfinite(rel_tol)) {
    abs_err_out = std::nan("");
    return false;
  }
  const double err = std::fabs(quoted_impulse_m_per_s - kJumpImpulseMPerS);
  abs_err_out = err;
  return err <= rel_tol * kJumpImpulseMPerS;
}

bool crosscheck_bedrock_top_gz(std::int32_t quoted_gz,
                               std::int32_t& abs_err_out) {
  std::int32_t derived_gz = 0;
  const LatticeStatus status =
      lattice_gz_from_height_m(kBedrockTopMslM, derived_gz);
  if (status.has_error()) {
    // kBedrockTopMslM is inside the Terrarium decode domain by
    // construction; a rejection here is a module bug, surfaced loudly.
    abs_err_out = 1;
    return false;
  }
  const std::int64_t err =
      std::int64_t(quoted_gz) - std::int64_t(derived_gz);
  abs_err_out = static_cast<std::int32_t>(
      err < 0 ? -err : err);
  return err == 0;
}

bool crosscheck_meters_per_deg(double quoted_m_per_deg, double rel_tol,
                               double& abs_err_out) {
  // Single source: the core_geo INV-23 helper, never forked.
  return geo::crosscheck_meters_per_degree(quoted_m_per_deg, rel_tol,
                                           abs_err_out);
}

}  // namespace polanaearth::world