#pragma once
// =====================================================================================
// src/core/flightplan/runway_wind.hpp
// Developer: Snagar.Dev
//
// Role:
//   Build 103: the runway the wind favours, for the flight plan's runway pick ("wind" mark).
//   The wind comes from a METAR ("21004KT", "24015G25KT", "VRB03KT", "00000KT"); a runway's
//   heading from its name ("10L" = 100 degrees, magnetic). Calm, variable or light wind (below
//   k_wind_min_kt) favours no runway.
//
// Functions:
//   metar_wind_cai()     - direction and speed from a METAR.
//   wind_runway_cai()    - the runway end with the most headwind.
// =====================================================================================

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mx::flightplan
{

inline constexpr int k_wind_min_kt = 3;

struct metar_wind
{
  int dir_deg{ 0 };   // true; the runway names are magnetic: close enough for a hint
  int speed_kt{ 0 };
};

std::optional<metar_wind>  metar_wind_cai(std::string_view metar);
std::optional<std::string> wind_runway_cai(const std::vector<std::string>& runway_ends, const metar_wind& wind);

} // namespace mx::flightplan
