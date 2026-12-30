#include "core_geo/ephemeris.hpp"

#include <cmath>

namespace polanaearth::geo {

bool solar_declination_deg(double day_of_year, double& out) {
  if (!std::isfinite(day_of_year) || day_of_year < 1.0 || day_of_year > 366.0) {
    return false;
  }
  // Standard sinusoidal approximation: delta = obliquity *
  // sin(2pi * (284 + N) / 365).
  const double phase =
      2.0 * kPi * (kSolarDeclinationPhaseDays + day_of_year) / 365.0;
  out = kSolarMeanObliquityDeg * std::sin(phase);
  return true;
}

bool solar_time_hours_from_lon(double lon_deg, double utc_hours, double& out) {
  if (!std::isfinite(lon_deg) || !std::isfinite(utc_hours)) {
    return false;
  }
  // Mean solar time is UTC + lon/15; Greenwich (lon 0) at 12 UTC is
  // solar noon 12.0.
  double hours = lon_deg / 15.0 + utc_hours;
  hours = std::fmod(hours, 24.0);
  if (hours < 0.0) {
    hours += 24.0;
  }
  out = hours;
  return true;
}

bool solar_elevation_azimuth(double declination_deg, double lat_deg,
                             double hour_angle_deg, double& out_elevation_deg,
                             double& out_azimuth_deg) {
  if (!std::isfinite(declination_deg) || !std::isfinite(lat_deg) ||
      !std::isfinite(hour_angle_deg)) {
    return false;
  }
  if (std::fabs(lat_deg) > kPoleSoftLimitDeg) {
    return false;
  }
  const double dec = declination_deg * kDegToRad;
  const double lat = lat_deg * kDegToRad;
  const double ha = hour_angle_deg * kDegToRad;
  // sin(elev) = sin(lat)sin(dec) + cos(lat)cos(dec)cos(ha)
  const double sin_elev =
      std::sin(lat) * std::sin(dec) + std::cos(lat) * std::cos(dec) * std::cos(ha);
  double elev = 0.0;
  double azim = 0.0;
  if (sin_elev > 1.0 || sin_elev < -1.0) {
    return false;
  }
  elev = std::asin(sin_elev);
  // Azimuth from north, clockwise (N=0, E=90, S=180, W=270), matching
  // the yaw convention in conventions.hpp. acos(cos_az) plus the
  // sin(ha) > 0 reflection yields the from-north clockwise azimuth
  // directly; no frame shift is applied.
  const double cos_az =
      (std::sin(dec) - std::sin(lat) * sin_elev) / (std::cos(lat) * std::cos(elev));
  double c = cos_az;
  if (c > 1.0) {
    c = 1.0;
  } else if (c < -1.0) {
    c = -1.0;
  }
  double az_from_north = std::acos(c);
  if (std::sin(ha) > 0.0) {
    az_from_north = 2.0 * kPi - az_from_north;
  }
  azim = az_from_north;
  if (azim >= 2.0 * kPi) {
    azim -= 2.0 * kPi;
  }
  out_elevation_deg = elev * kRadToDeg;
  out_azimuth_deg = azim * kRadToDeg;
  return true;
}

bool solar_seasonal_phase(double day_of_year, double& out) {
  if (!std::isfinite(day_of_year) || day_of_year < 1.0 || day_of_year > 366.0) {
    return false;
  }
  out = std::fmod((day_of_year - 1.0) / kSolarYearDays, 1.0);
  return true;
}

} // namespace polanaearth::geo