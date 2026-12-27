#pragma once
// =====================================================================================
// core/engine/geo.hpp
// Developer: Snagar.Dev
//
// Role:
//   Small earth geometry for the engine: distance, bearing, a point at a bearing and
//   distance, and "is this point inside a polygon". Spherical earth (good to about 0.5%,
//   plenty for mission areas).
//
// Functions:
//   distance_m_cai()    - great-circle distance in meters.
//   bearing_deg_cai()   - initial bearing from a to b, 0..360 (true north).
//   destination_cai()   - the point at a bearing and distance from a start point.
//   inside_polygon_cai() - ray casting on lat / lon (areas are small, so this is fine).
//   polygon_center_cai() - the average of the points (a polygon's "position").
// =====================================================================================

#include <vector>

namespace mx::engine
{

struct geo_point
{
  double lat{ 0.0 };
  double lon{ 0.0 };
};

inline constexpr double k_earth_radius_m = 6371008.8;
inline constexpr double k_m_per_ft       = 0.3048;
inline constexpr double k_m_per_nm       = 1852.0;

double    distance_m_cai(const geo_point& a, const geo_point& b);
double    bearing_deg_cai(const geo_point& a, const geo_point& b);
// 97 fix10: a true bearing as magnetic (variation east positive: magnetic = true - variation), 0..360
double    magnetic_bearing_cai(double true_deg, double variation_deg);
geo_point destination_cai(const geo_point& start, double bearing_deg, double distance_m);
bool      inside_polygon_cai(const geo_point& p, const std::vector<geo_point>& polygon);
geo_point polygon_center_cai(const std::vector<geo_point>& polygon);

} // namespace mx::engine
