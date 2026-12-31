// =====================================================================================
// src/core/flightplan/fms_export.cpp
// Developer: Snagar.Dev
//
// Role: see fms_export.hpp (build 103).
// =====================================================================================

#include "core/flightplan/fms_export.hpp"

#include <cmath>
#include <fstream>

#include <fmt/format.h>

#include "core/util/utf8_path.hpp"

namespace mx::flightplan
{

namespace
{

constexpr int k_fms_airport   = 1;
constexpr int k_fms_ndb       = 2;
constexpr int k_fms_vor       = 3;
constexpr int k_fms_fix       = 11;
constexpr int k_fms_lat_lon   = 28;
constexpr double k_minutes_per_degree = 60.0;

int fms_type_cai(point_kind kind)
{
  switch (kind)
  {
    case point_kind::airport: return k_fms_airport;
    case point_kind::ndb: return k_fms_ndb;
    case point_kind::vor:
    case point_kind::dme: return k_fms_vor;
    case point_kind::map_point: return k_fms_lat_lon;
    case point_kind::fix: break;
  }
  return k_fms_fix;
}

// a map point's ident in the FMS: the ICAO short form, 4532N12237W
std::string map_point_ident_cai(double lat, double lon)
{
  auto lmbda_part = [](double value, int degree_digits) {
    const double a       = std::fabs(value);
    int          degrees = static_cast<int>(a);
    int          minutes = static_cast<int>(std::lround((a - degrees) * k_minutes_per_degree));
    if (minutes == static_cast<int>(k_minutes_per_degree))
    {
      ++degrees;
      minutes = 0;
    }
    return fmt::format("{:0{}d}{:02d}", degrees, degree_digits, minutes);
  };
  return fmt::format("{}{}{}{}", lmbda_part(lat, 2), lat < 0 ? 'S' : 'N', lmbda_part(lon, 3), lon < 0 ? 'W' : 'E');
}

std::string runway_word_cai(const std::string& runway)
{
  return runway.rfind("RW", 0) == 0 ? runway : "RW" + runway;
}

} // namespace

std::string fms_text_cai(const flight_plan& plan, const parsed_route& route, const std::string& airac)
{
  std::string text = "I\n1100 Version\n";
  text += fmt::format("CYCLE {}\n", airac.empty() ? std::string("0000") : airac);
  text += fmt::format("ADEP {}\n", plan.from.icao);
  if (!plan.from.runway.empty())
    text += fmt::format("DEPRWY {}\n", runway_word_cai(plan.from.runway));
  if (!route.sid.empty() && route.sid_checked)   // 108 fix3: only one X-Plane knows
  {
    text += fmt::format("SID {}\n", route.sid);
    if (!route.sid_transition.empty())
      text += fmt::format("SIDTRANS {}\n", route.sid_transition);
  }
  text += fmt::format("ADES {}\n", plan.to.icao);
  // X-Plane needs DESRWY when a STAR is set
  if (!plan.to.runway.empty())
    text += fmt::format("DESRWY {}\n", runway_word_cai(plan.to.runway));
  if (!route.star.empty() && route.star_checked && !plan.to.runway.empty())
  {
    text += fmt::format("STAR {}\n", route.star);
    if (!route.star_transition.empty())
      text += fmt::format("STARTRANS {}\n", route.star_transition);
  }

  std::vector<std::string> lines;
  for (const auto& point : route.points)
  {
    if (point.in_procedure)
      continue;
    const bool  is_end   = point.via == k_via_departure || point.via == k_via_arrival;
    std::string via      = point.via;
    if (!is_end && (via == k_via_direct || via == route.sid || via == route.star))
      via = "DRCT";
    const std::string ident = point.kind == point_kind::map_point ? map_point_ident_cai(point.lat, point.lon) : point.ident;
    const double      alt   = is_end ? 0.0 : static_cast<double>(plan.cruise_ft);
    lines.push_back(fmt::format("{} {} {} {:.6f} {:.6f} {:.6f}", fms_type_cai(point.kind), ident, via, alt, point.lat, point.lon));
  }
  text += fmt::format("NUMENR {}\n", lines.size());
  for (const auto& line : lines)
    text += line + "\n";
  return text;
}

std::string fms_file_name_cai(const flight_plan& plan, const std::string& saved_name)
{
  return (saved_name.empty() ? plan.from.icao + plan.to.icao : saved_name) + ".fms";
}

bool write_fms_cai(const std::filesystem::path& file, const std::string& text, std::string& error)
{
  std::error_code fs_error;
  std::filesystem::create_directories(file.parent_path(), fs_error);
  std::ofstream out(file, std::ios::binary | std::ios::trunc);
  if (!out)
  {
    error = fmt::format("cannot write {}", mx::util::to_utf8_cai(file));
    return false;
  }
  out << text;
  if (!out)
  {
    error = fmt::format("cannot write {}", mx::util::to_utf8_cai(file));
    return false;
  }
  return true;
}

} // namespace mx::flightplan
