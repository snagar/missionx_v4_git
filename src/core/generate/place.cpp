// =====================================================================================
// core/generate/place.cpp
// Developer: Snagar.Dev
// build 82: see place.hpp.
// =====================================================================================

#include "core/generate/place.hpp"

#include <fmt/format.h>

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
  return text;
}

} // namespace mx::generate
