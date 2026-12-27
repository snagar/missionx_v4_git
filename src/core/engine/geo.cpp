// =====================================================================================
// core/engine/geo.cpp
// Developer: Snagar.Dev
//
// Role:
//   Earth geometry (see geo.hpp).
// =====================================================================================

#include "core/engine/geo.hpp"

#include <cmath>

namespace mx::engine
{
namespace
{
constexpr double k_pi = 3.14159265358979323846;

double rad_cai(double deg)
{
  return deg * k_pi / 180.0;
}

double deg_cai(double rad)
{
  return rad * 180.0 / k_pi;
}
} // namespace

double distance_m_cai(const geo_point& a, const geo_point& b)
{
  const double dlat = rad_cai(b.lat - a.lat);
  const double dlon = rad_cai(b.lon - a.lon);
  const double h    = std::sin(dlat / 2) * std::sin(dlat / 2)
                   + std::cos(rad_cai(a.lat)) * std::cos(rad_cai(b.lat)) * std::sin(dlon / 2) * std::sin(dlon / 2);
  return 2.0 * k_earth_radius_m * std::asin(std::sqrt(std::fmin(1.0, h)));
}

double bearing_deg_cai(const geo_point& a, const geo_point& b)
{
  const double y = std::sin(rad_cai(b.lon - a.lon)) * std::cos(rad_cai(b.lat));
  const double x = std::cos(rad_cai(a.lat)) * std::sin(rad_cai(b.lat))
                 - std::sin(rad_cai(a.lat)) * std::cos(rad_cai(b.lat)) * std::cos(rad_cai(b.lon - a.lon));
  return std::fmod(deg_cai(std::atan2(y, x)) + 360.0, 360.0);
}

double magnetic_bearing_cai(double true_deg, double variation_deg)
{
  return std::fmod(std::fmod(true_deg - variation_deg, 360.0) + 360.0, 360.0);
}

geo_point destination_cai(const geo_point& start, double bearing_deg, double distance_m)
{
  const double d    = distance_m / k_earth_radius_m;
  const double brg  = rad_cai(bearing_deg);
  const double lat1 = rad_cai(start.lat);
  const double lon1 = rad_cai(start.lon);
  const double lat2 = std::asin(std::sin(lat1) * std::cos(d) + std::cos(lat1) * std::sin(d) * std::cos(brg));
  const double lon2 = lon1 + std::atan2(std::sin(brg) * std::sin(d) * std::cos(lat1), std::cos(d) - std::sin(lat1) * std::sin(lat2));
  return { deg_cai(lat2), std::fmod(deg_cai(lon2) + 540.0, 360.0) - 180.0 };
}

bool inside_polygon_cai(const geo_point& p, const std::vector<geo_point>& polygon)
{
  bool inside = false;
  for (std::size_t i = 0, j = polygon.size() - 1; i < polygon.size(); j = i++)
  {
    const auto& a = polygon[i];
    const auto& b = polygon[j];
    if (((a.lat > p.lat) != (b.lat > p.lat)) && (p.lon < (b.lon - a.lon) * (p.lat - a.lat) / (b.lat - a.lat) + a.lon))
      inside = !inside;
  }
  return inside;
}

geo_point polygon_center_cai(const std::vector<geo_point>& polygon)
{
  geo_point c;
  if (polygon.empty())
    return c;
  for (const auto& p : polygon)
  {
    c.lat += p.lat;
    c.lon += p.lon;
  }
  c.lat /= static_cast<double>(polygon.size());
  c.lon /= static_cast<double>(polygon.size());
  return c;
}

} // namespace mx::engine
