// =====================================================================================
// core/generate/place.cpp
// Developer: Snagar.Dev
// build 82: see place.hpp.
// =====================================================================================

#include "core/generate/place.hpp"

#include <algorithm>
#include <cmath>

#include <fmt/format.h>
#include <fmt/ranges.h>

#include "core/util/number_parse.hpp"

namespace mx::generate
{

const char* place_kind_key_cai(place_kind kind)
{
  switch (kind)
  {
    case place_kind::airport:     return "airport";
    case place_kind::heliport:    return "heliport";
    case place_kind::helipad:     return "helipad";
    case place_kind::oil_rig:     return "oil_rig";
    case place_kind::hospital:    return "hospital";
    case place_kind::osm_spot:    return "osm_spot";
    case place_kind::start_point: return "start_point";
  }
  return "airport";
}

const char* place_kind_label_cai(place_kind kind)
{
  switch (kind)
  {
    case place_kind::airport:     return "Airport";
    case place_kind::heliport:    return "Heliport";
    case place_kind::helipad:     return "Airport helipad";
    case place_kind::oil_rig:     return "Oil rig";
    case place_kind::hospital:    return "Hospital";
    case place_kind::osm_spot:    return "Spot (OpenStreetMap)";
    case place_kind::start_point: return "Back to start";
  }
  return "Airport";
}

std::optional<place_kind> place_kind_from_key_cai(std::string_view key)
{
  for (const place_kind kind : k_place_kinds)
    if (key == place_kind_key_cai(kind))
      return kind;
  return std::nullopt;
}

std::string place_id_for_icao_cai(std::string_view icao)
{
  return fmt::format("icao:{}", icao);
}

std::string describe_query_cai(const place_query& query)
{
  std::string text = fmt::format("{} {:.0f}..{:.0f} nm from {:.4f},{:.4f}", place_kind_key_cai(query.kind), query.min_nm, query.max_nm,
                                 query.from_lat, query.from_lon);
  if (query.avoid_bearing_deg)
    text += fmt::format(", not toward {:.0f} deg (+-{:.0f})", *query.avoid_bearing_deg, query.avoid_half_width_deg);
  if (query.plane)
    text += fmt::format(", {}", db::plane_category_text_cai(*query.plane));
  if (!query.used_ids.empty())
    text += fmt::format(", {} used", query.used_ids.size());
  if (!query.way_kind.empty())
    text += fmt::format(", {}", query.way_kind);
  if (!query.way_classes.empty())
    text += fmt::format(" ({})", fmt::join(query.way_classes, ","));
  return text;
}

geo_box box_around_cai(double lat, double lon, double radius_nm)
{
  constexpr double k_nm_per_deg_lat = 60.0;
  constexpr double k_min_cos_lat    = 0.01;   // near the poles: keep the box finite
  constexpr double k_pi             = 3.14159265358979323846;
  const double     lat_span         = radius_nm / k_nm_per_deg_lat;
  const double     lon_span         = radius_nm / (k_nm_per_deg_lat * std::max(k_min_cos_lat, std::cos(lat * k_pi / 180.0)));
  geo_box          box;
  box.south = std::max(-90.0, lat - lat_span);
  box.north = std::min(90.0, lat + lat_span);
  box.west  = std::max(-180.0, lon - lon_span);
  box.east  = std::min(180.0, lon + lon_span);
  return box;
}

geo_box box_on_grid_cai(const geo_box& box, double step_deg)
{
  if (step_deg <= 0.0)
    return box;
  geo_box grid;
  grid.south = std::max(-90.0, std::floor(box.south / step_deg) * step_deg);
  grid.north = std::min(90.0, std::ceil(box.north / step_deg) * step_deg);
  grid.west  = std::max(-180.0, std::floor(box.west / step_deg) * step_deg);
  grid.east  = std::min(180.0, std::ceil(box.east / step_deg) * step_deg);
  return grid;
}

bool parse_picked_node_cai(std::string_view text, double& lat, double& lon, std::optional<double>* bearing_deg)
{
  // locale free (number_parse), "." decimals as mx_way_pick_node writes them
  const char* cursor = text.data();
  const char* end    = text.data() + text.size();
  if (!util::parse_double_cai(cursor, end, lat) || cursor >= end || *cursor != ',')
    return false;
  ++cursor;
  if (!util::parse_double_cai(cursor, end, lon))
    return false;
  if (lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0)
    return false;
  if (bearing_deg != nullptr)
  {
    bearing_deg->reset();
    double bearing = 0.0;
    if (cursor < end && *cursor == ',')
    {
      ++cursor;
      if (util::parse_double_cai(cursor, end, bearing))
        *bearing_deg = bearing;
    }
  }
  return true;
}

std::vector<std::string> safe_class_names_cai(const std::vector<std::string>& names)
{
  std::vector<std::string> safe;
  for (const auto& name : names)
  {
    const bool ok = !name.empty() && std::all_of(name.begin(), name.end(), [](char letter) {
      return (letter >= 'a' && letter <= 'z') || (letter >= '0' && letter <= '9') || letter == '_';
    });
    if (ok)
      safe.push_back(name);
  }
  return safe;
}

} // namespace mx::generate
