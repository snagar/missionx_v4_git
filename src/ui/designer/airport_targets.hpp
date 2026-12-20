#pragma once
// =====================================================================================
// ui/designer/airport_targets.hpp
// Developer: Snagar.Dev
//
// Role:
//   build 47: the airport targets, shared by the map's airport panel and the Inspector's
//   ICAO fields:
//     land_target_cai() - "land at the airport": its boundary, else its runways + the grace
//                         margin, else (a heliport, or only helipads) a circle around its
//                         first helipad, else a circle at the datum. On the ground.
//     park_target_cai() - "park at a ramp": a random ramp for the plane type (v3 order),
//                         else the centre of the longest runway, else the datum.
//   Each returns the area and a short text that says what it is (for the status line).
// =====================================================================================

#include <random>
#include <string>
#include <vector>

#include <fmt/format.h>

#include "core/db/xp_queries.hpp"
#include "core/designer/edit_ops.hpp"
#include "core/map/airport_start.hpp"

namespace mx::ui
{

inline constexpr double k_default_airport_land_radius_m = 1000.0;   // no boundary, runway or helipad: this circle
inline constexpr double k_default_helipad_land_radius_m = 30.0;     // a heliport: around its helipad

struct airport_target
{
  mx::designer::ops::target_area area;
  std::string                    what;
};

inline airport_target land_target_cai(const mx::db::airport_row& row, const std::string& boundary, const std::vector<mx::db::runway_row>& runways,
                                      const std::vector<mx::db::ramp_row>& ramps)
{
  airport_target t;
  const bool     heliport = row.ap_type == 17 || row.is_oilrig;
  if (!heliport)
    t.area.polygon = mx::map::land_area_cai(boundary, runways);
  if (!t.area.polygon.empty())
  {
    t.what = fmt::format("land anywhere inside the airport ({}, {} points)",
                         boundary.empty() ? "its runways + " + std::to_string(static_cast<int>(mx::map::k_default_runway_grace_m)) + " m"
                                          : std::string("its boundary"),
                         t.area.polygon.size());
    return t;
  }
  // a heliport (or no boundary and no runway): its first helipad, else the datum
  for (const auto& r : ramps)
    if (r.is_helipad)
    {
      t.area.center_lat = r.lat;
      t.area.center_lon = r.lon;
      t.area.radius_m   = k_default_helipad_land_radius_m;
      t.what            = fmt::format("land on the helipad {} ({:.8f}, {:.8f}), within {:.0f} m", r.name, r.lat, r.lon, t.area.radius_m);
      return t;
    }
  t.area.center_lat = row.lat;
  t.area.center_lon = row.lon;
  t.area.radius_m   = heliport ? k_default_helipad_land_radius_m * 2.0 : k_default_airport_land_radius_m;
  t.what            = fmt::format("land within {:.0f} m of {:.8f}, {:.8f}", t.area.radius_m, row.lat, row.lon);
  return t;
}

inline airport_target park_target_cai(const mx::db::airport_row& row, const std::vector<mx::db::runway_row>& runways,
                                      const std::vector<mx::db::ramp_row>& ramps, mx::db::plane_category category, std::mt19937& rng)
{
  airport_target t;
  t.area.radius_m = mx::map::k_default_park_radius_m;
  if (const auto i = mx::map::pick_ramp_cai(ramps, category, rng))
  {
    const auto& r     = ramps[*i];
    t.area.center_lat = r.lat;
    t.area.center_lon = r.lon;
    t.what            = fmt::format("park at {} ({:.8f}, {:.8f}), within {:.0f} m", r.name.empty() ? "a ramp" : r.name, r.lat, r.lon, t.area.radius_m);
    return t;
  }
  if (!runways.empty())
  {
    const auto& w     = runways.front();
    t.area.center_lat = (w.lat1 + w.lat2) * 0.5;
    t.area.center_lon = (w.lon1 + w.lon2) * 0.5;
    t.area.radius_m   = mx::map::k_default_runway_park_radius_m;
    t.what = fmt::format("no ramp suits: stop at the centre of runway {}/{} ({:.8f}, {:.8f}), within {:.0f} m", w.end1, w.end2, t.area.center_lat,
                         t.area.center_lon, t.area.radius_m);
    return t;
  }
  t.area.center_lat = row.lat;
  t.area.center_lon = row.lon;
  t.area.radius_m   = k_default_airport_land_radius_m;
  t.what            = fmt::format("no ramp or runway: within {:.0f} m of {:.8f}, {:.8f}", t.area.radius_m, row.lat, row.lon);
  return t;
}

} // namespace mx::ui
