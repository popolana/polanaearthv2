// ephemeris.hpp - RESERVED SEAM (design-only, Phase 0.5 addendum in
// docs/ARCHITECTURE.md section 7). Pure double math from UTC day-of-
// year plus (lon_deg, lat_deg) to solar declination, solar elevation,
// solar azimuth, solar time, and seasonal phase. Zero runtime cost when
// unused; the seam exists so later gates (atmosphere/lookdev) do not
// fork this module. Gate 01 provides the seam shape plus the declination
// and solar-time approximations only; refine accuracy in a later gate.
//
// All constants below are named design constants (never silent literals).
#pragma once

#include "core_geo/earth.hpp"

namespace polanaearth::geo {

// Textbook mean obliquity of the ecliptic, degrees. Approximation for
// the seam; a later gate may refine to a per-day value.
inline constexpr double kSolarMeanObliquityDeg = 23.44;

// Day offset used by the standard sinusoidal declination approximation.
inline constexpr double kSolarDeclinationPhaseDays = 284.0;

// Days in the tropical-year approximation used for seasonal phase.
inline constexpr double kSolarYearDays = 365.25;

struct SolarState {
  double declination_deg = 0.0;
  double elevation_deg = 0.0;
  double azimuth_deg = 0.0;
  double solar_time_hours = 0.0;
  double seasonal_phase = 0.0; // [0, 1)
};

// Solar declination from day-of-year in [1, 366]. Standard sinusoidal
// approximation. Rejects (out untouched) out-of-range or non-finite day.
bool solar_declination_deg(double day_of_year, double& out);

// Mean solar time in hours [0, 24) from longitude and UTC hours.
// Mean-solar approximation: solar_time = lon/15 + utc (equation of
// time is out of seam scope until refined). Rejects non-finite input.
bool solar_time_hours_from_lon(double lon_deg, double utc_hours, double& out);

// Solar elevation/azimuth from declination, latitude, and hour angle
// (degrees, spherical astronomy). Azimuth is from north, clockwise
// (N=0, E=90, S=180, W=270). Rejects (out untouched) non-finite
// input or |lat| > kPoleSoftLimitDeg.
bool solar_elevation_azimuth(double declination_deg, double lat_deg,
                             double hour_angle_deg, double& out_elevation_deg,
                             double& out_azimuth_deg);

// Seasonal phase in [0, 1) from day-of-year.
bool solar_seasonal_phase(double day_of_year, double& out);

} // namespace polanaearth::geo