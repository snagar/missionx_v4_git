// =====================================================================================
// core/generate/safe_spot.cpp
// Developer: Snagar.Dev
// build 89: see safe_spot.hpp.
// =====================================================================================

#include "core/generate/safe_spot.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

#include <fmt/format.h>

#include "core/db/xp_queries.hpp"
#include "core/log/log.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::generate
{

namespace
{

constexpr double k_m_per_deg_lat = 111320.0;

// metres east / north of "origin" (flat: the distances here are a few km at most)
struct local_xy
{
  double east{ 0.0 };
  double north{ 0.0 };
};

local_xy to_local_cai(const engine::geo_point& origin, const engine::geo_point& point)
{
  const double cos_lat = std::cos(origin.lat * 3.14159265358979323846 / 180.0);
  return { (point.lon - origin.lon) * k_m_per_deg_lat * cos_lat, (point.lat - origin.lat) * k_m_per_deg_lat };
}

// the distance from a point to a segment (metres)
double distance_to_segment_m_cai(const engine::geo_point& point, const engine::geo_point& from, const engine::geo_point& to)
{
  const local_xy a       = to_local_cai(point, from);
  const local_xy b       = to_local_cai(point, to);
  const double   dx      = b.east - a.east;
  const double   dy      = b.north - a.north;
  const double   length2 = dx * dx + dy * dy;
  double         part    = length2 > 0.0 ? -(a.east * dx + a.north * dy) / length2 : 0.0;
  part                   = std::clamp(part, 0.0, 1.0);
  const double   east    = a.east + dx * part;
  const double   north   = a.north + dy * part;
  return std::sqrt(east * east + north * north);
}

double angle_gap_deg_cai(double first, double second)
{
  const double gap = std::fmod(std::fabs(first - second), 360.0);
  return gap > 180.0 ? 360.0 - gap : gap;
}

} // namespace

std::string blocked_by_cai(const airport_features& features, const engine::geo_point& point)
{
  for (const auto& runway : features.runways)
    if (distance_to_segment_m_cai(point, runway.end1, runway.end2) < runway.width_m / 2.0 + k_runway_clear_m)
      return fmt::format("runway {}", runway.name);
  for (const auto& pad : features.helipads)
  {
    const double size = pad.size_m > 0.0 ? pad.size_m : k_helipad_default_size_m;
    if (engine::distance_m_cai(point, pad.at) < size / 2.0 + k_helipad_clear_m)
      return fmt::format("helipad {}", pad.name);
  }
  for (const auto& ramp : features.ramps)
  {
    const double distance = engine::distance_m_cai(ramp.at, point);
    if (distance < k_ramp_clear_m)
      return fmt::format("ramp {}", ramp.name);
    if (distance < k_ramp_front_m && angle_gap_deg_cai(engine::bearing_deg_cai(ramp.at, point), ramp.heading_deg) < k_ramp_front_half_deg)
      return fmt::format("the front of ramp {}", ramp.name);
  }
  return {};
}

safe_scene make_scene_safe_cai(std::vector<placed_object> placed, const airport_features& features)
{
  safe_scene result;
  if (placed.empty() || features.empty())
  {
    result.objects = std::move(placed);
    return result;
  }
  // the first thing in the way at the planned place (for the note)
  std::string first_block;
  auto        lmbda_clear = [&features](const std::vector<placed_object>& objects, std::string* why) {
    for (const auto& object : objects)
      if (std::string block = blocked_by_cai(features, { object.lat, object.lon }); !block.empty())
      {
        if (why != nullptr)
          *why = std::move(block);
        return false;
      }
    return true;
  };
  if (lmbda_clear(placed, &first_block))
  {
    result.objects = std::move(placed);
    return result;
  }
  for (const double step_m : k_shift_steps_m)
    for (int direction = 0; direction < k_shift_directions; ++direction)
    {
      const double             bearing = 360.0 * direction / k_shift_directions;
      std::vector<placed_object> moved = placed;
      for (auto& object : moved)
      {
        const auto to = engine::destination_cai({ object.lat, object.lon }, bearing, step_m);
        object.lat    = to.lat;
        object.lon    = to.lon;
      }
      if (lmbda_clear(moved, nullptr))
      {
        result.objects = std::move(moved);
        result.moved_m = step_m;
        result.note    = fmt::format("the scene was moved {:.0f} m (it was on {})", step_m, first_block);
        return result;
      }
    }
  result.note = fmt::format("the scene was left out: no clear spot near {}", first_block);
  return result;
}

features_fn db_airport_features_cai(std::filesystem::path db_file)
{
  return [db_file = std::move(db_file)](double lat, double lon, double radius_m) {
    airport_features   features;
    const auto         started = std::chrono::steady_clock::now();
    db::xp_queries_cai queries;
    if (!queries.open_reader_cai(db_file))
      return features;
    const double dlat = radius_m / k_m_per_deg_lat;
    const double dlon = dlat / std::max(0.01, std::cos(lat * 3.14159265358979323846 / 180.0));
    // airports whose area touches the box (the R-tree); their runways, helipads and ramps
    for (const auto& runway : queries.runways_in_box_cai(lat - dlat, lat + dlat, lon - dlon, lon + dlon))
      features.runways.push_back({ { runway.lat1, runway.lon1 }, { runway.lat2, runway.lon2 }, runway.width_m, runway.end1 + "/" + runway.end2 });
    for (const auto& ramp : queries.ramps_in_box_cai(lat - dlat, lat + dlat, lon - dlon, lon + dlon))
    {
      features.ramp_rows.push_back(ramp);   // build 92
      if (ramp.is_helipad)
        features.helipads.push_back({ { ramp.lat, ramp.lon }, ramp.size_m, ramp.name });
      else
        features.ramps.push_back({ { ramp.lat, ramp.lon }, ramp.heading_deg, ramp.name });
    }
    // 101 fix1: the airport at the point: its boundary and runways (a plane's area)
    if (const auto at = queries.airport_at_cai(lat, lon))
    {
      features.airport_id      = at->row.id;
      features.boundary        = queries.boundary_cai(at->row.id);
      features.airport_runways = queries.runways_cai(at->row.id);
    }
    LOG_INFO("generate: around {:.5f},{:.5f} ({:.0f} m): {} runways, {} helipads, {} ramps, airport {} ({} runways, boundary {}) in {:.0f} ms", lat, lon,
             radius_m, features.runways.size(), features.helipads.size(), features.ramps.size(), features.airport_id, features.airport_runways.size(),
             features.boundary.empty() ? "no" : "yes",
             std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count());
    return features;
  };
}

} // namespace mx::generate
