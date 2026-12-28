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
#include <utility>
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

// build 94: an airport's size class, from what the database knows:
//   large: a hard runway of 2500 m or more, or airliner ramps with a hard runway of 1800 m or more
//   small: the longest runway under 1500 m and no airliner ramps
//   medium: the rest
enum class airport_size
{
  small,
  medium,
  large,
};
inline constexpr int k_size_large_hard_rw_m        = 2500;
inline constexpr int k_size_large_with_ramps_rw_m  = 1800;
inline constexpr int k_size_small_rw_m             = 1500;
airport_size airport_size_for_cai(int longest_rw_m, int longest_hard_rw_m, int airliner_ramps);
const char*  airport_size_text_cai(airport_size size);
// build 94: how likely each size is (relative; a size with no airport gives its share away; 0 =
// never unless nothing else is left). GA (props, floats, turboprops, none): 70 / 25 / 5; jets and
// bigger: 0 / 40 / 60; helicopters: none (every airport).
struct size_weights
{
  int small{ 70 };
  int medium{ 25 };
  int large{ 5 };
};
std::optional<size_weights> airport_size_weights_cai(std::optional<db::plane_category> plane);

// 101 fix1: a hospital's helipad: this near the hospital's point (OSM, or X-Plane's helipads)
inline constexpr double k_hospital_pad_search_m = 250.0;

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
  std::optional<airport_size> size;        // build 94: an airport from the database: its size class
  // build 95: Medevac "unknown exact location": the search marker (lat, lon), 0.4-0.6 nm away
  std::optional<std::pair<double, double>> search_at;
  // 101 fix1: a hospital's helipad (lat, lon), when OpenStreetMap has one near it (Overpass)
  std::optional<std::pair<double, double>> pad_at;
  double      distance_nm{ 0.0 };   // from the query's point (place_pick fills it)
  double      bearing_deg{ 0.0 };
};

std::string place_id_for_icao_cai(std::string_view icao);


// build 93: the route's shape (GA explore): how likely each direction is from the last stop,
// measured from the way the plane flew in. straight: within 30 deg of that way; back: within
// 60 deg of the way back; turn: the rest (left or right). The weights are relative (any scale);
// a part with no place left gives its share to the others; 0 = never, unless nothing else is left.
inline constexpr double k_route_straight_half_deg = 30.0;
inline constexpr double k_route_back_half_deg     = 60.0;
struct route_weights
{
  int straight{ 25 };
  int turn{ 70 };
  int back{ 5 };
};
enum class route_shape
{
  wander,        // 25 / 70 / 5: routes bend
  straight_on,   // 70 / 28 / 2: a cross-country trip
  loop,          // 10 / 85 / 5, and every turn to the same side (the first turn's side): back toward the start
  custom,        // the user's own weights
};
inline constexpr route_shape k_default_route_shape = route_shape::wander;
const char*                  route_shape_key_cai(route_shape shape);
const char*                  route_shape_label_cai(route_shape shape);
std::optional<route_shape>   route_shape_from_key_cai(std::string_view key);
route_weights                route_weights_for_cai(route_shape shape, const route_weights& custom);
// build 93: a later stop is not this near any earlier stop (the start too): the leg's shortest
// distance times this (soft: dropped when nothing else is left)
inline constexpr double k_keep_away_part = 0.5;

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
  // build 93: the route's shape (with avoid_bearing_deg: the way back): a weighted pick by
  // direction; turn_side: -1 left / +1 right only (soft), 0 either
  std::optional<route_weights>      weights;
  int                               turn_side{ 0 };
  std::vector<std::pair<double, double>> keep_away_from;   // lat, lon of the earlier stops
  std::optional<size_weights>       sizes;   // build 94: airports by size (places without a size: medium)
  double                            keep_away_nm{ 0.0 };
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
