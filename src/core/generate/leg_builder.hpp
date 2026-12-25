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

#include "core/generate/place.hpp"
#include "core/generate/recipe.hpp"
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

struct leg_build_input
{
  leg_role                role{ leg_role::delivery };
  place                   target;
  int                     leg_index{ 0 };   // 0 = the first
  bool                    helicopter{ true };
  const scenario*         scenario_used{ nullptr };   // pick-ups: the call's scenario (its story and scene)
  const scenario_data*    data{ nullptr };
  std::uint32_t           seed{ 0 };        // the scene's draw
};

struct built_leg
{
  mission::leg                      leg;
  std::vector<mission::message>     messages;
  std::vector<mission::trigger>     triggers;
  std::vector<mission::object_file> objects;
  std::string                       summary;   // for the log
};

std::string leg_id_for_index_cai(int leg_index);   // "leg_01"
std::string object_id_for_file_cai(std::string_view file);

built_leg build_leg_cai(const leg_build_input& input);
void      add_built_leg_cai(mission::mission& target_mission, built_leg built);

// The mission around generated legs: its id and title, the start, a short briefing.
mission::mission new_generated_mission_cai(const recipe& used, const place& start, std::string_view story);

} // namespace mx::generate
