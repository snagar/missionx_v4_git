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

// 101 fix1: a helicopter's landing radius by what is known about the spot
inline constexpr double k_precise_land_radius_m   = 20.0;     // on a known pad: a helipad, a ramp, a runway point, the start spot
inline constexpr double k_osm_pad_land_radius_m   = 50.0;     // 102 fix5: a helipad only in OpenStreetMap (with the ring and a warning)
inline constexpr double k_hospital_no_pad_radius_m = 100.0;   // a hospital without a known helipad (the last try; with a warning)
inline constexpr double k_scene_land_radius_m     = 300.0;    // 102 fix7: a road / trail / piste scene: land within this
inline constexpr double k_area_land_radius_m      = 500.0;    // nothing better is known (an airport without its data)
inline constexpr double k_land_radius_min_m       = 20.0;     // every landing radius: at least this
inline constexpr double k_land_radius_max_m       = 500.0;    // and at most this
inline constexpr double k_runway_point_in_m       = 150.0;    // a runway point "start" / "end": this far in from the threshold
inline constexpr double k_pad_scene_min_m         = 25.0;     // 102 fix5: a hospital's ambulance: this far from its helipad ..
inline constexpr double k_pad_scene_max_m         = 40.0;     // .. up to this (off the pad)
// 102 fix7: a hover (wilderness scenes only, never on a pad): a 20 m zone beside the scene, on
// the side away from its objects (the rotor wash off the people)
inline constexpr double k_hover_radius_m          = 20.0;
inline constexpr double k_scene_no_help_nm        = 5.0;      // 102 fix12: a scene: no distance / bearing / arrow closer in
inline constexpr double k_hover_offset_m          = 35.0;
inline constexpr double k_hover_spread_limit      = 0.3;      // the objects' mean direction is weaker than this: all around (use the way)
// 102 fix7: generated scenes: the farthest an object may stand from the spot (pulled back when farther)
inline constexpr double k_road_people_max_m       = 100.0;
inline constexpr double k_road_vehicle_max_m      = 100.0;
inline constexpr double k_fire_truck_max_m        = 50.0;
inline constexpr double k_wild_people_max_m       = 50.0;
inline constexpr double k_wild_vehicle_max_m      = 80.0;
// 101 fix1: a plane: on the ground inside the airport: its boundary (apt.dat), else its runways'
// outline grown by this; a circle of k_plane_area_radius_m when neither is known
inline constexpr double k_plane_area_grace_m      = 150.0;
inline constexpr double k_plane_area_radius_m     = 1500.0;
double clamp_land_radius_cai(double radius_m);

// 101 fix1: where a helicopter lands and how precisely
struct land_plan
{
  engine::geo_point at;
  double            radius_m{ k_scene_land_radius_m };
  bool              rings{ true };   // false: the target marker only
  bool              on_pad{ false }; // 102 fix5: "at" is a helipad (X-Plane's or OSM's): a hospital's scene stands beside it
  std::string       why;             // for the log
  std::string       warning;         // for the pilot ("" = none): a hospital without a known helipad
};
land_plan helicopter_land_plan_cai(const place& target, leg_role role, const airport_features* features,
                                   const std::optional<mission::park_spot>& park, std::uint32_t seed);
// 101 fix1: a plane's area at an airport (lat, lon points; empty: none known, use the circle)
std::vector<engine::geo_point> plane_airport_area_cai(const airport_features& features, std::string& why);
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
  object_exists_fn              object_exists;   // 102 fix7: a pool's object that X-Plane lacks: another one
};

// 102 fix7: a pick-up hovers? The scenario's hint ("land" / "land_hover"), else the way: a trail
// or a piste may hover, a road lands. Hospitals, pads and airports never hover.
bool pickup_hovers_cai(const place& target, const scenario* used);
// 102 fix7: the hover spot: k_hover_offset_m from the spot, away from the objects (the way's side
// when they stand all around or there are none; else south)
engine::geo_point hover_spot_cai(const engine::geo_point& spot, const std::vector<placed_object>& objects, std::optional<double> way_bearing_deg);
// 102 fix7: an object's kind by its file: "fire" (a fire truck), "vehicle" (vehicles/), else "people"
std::string scene_object_kind_cai(const std::string& file);
// 102 fix7: objects farther than their limit are pulled back toward the spot; one that lands on
// something (runway, pad, ramp) is left out. The note says what changed ("" = nothing).
std::string cap_scene_cai(std::vector<placed_object>& objects, const engine::geo_point& spot, bool wilderness, const airport_features* features);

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
  std::string                       land_warning; // 101 fix1: for the pilot ("No helipad is known at ...": "" = none)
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
