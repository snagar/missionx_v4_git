#pragma once
// =====================================================================================
// core/db/sql_functions.hpp
// Developer: Snagar.Dev
//
// Role:
//   The Mission-X SQL functions of v3's extension-functions.h, registered on every
//   connection (database::open_cai), with the same names, arguments and text formats, so
//   v3 queries keep working. Standard maths (radians, cos, acos, sqrt, pi, ...) comes from
//   SQLite itself (SQLITE_ENABLE_MATH_FUNCTIONS, as in v3).
//
//   Text results always use "." as the decimal point (whatever the locale).
//
//   mx_calc_distance(lat1, lon1, lat2, lon2 [, radius])     distance in "radius" units
//       (default 3440.065 = nm). v4: haversine, safe for the same point twice (v3's acos
//       form could return NULL/NaN there).
//   mx_bearing(lat1, lon1, lat2, lon2)                       true bearing 0..360.
//       v4: with decimals (v3 cut it to whole degrees).
//   mx_get_center_between_2_points(lat1, lon1, lat2, lon2)   "lat,lon"
//       v4: the true great-circle middle (v3 rounded the distance to whole nm first).
//   mx_get_point_based_on_bearing_and_length_in_meters(lat, lon, bearing, meters)  "lat,lon"
//   mx_is_plane_in_rw_area(lat, lon, rw_lat1, rw_lon1, rw_lat2, rw_lon2, width_m [, radius_m])  1 / 0
//   mx_get_shortest_distance_to_rw_vector(lat, lon, rw_lat1, rw_lon1, rw_lat2, rw_lon2)
//       meters from the runway centre line; -1 when the point is before the first end
//       or past the second (v3: test mx_is_plane_in_rw_area first, as before).
//   mx_is_plane_in_airport_boundary(lat, lon, boundary)      1 / 0 (boundary "lat,lon|lat,lon|...")
//   OSM v2 "ways.geom" blobs (zigzag LEB128 deltas, degrees * 1e7, lat then lon):
//   mx_way_node_in_range(geom, nodes, lat, lon, min_nm, max_nm)          1 / 0 (min_nm < 0: no test)
//   mx_way_pick_node(geom, nodes, lat, lon, min_nm, max_nm [, seed])     "lat,lon,bearing" or NULL
//       v4: an optional 7th argument makes the pick repeatable (a mission seed).
//   mx_parse_geom(geom [, nodes])                                        "lat,lon|lat,lon|..." (7 decimals)
//
//   Aggregates (M1a-2): median(x), stdev(x), variance(x) (sample, n - 1, as v3); NULLs skipped;
//   median of nothing = NULL, stdev / variance of one value or nothing = 0.
//
// The maths is also available to C++ (geo_*_cai, below).
// =====================================================================================

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct sqlite3;

namespace mx::db
{

inline constexpr double k_geo_earth_radius_m  = 6371008.8;   // mean earth radius
inline constexpr double k_geo_earth_radius_nm = 3440.065;

struct geo_point
{
  double lat{ 0.0 };
  double lon{ 0.0 };
};

void register_mx_sql_functions_cai(sqlite3* db);

geo_point geo_destination_cai(geo_point from, double bearing_deg, double meters, double radius_m = k_geo_earth_radius_m);
geo_point geo_midpoint_cai(geo_point a, geo_point b);
// Along the runway line from "a" to "b" (meters, negative = before "a") and across it
// (meters, + = right of the a->b direction). Local flat frame: fine for runway sizes.
void      geo_runway_frame_cai(geo_point a, geo_point b, geo_point p, double& along_m, double& across_m, double radius_m = k_geo_earth_radius_m);
bool      geo_in_runway_area_cai(geo_point p, geo_point a, geo_point b, double width_m, double radius_m = k_geo_earth_radius_m);
bool      geo_point_in_polygon_cai(geo_point p, const std::vector<geo_point>& polygon);
// "lat,lon|lat,lon|..." (malformed pairs skipped)
std::vector<geo_point> geo_parse_points_cai(std::string_view text);
// OSM v2 geometry blob. nodes < 0: until the end. nullopt on a corrupt blob.
std::optional<std::vector<geo_point>> geo_decode_way_cai(const unsigned char* data, std::size_t size, int nodes);

} // namespace mx::db
