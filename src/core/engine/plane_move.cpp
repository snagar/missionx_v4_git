// =====================================================================================
// core/engine/plane_move.cpp
// Developer: Snagar.Dev
// build 87: see plane_move.hpp.
// =====================================================================================

#include "core/engine/plane_move.hpp"

#include <algorithm>
#include <cmath>

#include <fmt/format.h>

#include "core/log/log.hpp"

namespace mx::engine
{

const char* move_kind_text_cai(move_kind kind)
{
  switch (kind)
  {
    case move_kind::on_ground: return "on the ground";
    case move_kind::above:     return "above it";
    case move_kind::before:    return "2 nm before it";
  }
  return "on the ground";
}

move_point move_point_cai(const move_request& request, const sim::plane_state& plane)
{
  const geo_point target{ request.lat, request.lon };
  move_point      point{ request.lat, request.lon, plane.heading_deg };
  // the way in: from the previous target, else from the plane (the plane at the point: its heading)
  const geo_point from      = request.came_from.value_or(geo_point{ plane.lat, plane.lon });
  const bool      same      = distance_m_cai(from, target) < 1.0;
  const double    inbound   = same ? plane.heading_deg : bearing_deg_cai(from, target);
  switch (request.kind)
  {
    case move_kind::on_ground: point.heading_deg = request.heading_deg.value_or(inbound); break;
    case move_kind::above:     point.heading_deg = inbound; break;
    case move_kind::before:
    {
      const geo_point start = destination_cai(target, std::fmod(inbound + 180.0, 360.0), k_move_before_nm * k_m_per_nm);
      point.lat             = start.lat;
      point.lon             = start.lon;
      point.heading_deg     = inbound;
      break;
    }
  }
  return point;
}

move_plan plan_move_cai(const move_request& request, const sim::plane_state& plane, std::optional<double> ground_elev_m)
{
  const move_point point = move_point_cai(request, plane);
  move_plan        plan;
  plan.lat         = point.lat;
  plan.lon         = point.lon;
  plan.heading_deg = point.heading_deg;
  if (request.kind == move_kind::on_ground)
  {
    plan.text = fmt::format("moved by the pilot to {} on the ground ({:.6f}, {:.6f}, heading {:.0f})", request.label, plan.lat, plan.lon,
                            plan.heading_deg);
    return plan;
  }
  // into the air: the approach height above the ground there, a speed that flies, paused
  const bool   known  = ground_elev_m.has_value();
  const double ground = known ? *ground_elev_m : plane.elev_m - plane.agl_m;   // not known there: the ground under the plane
  plan.elev_m         = ground + request.approach_agl_ft * k_m_per_ft;
  const double min_kt = request.helicopter ? k_move_min_speed_helo_kt : k_move_min_speed_plane_kt;
  plan.speed_mps      = std::max(plane.ground_speed_mps, min_kt * k_m_per_s_per_kt);
  plan.pause          = true;
  plan.text = fmt::format("moved by the pilot {} {} ({:.6f}, {:.6f}): {:.0f} ft above the ground{}, heading {:.0f}, {:.0f} kt, paused",
                          move_kind_text_cai(request.kind), request.label, plan.lat, plan.lon, request.approach_agl_ft,
                          known ? "" : " (the ground there is not known: the ground under the plane was used)", plan.heading_deg,
                          plan.speed_mps / k_m_per_s_per_kt);
  return plan;
}

bool execute_move_cai(sim::sim_interface_cai& sim, const move_request& request, move_plan& done)
{
  // 88 fix2: each step is in the log before it runs (a hang shows where it stopped); the pause
  // comes before the move, so X-Plane never flies on while the scenery loads there
  const auto            plane  = sim.plane_cai();
  const move_point      point  = move_point_cai(request, plane);
  std::optional<double> ground;
  if (request.kind != move_kind::on_ground)
  {
    LOG_INFO("plane move: probing the ground at {:.5f},{:.5f}", point.lat, point.lon);
    if (const auto sample = sim.terrain_at_cai(point.lat, point.lon))
      ground = sample->elev_m;
  }
  done = plan_move_cai(request, plane, ground);
  if (done.pause)
  {
    LOG_INFO("plane move: pausing X-Plane");
    sim.set_paused_cai(true);
  }
  LOG_INFO("plane move: placing the plane: {}", done.text);
  const bool ok = sim.place_plane_cai(done.lat, done.lon, done.elev_m, done.heading_deg, done.speed_mps);
  if (!ok && done.pause)
    sim.set_paused_cai(false);   // not moved: no reason to stay paused
  LOG_INFO("plane move: {} -> {}", done.text, ok ? "done" : "failed (the scenery there is not loaded?)");
  return ok;
}

// build 96 -------------------------------------------------------------------------------

bool mission_tied_to_place_cai(const mx::mission::mission& m)
{
  // an older generated file keeps no heading; an airport's ICAO at the start says it was made on
  // the ground (Generate writes the ICAO only for a ground start); new files keep the heading
  return m.info.id.rfind("generated_", 0) == 0 && !m.start.heading_deg && !m.start.elev_ft && m.start.icao.has_value() && (m.start.lat != 0.0 || m.start.lon != 0.0);
}

bool start_needs_move_cai(const mx::sim::plane_state& plane, const mx::mission::start_location& start, bool tied_to_place)
{
  if ((!start.heading_deg && !tied_to_place) || (start.lat == 0.0 && start.lon == 0.0))
    return false;   // where the plane is: never moved
  if (!plane.on_ground)
    return true;
  return distance_m_cai({ plane.lat, plane.lon }, { start.lat, start.lon }) > k_start_move_radius_m;
}

bool move_to_start_cai(mx::sim::sim_interface_cai& sim, const mx::mission::start_location& start, std::string& note)
{
  const auto   plane    = sim.plane_cai();
  const double distance = distance_m_cai({ plane.lat, plane.lon }, { start.lat, start.lon });
  std::optional<double> elev;
  if (start.elev_ft)
    elev = *start.elev_ft * k_m_per_ft;
  // 112 fix1: no heading known (an older generated mission): the plane keeps its own heading
  bool moved = sim.place_plane_cai(start.lat, start.lon, elev, start.heading_deg.value_or(plane.heading_deg), elev ? k_start_air_speed_mps : 0.0);
  if (!moved && start.icao)
    moved = sim.place_at_airport_cai(*start.icao);
  note = moved ? fmt::format("The plane was moved to the start ({:.1f} km away).", distance / 1000.0)
               : std::string("Could not move the plane to the start (the scenery is not loaded there): fly closer, or start where you are.");
  LOG_INFO("mission: start: move the plane {:.0f} m to {:.6f},{:.6f}{}: {}", distance, start.lat, start.lon, elev ? " (in the air)" : "",
           moved ? "done" : "failed");
  return moved;
}

} // namespace mx::engine
