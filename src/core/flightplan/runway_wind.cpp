// =====================================================================================
// src/core/flightplan/runway_wind.cpp
// Developer: Snagar.Dev
//
// Role: see runway_wind.hpp (build 103).
// =====================================================================================

#include "core/flightplan/runway_wind.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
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

std::optional<metar_wind> set_surface_wind_cai(const std::vector<std::pair<std::string, std::string>>& values)
{
  constexpr double k_kt_per_ms = 1.943844;
  std::optional<double> dir;
  std::optional<double> speed_ms;
  auto lmbda_first = [](const std::string& text) -> std::optional<double> {
    char*        end   = nullptr;
    const double value = std::strtod(text.c_str(), &end);
    if (end == text.c_str())
      return std::nullopt;
    return value;
  };
  for (const auto& [name, text] : values)
  {
    if (name == "sim/weather/region/wind_direction_degt")
      dir = lmbda_first(text);
    else if (name == "sim/weather/region/wind_speed_msc")
      speed_ms = lmbda_first(text);
  }
  if (!dir || !speed_ms)
    return std::nullopt;
  metar_wind wind;
  wind.dir_deg  = static_cast<int>(std::lround(std::fmod(*dir + 360.0, 360.0)));
  wind.speed_kt = std::max(0, static_cast<int>(std::lround(*speed_ms * k_kt_per_ms)));   // a negative speed: calm
  return wind;
}

std::optional<int> runway_heading_cai(const std::string& runway)
{
  if (runway.size() < 2 || !std::isdigit(static_cast<unsigned char>(runway[0])) || !std::isdigit(static_cast<unsigned char>(runway[1])))
    return std::nullopt;
  const int number = (runway[0] - '0') * 10 + (runway[1] - '0');
  if (number < 1 || number > 36)
    return std::nullopt;
  return number * 10;
}

std::string pick_runway_cai(const std::vector<std::string>& runway_ends, const std::vector<std::string>& allowed,
                            const std::optional<metar_wind>& wind, double course_mag_deg)
{
  std::vector<std::string> ends;
  for (const auto& end : runway_ends)
    if (allowed.empty() || std::find(allowed.begin(), allowed.end(), end) != allowed.end())
      ends.push_back(end);
  if (ends.empty())
    return {};
  if (wind && wind->speed_kt >= k_wind_min_kt)
    if (const auto by_wind = wind_runway_cai(ends, *wind))
      return *by_wind;
  std::string best;
  double      best_diff = 999.0;
  for (const auto& end : ends)
    if (const auto heading = runway_heading_cai(end))
    {
      double diff = std::fabs(std::fmod(*heading - course_mag_deg + 540.0, 360.0) - 180.0);
      if (diff < best_diff)
      {
        best_diff = diff;
        best      = end;
      }
    }
  return best;
}

} // namespace mx::flightplan
