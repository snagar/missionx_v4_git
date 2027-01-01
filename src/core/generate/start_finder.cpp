// =====================================================================================
// core/generate/start_finder.cpp
// Developer: Snagar.Dev
// build 86: see start_finder.hpp.
// =====================================================================================

#include "core/generate/start_finder.hpp"

#include <fmt/format.h>

#include "core/engine/geo.hpp"
#include "core/log/log.hpp"
#include "core/map/airport_start.hpp"

namespace mx::generate
{

namespace
{

std::string airport_label_cai(const db::airport_row& row)
{
  return row.name.empty() ? row.icao : fmt::format("{} {}", row.icao, row.name);
}

// a ramp at "row" for the plane, as a start place
start_result ramp_start_cai(db::xp_queries_cai& queries, const db::airport_row& row, std::optional<db::plane_category> category, std::mt19937& rng)
{
  start_result result;
  const auto   ramps = queries.ramps_cai(row.id);
  // build 92: the plane's size and use (airliners: an airline gate first)
  map::ramp_wish wish;
  wish.category      = category;
  wish.use           = map::default_ramp_use_cai(category);
  const auto   pick  = map::pick_ramp_for_cai(ramps, wish, rng);
  const auto   index = pick.index;
  LOG_INFO("generate: the start at {}: {} ({} ramps)", row.icao, pick.why, ramps.size());
  place        start;
  start.kind = place_kind::start_point;
  start.id   = place_id_for_icao_cai(row.icao);
  start.icao = row.icao;
  start.name = row.name.empty() ? row.icao : row.name;
  if (index)
  {
    const auto& ramp  = ramps[*index];
    start.lat         = ramp.lat;
    start.lon         = ramp.lon;
    start.heading_deg = ramp.heading_deg;
    start.detail      = ramp.name;
    result.text       = fmt::format("{}, ramp {}", airport_label_cai(row), ramp.name);
  }
  else
  {
    // no ramp suits: the airport's datum (X-Plane places the plane there)
    start.lat   = row.lat;
    start.lon   = row.lon;
    result.text = fmt::format("{} (no ramp for this plane: the airport's centre)", airport_label_cai(row));
  }
  result.start = start;
  return result;
}

} // namespace

const char* start_kind_key_cai(start_kind kind)
{
  switch (kind)
  {
    case start_kind::plane_position: return "plane_position";
    case start_kind::ramp_here:      return "ramp_here";
    case start_kind::chosen_airport: return "chosen_airport";
  }
  return "plane_position";
}

std::optional<start_kind> start_kind_from_key_cai(std::string_view key)
{
  for (const start_kind kind : { start_kind::plane_position, start_kind::ramp_here, start_kind::chosen_airport })
    if (key == start_kind_key_cai(kind))
      return kind;
  return std::nullopt;
}

start_result find_start_cai(db::xp_queries_cai& queries, start_kind kind, const sim::plane_state& plane, std::optional<db::plane_category> category,
                            std::string_view icao, std::mt19937& rng)
{
  start_result result;
  const bool   ready = queries.ready_cai();
  std::optional<db::xp_queries_cai::airport_at_result> here;
  if (ready)
    here = queries.airport_at_cai(plane.lat, plane.lon);

  if (kind == start_kind::plane_position)
  {
    place start;
    start.kind  = place_kind::start_point;
    start.id    = "start";
    start.lat   = plane.lat;
    start.lon   = plane.lon;
    result.air  = !plane.on_ground;
    // 112 fix1: on the ground the plane's heading is kept too: the mission is tied to this place
    // (its targets are around it), so a start from the Missions list later moves the plane back.
    // In the air: no heading (where the plane is: a flight state cannot be made again).
    if (!result.air)
      start.heading_deg = plane.heading_deg;
    if (here && !result.air)
    {
      start.icao  = here->row.icao;
      start.name  = here->row.name.empty() ? here->row.icao : here->row.name;
      result.text = airport_label_cai(here->row);
    }
    else
    {
      start.name  = "your position";
      result.text = result.air ? "your position (in the air)" : "your position";
    }
    result.start = start;
    return result;
  }

  if (!ready)
  {
    result.error = "The airport database is not ready yet.";
    return result;
  }
  if (kind == start_kind::ramp_here)
  {
    if (here)
      return ramp_start_cai(queries, here->row, category, rng);
    db::airport_filter filter;
    filter.category   = category;
    const auto nearby = queries.airports_near_cai(plane.lat, plane.lon, 0.0, k_start_near_airport_nm, filter, 1);
    if (nearby.empty())
    {
      result.error = fmt::format("No airport for this plane within {:.0f} nm.", k_start_near_airport_nm);
      return result;
    }
    return ramp_start_cai(queries, nearby.front(), category, rng);
  }

  // chosen_airport
  if (icao.empty())
  {
    result.error = "Type the airport's ICAO.";
    return result;
  }
  const auto row = queries.airport_by_icao_cai(icao, plane.lat, plane.lon);
  if (!row)
  {
    result.error = fmt::format("No airport \"{}\" in the X-Plane database.", icao);
    return result;
  }
  return ramp_start_cai(queries, *row, category, rng);
}

bool plane_needs_move_cai(const sim::plane_state& plane, const place& start, bool air_start)
{
  if (air_start || !start.heading_deg)
    return false;   // where the plane is: never moved
  if (!plane.on_ground)
    return true;
  return engine::distance_m_cai({ plane.lat, plane.lon }, { start.lat, start.lon }) > k_start_move_m;
}

} // namespace mx::generate
