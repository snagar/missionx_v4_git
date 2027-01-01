#pragma once
// =====================================================================================
// core/engine/plane_move.hpp
// Developer: Snagar.Dev
//
// Role:
//   build 87: move the plane from the map (opt-in, Settings > Mission map): to a mission
//   target or any point, three ways:
//     on_ground - at the point, on the ground, stopped (heading along a road / runway when known)
//     above     - over the point at the approach height above the ground
//     before    - k_move_before_nm before the point, on the way in from the previous target (or
//                 from where the plane is), heading at it, at the approach height
//   Heights are above the ground: the terrain is probed at the new place (X-Plane, main thread);
//   not known there: the ground under the plane is used. A move into the air keeps a speed
//   that flies (the plane's, at least k_move_min_speed_*_kt) and pauses X-Plane.
//   Every move while a mission is flown goes to the log and the flight's events (the stats
//   database, when Stats is ported).
//
// Functions:
//   move_point_cai()   - where the plane goes (lat, lon, heading)
//   plan_move_cai()    - the whole move: place, height, heading, speed, pause, its text
//   execute_move_cai() - does it on a sim (probe, place, pause)
//   move_kind_text_cai()
// =====================================================================================

#include <optional>
#include <string>

#include "core/engine/geo.hpp"
#include "core/mission/types.hpp"
#include "core/sim/sim_interface.hpp"

namespace mx::engine
{

inline constexpr double k_move_before_nm            = 2.0;
inline constexpr double k_move_min_speed_plane_kt   = 80.0;
inline constexpr double k_move_min_speed_helo_kt    = 30.0;
inline constexpr double k_m_per_s_per_kt            = 0.514444;

enum class move_kind
{
  on_ground,
  above,
  before,
};

const char* move_kind_text_cai(move_kind kind);   // "on the ground", "above it", "2 nm before it"

struct move_request
{
  move_kind                kind{ move_kind::on_ground };
  double                   lat{ 0.0 };
  double                   lon{ 0.0 };
  std::string              label;                 // "Leg 2: Hill Road", "a point on the map"
  std::optional<double>    heading_deg;           // on the ground: along a road / runway
  std::optional<geo_point> came_from;             // "before": the previous target (none: the plane)
  bool                     helicopter{ false };
  double                   approach_agl_ft{ 1000.0 };
};

struct move_point
{
  double lat{ 0.0 };
  double lon{ 0.0 };
  double heading_deg{ 0.0 };
};

struct move_plan
{
  double                lat{ 0.0 };
  double                lon{ 0.0 };
  std::optional<double> elev_m;        // none = on the ground (the sim finds the ground)
  double                heading_deg{ 0.0 };
  double                speed_mps{ 0.0 };
  bool                  pause{ false };
  std::string           text;          // for the log and the flight's events
};

move_point move_point_cai(const move_request& request, const sim::plane_state& plane);
// ground_elev_m: the terrain at move_point_cai() (none: not known there)
move_plan  plan_move_cai(const move_request& request, const sim::plane_state& plane, std::optional<double> ground_elev_m);
// Probes, places the plane, pauses for a move into the air. False when the sim could not place it.
bool       execute_move_cai(sim::sim_interface_cai& sim, const move_request& request, move_plan& done);

// build 96: one start rule for every mission (v3): a start with a heading (an exact spot: a ramp,
// a runway end) moves the plane there when it is more than k_start_move_radius_m away or in the
// air; a start without a heading (where the plane is) never moves it. A checkpoint puts the plane
// where it was saved instead (no start move).
inline constexpr double k_start_move_radius_m = 20.0;
inline constexpr double k_start_air_speed_mps = 60.0;   // a start in the air: this fast (as before)
// 112 fix1: "tied_to_place": a mission made around its start (a generated one): moved back even
// without a heading (older generated files; the plane's own heading is used then)
bool start_needs_move_cai(const mx::sim::plane_state& plane, const mx::mission::start_location& start, bool tied_to_place = false);
bool mission_tied_to_place_cai(const mx::mission::mission& m);   // 112 fix1: a generated mission with a ground start
// Moves the plane to the start (on the ground; in the air at the start's elevation when it has
// one); the airport's default start when the scenery is not loaded there. "note" says what happened.
bool move_to_start_cai(mx::sim::sim_interface_cai& sim, const mx::mission::start_location& start, std::string& note);

} // namespace mx::engine
