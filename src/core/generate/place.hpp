#pragma once
// =====================================================================================
// core/generate/place.hpp
// Developer: Snagar.Dev
//
// Role:
//   build 82: the words Generate speaks in. A "place" is somewhere a leg can go (an airport,
//   a heliport, a hospital, an oil rig, a spot from OpenStreetMap, or back to the start).
//   A "place_query" says what to look for and where: one kind, a ring around a point
//   (min..max nm), an optional direction to stay away from, places not to use again.
//   No X-Plane and no UI in here.
//
// Functions:
//   place_kind_key_cai() / place_kind_from_key_cai() - "heliport" <-> place_kind::heliport
//   place_kind_label_cai()                           - "Heliport" for the deck and the log
//   place_id_for_icao_cai()                          - "icao:LLBG": a place's id when it has an ICAO
//   describe_query_cai()                             - one line for the log
// =====================================================================================

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/db/xp_queries.hpp"

namespace mx::generate
{

inline constexpr double k_default_avoid_half_width_deg = 60.0;   // "not back the way you came": +-60 degrees
inline constexpr int    k_default_place_limit          = 2000;   // candidates one source returns at most

enum class place_kind
{
  airport,       // a land airport or a seaplane base (X-Plane database)
  heliport,      // apt.dat type 17 (X-Plane database)
  helipad,       // a land airport that has helipads (X-Plane database)
  oil_rig,       // a heliport flagged as an oil rig (X-Plane database)
  hospital,      // OpenStreetMap (build 83)
  osm_spot,      // a road, trail, peak, shore ... from OpenStreetMap (build 83)
  start_point,   // back to where the mission started: always found
};

inline constexpr place_kind k_place_kinds[] = { place_kind::airport,  place_kind::heliport, place_kind::helipad,    place_kind::oil_rig,
                                                place_kind::hospital, place_kind::osm_spot, place_kind::start_point };

const char*               place_kind_key_cai(place_kind kind);
const char*               place_kind_label_cai(place_kind kind);
std::optional<place_kind> place_kind_from_key_cai(std::string_view key);

struct place
{
  place_kind  kind{ place_kind::airport };
  std::string id;            // unique per place: "icao:LLBG", "osm:node/123", "start"
  std::string name;          // "Ben Gurion", "Rambam Hospital"
  std::string icao;          // "" when it has none
  double      lat{ 0.0 };
  double      lon{ 0.0 };
  int         elev_ft{ 0 };
  std::string source;        // the source that found it ("X-Plane database")
  double      distance_nm{ 0.0 };   // from the query's point (place_pick fills it)
  double      bearing_deg{ 0.0 };
};

std::string place_id_for_icao_cai(std::string_view icao);

struct place_query
{
  place_kind                        kind{ place_kind::airport };
  double                            from_lat{ 0.0 };
  double                            from_lon{ 0.0 };
  double                            min_nm{ 0.0 };
  double                            max_nm{ 50.0 };
  std::optional<double>             avoid_bearing_deg;   // stay away from this direction (soft: ignored when nothing else is left)
  double                            avoid_half_width_deg{ k_default_avoid_half_width_deg };
  std::optional<db::plane_category> plane;               // what the airport must suit (none: any)
  std::vector<std::string>          used_ids;            // never these places again
  int                               limit{ k_default_place_limit };
};

// "heliport 5..40 nm from 32.0100,34.8800, not toward 180 deg, helos, 2 used"
std::string describe_query_cai(const place_query& query);

} // namespace mx::generate
