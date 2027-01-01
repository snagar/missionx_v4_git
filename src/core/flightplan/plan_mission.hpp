#pragma once
// =====================================================================================
// src/core/flightplan/plan_mission.hpp
// Developer: Snagar.Dev
//
// Role:
//   Build 108: "Build a mission" (docs/FLIGHT_PLAN_DESIGN.md phase 6): the flight plan becomes
//   a Mission-X mission, made with Generate's parts (the start finder, the leg builder), so it
//   flies like a generated one (End now, the ramp to park at, checkpoints):
//     - one leg, From -> To: done on the ground inside To's boundary (planes) or on its pad /
//       landing ring (helicopters); a ramp at To for the plane to park at (the planned ramp)
//     - the start: a ramp at From for the plane (default), or where the plane is now (a
//       warning when that is not at From; the pilot decides)
//     - the alternate: landing there during the leg ends the mission as "diverted"
//     - opt-in: the route as an X-Plane .fms file next to the mission, loaded into the GPS /
//       FMS when the mission starts (gps.auto_load_to_fms + gps.fms_file)
//     - the briefing: the route, the runways, the cruise altitude, the departure time, the stage
//       notes, SimBrief's facts and METARs
//   The id starts with "generated_" (End now and "End this leg here" are offered, as for
//   Generate's missions). Saved as <missions folder>/random/mission/flight_plan.json (one slot of
//   its own: Generate's generated.json stays).
//
// Functions:
//   plan_mission_title_cai()  - "XAL77 KPDX to KSFO" / "KPDX to KSFO".
//   plan_briefing_text_cai()  - the briefing's text.
//   make_plan_mission_cai()   - the mission (or an error in plain words).
//   save_plan_mission_cai()   - the mission file (and its .fms when the GPS option is on).
// =====================================================================================

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "core/db/xp_queries.hpp"
#include "core/flightplan/flight_plan.hpp"
#include "core/flightplan/plan_advanced.hpp"
#include "core/flightplan/route_parser.hpp"
#include "core/generate/safe_spot.hpp"
#include "core/mission/types.hpp"
#include "core/sim/sim_interface.hpp"

namespace mx::db
{
class xp_queries_cai;
}

namespace mx::flightplan
{

inline constexpr const char* k_plan_mission_id     = "generated_flight_plan";
inline constexpr const char* k_plan_mission_folder = "random/mission";
inline constexpr const char* k_plan_mission_file   = "flight_plan.json";
inline constexpr const char* k_plan_mission_fms    = "flight_plan.fms";
inline constexpr double      k_plan_start_near_nm  = 3.0;   // "where I am": farther from From than this: a warning

enum class plan_start
{
  ramp_for_plane,   // a ramp at From for the plane (default)
  plane_position,   // where the plane is now
};

struct plan_mission_request
{
  flight_plan                       plan;      // the runways already set ("Auto" resolved)
  parsed_route                      route;
  plan_start                        start{ plan_start::ramp_for_plane };
  bool                              load_gps{ false };
  std::string                       fms_text;  // the X-Plane .fms text (load_gps)
  std::optional<db::plane_category> plane;     // the plane in X-Plane (none: as props)
  sim::plane_state                  plane_state;
  std::uint32_t                     seed{ 0 };
  advanced_options                  advanced;      // build 109: the time and the weight (all off: X-Plane's own)
  std::tm                           now_local{};   // build 109: the computer's local time ("the computer's")
  mx::weather::dataref_values       current_weather;   // 114: X-Plane's weather now (the wiring reads it for "save X-Plane's")
};

struct plan_mission_result
{
  std::optional<mission::mission> made;
  std::string                     error;        // plain words when there is no mission
  std::vector<std::string>        warnings;     // for the pilot ("Your plane is 312 nm from KPDX.")
  std::string                     start_text;   // "KPDX Portland Intl, ramp A3"
  std::string                     park_text;    // "KSFO ramp G12" ("" = none)
};

std::string         plan_mission_title_cai(const flight_plan& plan);
std::string         plan_briefing_text_cai(const flight_plan& plan, const parsed_route& route);
plan_mission_result make_plan_mission_cai(db::xp_queries_cai& queries, const generate::features_fn& features, const plan_mission_request& request);
// <missions folder>/random/mission/flight_plan.json (and flight_plan.fms when fms_text is not "");
// the file written, or "" (error says why)
std::filesystem::path save_plan_mission_cai(const mission::mission& made, const std::filesystem::path& missions_folder, const std::string& fms_text,
                                            std::string& error);

} // namespace mx::flightplan
