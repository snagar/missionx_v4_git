// =====================================================================================
// src/core/flightplan/vfr_route.cpp
// Developer: Snagar.Dev
//
// Role: see vfr_route.hpp (build 106).
// =====================================================================================

#include "core/flightplan/vfr_route.hpp"

#include <algorithm>
#include <cmath>

namespace mx::flightplan
{

namespace
{

constexpr double k_pi           = 3.14159265358979323846;
constexpr double k_earth_nm     = 3440.065;   // the earth's radius in nm
constexpr double k_box_step_mul = 2.0;        // a search box every 2 corridor widths along the line
constexpr double k_nm_per_deg   = 60.0;

double rad_cai(double deg)
{
  return deg * k_pi / 180.0;
}

// along-track and cross-track distance (nm) of a point from the great circle start -> end
struct track_place
{
  double along_nm{ 0.0 };
  double cross_nm{ 0.0 };
};

track_place track_place_cai(double start_lat, double start_lon, double end_lat, double end_lon, double lat, double lon)
{
  const double d13     = route_distance_nm_cai(start_lat, start_lon, lat, lon) / k_earth_nm;   // angular
  const double course  = rad_cai(initial_course_deg_cai(start_lat, start_lon, end_lat, end_lon));
  const double to_pt   = rad_cai(initial_course_deg_cai(start_lat, start_lon, lat, lon));
  const double cross   = std::asin(std::clamp(std::sin(d13) * std::sin(to_pt - course), -1.0, 1.0));
  const double cos_x   = std::cos(cross);
  const double along   = cos_x > 1e-12 ? std::acos(std::clamp(std::cos(d13) / cos_x, -1.0, 1.0)) : 0.0;
  // a point behind the start: its along-track distance is negative
  const double ahead   = std::cos(to_pt - course) >= 0.0 ? 1.0 : -1.0;
  return { ahead * along * k_earth_nm, std::abs(cross) * k_earth_nm };
}

} // namespace

double corridor_nm_cai(double distance_nm)
{
  return std::clamp(distance_nm * k_vfr_corridor_part, k_vfr_corridor_min_nm, k_vfr_corridor_max_nm);
}

double initial_course_deg_cai(double from_lat, double from_lon, double to_lat, double to_lon)
{
  const double p1 = rad_cai(from_lat), p2 = rad_cai(to_lat), dl = rad_cai(to_lon - from_lon);
  const double y  = std::sin(dl) * std::cos(p2);
  const double x  = std::cos(p1) * std::sin(p2) - std::sin(p1) * std::cos(p2) * std::cos(dl);
  const double deg = std::atan2(y, x) * 180.0 / k_pi;
  return std::fmod(deg + 360.0, 360.0);
}

// Boxes of about 2 x 2 corridor widths, one every 2 corridor widths along the great circle (the
// points between From and To, by straight steps in latitude / longitude: close enough for boxes
// that are wider than the corridor).
std::vector<vfr_box> vfr_search_boxes_cai(double from_lat, double from_lon, double to_lat, double to_lon)
{
  const double distance = route_distance_nm_cai(from_lat, from_lon, to_lat, to_lon);
  const double corridor = corridor_nm_cai(distance);
  const int    steps    = std::max(1, static_cast<int>(std::ceil(distance / (corridor * k_box_step_mul))));
  std::vector<vfr_box> boxes;
  for (int i = 0; i <= steps; ++i)
  {
    const double part    = static_cast<double>(i) / static_cast<double>(steps);
    const double lat     = from_lat + (to_lat - from_lat) * part;
    const double lon     = from_lon + (to_lon - from_lon) * part;
    const double half    = corridor * k_box_step_mul * 0.75;   // overlap a little
    const double dlat    = half / k_nm_per_deg;
    const double cos_lat = std::max(0.1, std::cos(rad_cai(std::min(std::abs(lat), 80.0))));
    const double dlon    = half / (k_nm_per_deg * cos_lat);
    boxes.push_back({ lat - dlat, lat + dlat, lon - dlon, lon + dlon });
  }
  return boxes;
}

std::optional<vfr_option> make_vfr_route_cai(const vfr_candidate& from, const vfr_candidate& to, const std::vector<vfr_candidate>& candidates,
                                             vfr_style style, const std::atomic<bool>* stop)
{
  const double total    = route_distance_nm_cai(from.lat, from.lon, to.lat, to.lon);
  const double corridor = corridor_nm_cai(total);

  // the corridor's points of this style (each ident and place once)
  struct placed
  {
    const vfr_candidate* candidate;
    double               along_nm;
    double               cross_nm;
  };
  std::vector<placed> pool;
  for (const auto& c : candidates)
  {
    const bool airport = c.kind == point_kind::airport;
    if (style == vfr_style::airports && !airport)
      continue;
    if (style == vfr_style::navaids && !airport && c.kind != point_kind::vor && c.kind != point_kind::ndb)
      continue;
    if (c.ident == from.ident || c.ident == to.ident)
      continue;
    const auto at = track_place_cai(from.lat, from.lon, to.lat, to.lon, c.lat, c.lon);
    if (at.cross_nm > corridor || at.along_nm <= k_vfr_min_progress_nm || at.along_nm >= total - k_vfr_min_progress_nm)
      continue;
    const bool twin = std::any_of(pool.begin(), pool.end(), [&c](const placed& p) {
      return p.candidate->ident == c.ident && route_distance_nm_cai(p.candidate->lat, p.candidate->lon, c.lat, c.lon) < 1.0;
    });
    if (!twin)
      pool.push_back({ &c, at.along_nm, at.cross_nm });
  }

  vfr_option option;
  option.style            = style == vfr_style::navaids ? k_vfr_style_navaids : k_vfr_style_airports;
  option.highest_field_ft = std::max(from.elev_ft, to.elev_ft);
  double cur_lat = from.lat, cur_lon = from.lon, cur_along = 0.0;
  std::vector<bool> used(pool.size(), false);
  for (int guard = 0; guard < k_vfr_max_points; ++guard)
  {
    if (stop != nullptr && stop->load())
      return std::nullopt;
    if (route_distance_nm_cai(cur_lat, cur_lon, to.lat, to.lon) <= k_vfr_leg_max_nm)
      break;
    // the next point: legs within the limit first; none: the nearest point ahead (a longer leg)
    int    best      = -1;
    double best_cost = 0.0;
    bool   best_fits = false;
    for (std::size_t i = 0; i < pool.size(); ++i)
    {
      if (used[i] || pool[i].along_nm < cur_along + k_vfr_min_progress_nm)
        continue;
      const auto&  c    = *pool[i].candidate;
      const double leg  = route_distance_nm_cai(cur_lat, cur_lon, c.lat, c.lon);
      const bool   fits = leg <= k_vfr_leg_max_nm;
      double       cost = fits ? std::abs(leg - k_vfr_leg_target_nm) + pool[i].cross_nm * k_vfr_cross_weight : leg;
      if (style == vfr_style::airports && !c.hard_runway)
        cost += k_vfr_soft_runway_nm;
      if (best < 0 || (fits && !best_fits) || (fits == best_fits && cost < best_cost))
      {
        best      = static_cast<int>(i);
        best_cost = cost;
        best_fits = fits;
      }
    }
    if (best < 0)
      break;   // nothing ahead: on to To
    const auto& chosen = pool[static_cast<std::size_t>(best)];
    used[static_cast<std::size_t>(best)] = true;
    option.points.push_back(*chosen.candidate);
    cur_lat   = chosen.candidate->lat;
    cur_lon   = chosen.candidate->lon;
    cur_along = chosen.along_nm;
  }
  if (option.points.empty())
    return std::nullopt;
  double lat = from.lat, lon = from.lon;
  for (const auto& p : option.points)
  {
    option.length_nm += route_distance_nm_cai(lat, lon, p.lat, p.lon);
    lat = p.lat;
    lon = p.lon;
    if (!option.route_text.empty())
      option.route_text += ' ';
    option.route_text += p.ident;
    if (p.kind == point_kind::airport)
      option.highest_field_ft = std::max(option.highest_field_ft, p.elev_ft);
  }
  option.length_nm += route_distance_nm_cai(lat, lon, to.lat, to.lon);
  return option;
}

int vfr_cruise_ft_cai(double magnetic_course_deg, int highest_field_ft, bool helicopter)
{
  constexpr int k_step_ft = 500;
  if (helicopter)
  {
    const int low = highest_field_ft + k_vfr_helo_margin_ft;
    return ((low + k_step_ft - 1) / k_step_ft) * k_step_ft;
  }
  const double course = std::fmod(std::fmod(magnetic_course_deg, 360.0) + 360.0, 360.0);
  const bool   east   = course < 180.0;
  const int    low    = std::max(highest_field_ft, 0) + k_vfr_terrain_margin_ft;
  // the altitudes of the rule: thousands + 500, odd thousands east, even thousands west
  for (int thousands = 1;; ++thousands)
  {
    if ((thousands % 2 == 1) != east)
      continue;
    const int altitude = thousands * 1000 + k_step_ft;
    if (altitude >= low)
      return altitude;
  }
}

bool vfr_cruise_fits_cai(int cruise_ft, double magnetic_course_deg, int highest_field_ft)
{
  if (cruise_ft < highest_field_ft + k_vfr_rule_floor_ft)
    return true;   // the rule is for 3 000 ft above the ground and higher
  if (cruise_ft % 1000 != 500)
    return false;
  const double course = std::fmod(std::fmod(magnetic_course_deg, 360.0) + 360.0, 360.0);
  const bool   odd    = (cruise_ft / 1000) % 2 == 1;
  return odd == (course < 180.0);
}

// apt.dat: 1 asphalt, 2 concrete; X-Plane 12: 20-38 asphalt, 50-57 concrete
bool hard_surface_cai(int apt_dat_surface)
{
  return apt_dat_surface == 1 || apt_dat_surface == 2 || (apt_dat_surface >= 20 && apt_dat_surface <= 38)
         || (apt_dat_surface >= 50 && apt_dat_surface <= 57);
}

} // namespace mx::flightplan
