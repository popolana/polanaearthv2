#include "core_geo/earth.hpp"

namespace polanaearth::geo {

double degrees_to_radians(double deg) { return deg * kDegToRad; }

double radians_to_degrees(double rad) { return rad * kRadToDeg; }

} // namespace polanaearth::geo