// =====================================================================================
// src/core/flightplan/runway_wind.cpp
// Developer: Snagar.Dev
//
// Role: see runway_wind.hpp (build 103).
// =====================================================================================

#include "core/flightplan/runway_wind.hpp"

#include <cctype>
#include <cmath>
#include <regex>

namespace mx::flightplan
{

namespace
{

constexpr double k_pi              = 3.14159265358979323846;
constexpr int    k_degrees_per_unit = 10;   // runway "10" = 100 degrees
constexpr double k_mps_to_kt       = 1.943844;

} // namespace

std::optional<metar_wind> metar_wind_cai(std::string_view metar)
{
  // "21004KT", "24015G25KT", "21004MPS"; "VRB03KT" = no direction
  static const std::regex k_wind(R"((?:^|\s)(\d{3}|VRB)(\d{2,3})(?:G\d{2,3})?(KT|MPS)(?=\s|$))");
  const std::string       text(metar);
  std::smatch             m;
  if (!std::regex_search(text, m, k_wind) || m[1].str() == "VRB")
    return std::nullopt;
  metar_wind wind;
  wind.dir_deg  = std::stoi(m[1].str());
  const int raw = std::stoi(m[2].str());
  wind.speed_kt = m[3].str() == "MPS" ? static_cast<int>(std::lround(raw * k_mps_to_kt)) : raw;
  return wind;
}

std::optional<std::string> wind_runway_cai(const std::vector<std::string>& runway_ends, const metar_wind& wind)
{
  if (wind.speed_kt < k_wind_min_kt)
    return std::nullopt;
  std::optional<std::string> best;
  double                     best_head = 0.0;
  for (const auto& end : runway_ends)
  {
    std::size_t digits = 0;
    while (digits < end.size() && digits < 2 && std::isdigit(static_cast<unsigned char>(end[digits])) != 0)
      ++digits;
    if (digits == 0)
      continue;   // a helipad ("H1") or a water lane with letters only
    const int    heading = std::stoi(end.substr(0, digits)) * k_degrees_per_unit;
    const double head    = wind.speed_kt * std::cos((wind.dir_deg - heading) * k_pi / 180.0);
    if (!best || head > best_head)
    {
      best      = end;
      best_head = head;
    }
  }
  return best;
}

} // namespace mx::flightplan
