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
#include <utility>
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

// 116 fix3: a weather set's surface wind (its lowest layer: wind_direction_degt / wind_speed_msc,
// m/s); nullopt: the set has no wind values
std::optional<metar_wind> set_surface_wind_cai(const std::vector<std::pair<std::string, std::string>>& values);
// 116 fix3: a runway end's heading from its name ("28R" -> 280; magnetic, near enough)
std::optional<int> runway_heading_cai(const std::string& runway);
// 116 fix3: the runway for a route: among "allowed" (empty: all ends), the one the wind favours
// (a wind of k_wind_min_kt or more), else the one most aligned with "course_mag_deg"; "" = none
std::string pick_runway_cai(const std::vector<std::string>& runway_ends, const std::vector<std::string>& allowed,
                            const std::optional<metar_wind>& wind, double course_mag_deg);

} // namespace mx::flightplan
