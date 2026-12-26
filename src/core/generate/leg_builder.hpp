#pragma once
// =====================================================================================
// core/generate/leg_builder.hpp
// Developer: Snagar.Dev
//
// Role:
//   build 84: a leg's contents, from its target place (v3: gen_leg_node, gen_task_node,
//   gen_trigger_node, gen_leg_start_messages, gen_2nm_to_N_nm_message, gen_3d_*):
//     - the task: land or hover (helicopters) / on the ground at the airport (planes)
//     - the target (the task, the name, the ICAO)
//     - messages: at the start, 2 nm before (a trigger), when done
//     - 3D objects: the scenario's accident scene at a pick-up (lined up with the road),
//       an ambulance at the hospital
//     - build 88: a pick-up that fell back to an airport / heliport: no accident scene, an
//       ambulance near the target, its own messages ("leg_pickup_airport_*")
//     - build 89: the scene keeps off runways, helipads and ramps (safe_spot): moved aside, or
//       left out with a note
//     - build 88: the mission has the "marker" and "ring_marker" objects, so the land / hover
//       markers are the target markers (before: the mission's first object was used)
//   The message texts come from query_texts by name ("leg_pickup_start" ...), with {name},
//   {detail}, {story}, {scenario} filled, so they can be reworded later without a build.
//   Inventory comes when the v4 mission model has it.
//
// Functions:
//   build_leg_cai()               - one leg and what it needs (messages, trigger, objects)
//   add_built_leg_cai()           - into a mission (object files once)
//   new_generated_mission_cai()   - the mission around the legs: info, start, briefing
//   object_id_for_file_cai()      - "mx_library/people/a.obj" -> "mx_library_people_a_obj"
// =====================================================================================

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "core/map/airport_start.hpp"
#include "core/generate/place.hpp"
#include "core/generate/recipe.hpp"
#include "core/generate/safe_spot.hpp"
#include "core/generate/scenario_data.hpp"
#include "core/mission/types.hpp"

namespace mx::generate
{

inline constexpr double k_pickup_land_radius_m   = 150.0;    // a road / trail spot: land close to the scene
inline constexpr double k_helipad_land_radius_m  = 300.0;    // a hospital, a heliport
inline constexpr double k_airport_land_radius_m  = 1000.0;   // a helicopter at an airport
inline constexpr double k_plane_area_radius_m    = 1500.0;   // a plane: on the ground this close to the airport's centre
inline constexpr double k_plane_hold_sec         = 10.0;
inline constexpr double k_near_message_nm        = 2.0;      // v3: the "2 nm" message
// build 88: a Medevac pick-up at an airport / heliport (no road was found): no accident scene,
// only the ambulance, this far from the target (not on the pad); the safe spot comes in build 89
inline constexpr double k_fallback_ambulance_m    = 60.0;
inline constexpr double k_fallback_ambulance_deg  = 135.0;

struct leg_build_input
{
  leg_role                role{ leg_role::landing };
  place                   target;
  int                     leg_index{ 0 };   // 0 = the first
  bool                    helicopter{ true };
  const scenario*         scenario_used{ nullptr };   // pick-ups: the call's scenario (its story and scene)
  const scenario_data*    data{ nullptr };
  std::uint32_t           seed{ 0 };        // the scene's draw
  const airport_features* features{ nullptr };   // build 89: the scene keeps off these
  // build 92: a leg at an airport (or a heliport, or back to a ramp start) gets a ramp to park
  // at, picked for this wish (none = no ramp)
  std::optional<map::ramp_wish> park_wish;
};

// build 95: the search marker's object (v3's random/obj); the hint's wording by the spot: a road, a
// trail, or a place ("trail" when the spot's detail names a path, track, footway, bridleway or trail)
inline constexpr const char* k_search_marker_object = "search_marker";
inline constexpr const char* k_search_marker_file   = "{random}/obj/marker01_q.obj";
inline constexpr int         k_search_hint_variants = 3;
std::string search_hint_kind_cai(const place& target);   // "road", "trail" or "place"

// build 92: a mission made by Generate (its id starts with "generated_", or it is based on a
// mission type: a template). Only these get "End this leg here" and "End now" (a success after
// the last leg) for now; a designer's own mission will need its designer's yes (not decided).
inline constexpr const char* k_generated_mission_prefix = "generated_";
bool mission_is_generated_cai(const mission::mission& made);

// build 96: a plane's landing target (its task area's centre, its marker) is never on a runway:
// over the leg's ramp to park at, else beside the nearest runway's middle (half its width + this),
// on the side away from the other runways. The area (k_plane_area_radius_m) still holds the runway.
inline constexpr double k_target_beside_runway_m = 40.0;
std::optional<engine::geo_point> off_runway_target_cai(const engine::geo_point& datum, const airport_features& features, std::string& why);

// build 92: the ramp for a leg at "target" (nullopt: not an airport, or no ramp suits); "why"
// says which ramp and why (for the log). A start at a ramp parks back at that ramp.
inline constexpr double k_park_search_m = 3000.0;   // the target airport's ramps: this near the target
std::optional<mission::park_spot> park_for_target_cai(const place& target, const airport_features& features, const map::ramp_wish& wish,
                                                      std::uint32_t seed, std::string& why);

struct built_leg
{
  mission::leg                      leg;
  std::vector<mission::message>     messages;
  std::vector<mission::trigger>     triggers;
  std::vector<mission::object_file> objects;
  std::string                       summary;   // for the log
  std::string                       scene_note;   // build 89: "the scene was moved 20 m (it was on runway 09/27)" ("" = none)
};

// build 88: a pick-up whose place is not a road / trail spot (an airport, a heliport)
bool pickup_fell_back_cai(leg_role role, const place& target);

std::string leg_id_for_index_cai(int leg_index);   // "leg_01"
std::string object_id_for_file_cai(std::string_view file);

built_leg build_leg_cai(const leg_build_input& input);
void      add_built_leg_cai(mission::mission& target_mission, built_leg built);

// The mission around generated legs: its id and title, the start, a short briefing.
mission::mission new_generated_mission_cai(const recipe& used, const place& start, std::string_view story);

} // namespace mx::generate
