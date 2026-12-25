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
//   box_around_cai(), box_on_grid_cai(), parse_picked_node_cai()   (build 83)
// =====================================================================================

#include <cstdint>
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
  hospital,      // OpenStreetMap: the local OSM database or Overpass (build 83)
  osm_spot,      // a point on a road or a trail from OpenStreetMap (build 83)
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
  std::string detail;        // build 83: "residential (asphalt)", "hospital, Main St 5 (emergency room, helipad)"
  std::string source;        // the source that found it ("X-Plane database")
  std::optional<double> heading_deg;       // build 86: a ramp start: the plane's heading there
  std::optional<double> way_bearing_deg;   // build 84: a road / trail spot: the way's direction there (the 3D scene lines up with it)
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
  std::uint32_t                     seed{ 0 };   // build 83: sources that pick inside a place (a road's point) use it
  // build 84: an OSM spot: "road", "trail" or "" (both), and the OSM classes to keep
  // ("primary", "path" ...; empty = the query text's own list). Names: a-z, 0-9, "_".
  std::string                       way_kind;
  std::vector<std::string>          way_classes;
};

// "heliport 5..40 nm from 32.0100,34.8800, not toward 180 deg, helos, 2 used"
std::string describe_query_cai(const place_query& query);

// build 83: a lat / lon box around a point that holds a circle of "radius_nm" (south < north,
// west < east; not split at the date line: the longitude is clamped to -180..180)
struct geo_box
{
  double south{ 0.0 };
  double north{ 0.0 };
  double west{ 0.0 };
  double east{ 0.0 };
};
geo_box box_around_cai(double lat, double lon, double radius_nm);
// the box grown outward to a grid of "step_deg" (so near searches share a cache entry)
geo_box box_on_grid_cai(const geo_box& box, double step_deg);
// "lat,lon,bearing" (mx_way_pick_node) -> lat, lon (and the bearing when there is one);
// false when malformed
bool parse_picked_node_cai(std::string_view text, double& lat, double& lon, std::optional<double>* bearing_deg = nullptr);
// build 84: the class names that are safe in SQL and Overpass (a-z, 0-9, "_"); others dropped
std::vector<std::string> safe_class_names_cai(const std::vector<std::string>& names);

} // namespace mx::generate
