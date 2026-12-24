#pragma once
// =====================================================================================
// core/designer/edit_ops.hpp
// Developer: Snagar.Dev
//
// Role:
//   The Designer's edits as plain functions on a mission: add, delete and move legs,
//   tasks, markers, instances, triggers, messages and 3D objects. No UI here, so each
//   edit is tested on its own. The windows call them inside document_cai::apply_cai(),
//   which keeps the undo step and checks the mission again.
//
// Rules:
//   - New items get a unique id from unique_id_cai() ("leg_2", "task_3", ...).
//   - New items are valid when they are created where possible (a new leg has a target
//     and one landing task), so the mission does not fill with errors while editing.
//   - Deleting an item does not fix the links to it: the checks show them as errors,
//     and undo brings the item back.
//
// Functions:
//   unique_id_cai()              - "prefix_N", not used yet in "used".
//   ids_in_mission_cai()         - every id of one kind (legs, tasks of a leg, ...).
//   add_leg_cai(), delete_leg_cai(), move_leg_cai()
//   add_task_cai(), delete_task_cai(), move_task_cai()
//   add_marker_cai(), delete_marker_cai()
//   add_instance_cai(), delete_instance_cai()
//   add_trigger_cai(), delete_trigger_cai(), move_trigger_cai()
//   add_message_cai(), delete_message_cai()
//   add_object_cai(), delete_object_cai()
//   matches_filter_cai()         - the outline's search (case-insensitive, ASCII).
//   convert_leg_to_start_cai(), set_start_from_plane_cai() - build 48
// =====================================================================================

#include <set>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/designer/item_ref.hpp"
#include "core/mission/types.hpp"
#include "core/sim/sim_interface.hpp"

namespace mx::designer::ops
{

// The kind of a new task.
enum class new_task_kind { location, land_hover };

// "prefix_N" with the smallest N >= 1 that is not in "used".
std::string unique_id_cai(const std::string& prefix, const std::set<std::string>& used);

// The ids of the legs.
std::set<std::string> leg_ids_cai(const mx::mission::mission& m);

// Adds a leg at the end, with its target at the plane and one landing task. Returns its id.
std::string add_leg_cai(mx::mission::mission& m, const mx::sim::plane_state& plane);

// Deletes a leg. False when there is no such leg.
bool delete_leg_cai(mx::mission::mission& m, const std::string& leg_id);

// Moves a leg one place up (-1) or down (+1). False when it cannot move.
bool move_leg_cai(mx::mission::mission& m, const std::string& leg_id, int direction);

// Adds a task to a leg (a 40 m circle at the leg target, or a land_hover with defaults).
// Returns its id, or "" when there is no such leg.
// The new task is at the plane; a leg without a target gets it as its target.
std::string add_task_cai(mx::mission::mission& m, const std::string& leg_id, new_task_kind kind, const mx::sim::plane_state& plane);

// Deletes a task. False when there is no such task.
bool delete_task_cai(mx::mission::mission& m, const std::string& leg_id, const std::string& task_id);

// Moves a task one place up (-1) or down (+1) inside its leg.
bool move_task_cai(mx::mission::mission& m, const std::string& leg_id, const std::string& task_id, int direction);

// build 46: copies placed right after the original, with a new id ("land" -> "land_2").
// The copy of a leg keeps its tasks, markers and instances; references to its own leg point
// to the copy. Returns the new id ("" = not found). A marker copy returns its index as text.
std::string duplicate_leg_cai(mx::mission::mission& m, const std::string& leg_id);
std::string duplicate_task_cai(mx::mission::mission& m, const std::string& leg_id, const std::string& task_id);
std::string duplicate_marker_cai(mx::mission::mission& m, const std::string& leg_id, std::size_t index);

// Adds a marker at the leg target. "object_id" may be empty (the checks then ask for one).
bool add_marker_cai(mx::mission::mission& m, const std::string& leg_id, const std::string& object_id);

// Deletes the marker at "index" in a leg.
// Why the leg cannot get a marker at its target ("" = it can): it needs a target task that
// is a location task, no marker at its target yet, and a 3D object (FIXES D40: never twice).
std::string target_marker_problem_cai(const mx::mission::mission& m, const std::string& leg_id);

// Adds one marker at the leg's target (object "marker", else the first object). False when
// target_marker_problem_cai() gives a reason.
bool add_target_marker_cai(mx::mission::mission& m, const std::string& leg_id);
// The "marker" object id; adds { "id": "marker", "file": "../random/obj/land_hover01.obj" } when the
// mission has none (build 32).
std::string ensure_marker_object_cai(mx::mission::mission& m);

// A marker at a location task (build 36): the leg's marker can be added there, moved
// there (the leg's first single marker: only its place changes, its object and height stay),
// or it is there already.
enum class task_marker_state { not_location, can_add, can_move, already_here };
task_marker_state task_marker_state_cai(const mx::mission::mission& m, const std::string& leg_id, const std::string& task_id);
bool              place_task_marker_cai(mx::mission::mission& m, const std::string& leg_id, const std::string& task_id);

bool delete_marker_cai(mx::mission::mission& m, const std::string& leg_id, std::size_t index);

// build 40 (the map's airport panel): moves the leg's target task to lat / lon. Only the
// position changes (a circle's centre, a polygon is shifted, a land / hover task's "at");
// radius, heights and the rest stay. icao / name fill the target's icao and, when it has
// none, its name. "" = done, else why not.
// build 41: the airport targets. A polygon ("land at the airport": the boundary or the
// runways) or a circle ("park at a ramp"), on the ground. The target task keeps its kind:
//   location task  - its area becomes the polygon / circle, "on the ground" is set;
//   land / hover   - "at" goes to the centre, the landing radius covers the area.
// Heights, hold time and the rest stay. "" = done, else why not.
struct target_area
{
  std::vector<std::pair<double, double>> polygon;      // lat, lon; used when it has 3 points or more
  double                                 center_lat{ 0.0 };
  double                                 center_lon{ 0.0 };
  double                                 radius_m{ 30.0 };   // the circle (no polygon)
};
std::string set_leg_target_area_cai(mx::mission::mission& m, const std::string& leg_id, const target_area& area, const std::string& icao = {},
                                    const std::string& name = {});
// build 77: adds a location task to a leg: inside the area, on the ground ("land here") or at any
// height ("reach this point"). Its id starts with "prefix". The leg's target does not change
// (unless the leg had no task). "" = no such leg.
std::string add_area_task_cai(mx::mission::mission& m, const std::string& leg_id, const target_area& area, bool on_ground,
                              const std::string& prefix);

// build 42: where an item is, for "show it on the map": the start, a task, a marker, an
// instance, a trigger. Follows "target", a task, a leg target or a trigger to a fixed point;
// offsets are left out. std::nullopt = no fixed position (for example "at the plane").
std::optional<std::pair<double, double>> item_position_cai(const mx::mission::mission& m, const item_ref& item);

// build 48: the fixed positions for "zoom to the flight plan": leg_id "" = the start and every
// leg; else that leg only. A leg gives its target, tasks, markers and instances (each once
// it has a fixed position; see item_position_cai()).
std::vector<std::pair<double, double>> flight_plan_points_cai(const mx::mission::mission& m, const std::string& leg_id = {});

// build 43: "use this ramp" for the node selected in the outline. Moves only the position:
//   start     - lat, lon, heading (on the ground; icao / name when given)
//   task      - a circle's centre / a land-hover "at" (fixed point), a polygon is shifted;
//               radius, heights, hold and the rest stay
//   marker    - "at" (single) or the ring's centre
//   instance  - "at", and its heading when heading_deg is given
//   trigger   - its area's centre (circle) or the polygon shifted
//   leg       - its target task parks at the point (set_leg_target_area_cai, park radius)
// Any other kind: nothing ("" = done, else why not).
std::string move_item_to_cai(mx::mission::mission& m, const item_ref& item, double lat, double lon, std::optional<double> heading_deg = std::nullopt,
                             const std::string& icao = {}, const std::string& name = {});

// build 47: the leg's target task becomes a waypoint: airborne (on_ground off) and not mandatory
// (the leg ends at once unless something else waits). False when the leg has no target task.
bool make_waypoint_target_cai(mx::mission::mission& m, const std::string& leg_id);

// build 48: "Add waypoint": a task in the leg, not mandatory, a circle at any height
// ("waypoint_N"). The leg's target does not change. Returns the task id ("" = no such leg).
std::string add_waypoint_task_cai(mx::mission::mission& m, const std::string& leg_id, double lat, double lon, double radius_m);

// build 48: "Convert to start": the start takes the leg target's position (on the ground),
// and the target's ICAO and name (left out when the target has none); heading and cold and
// dark stay. Then the leg is deleted (links to it become errors; undo brings it back).
// "" = done, else why not (no such leg, or its target has no fixed position).
std::string convert_leg_to_start_cai(mx::mission::mission& m, const std::string& leg_id);

// build 48: the start takes the plane's position, height and heading. ICAO and name stay when
// the plane is within k_start_same_airport_m of the old start, else they are left out.
inline constexpr double k_start_same_airport_m = 3000.0;
void set_start_from_plane_cai(mx::mission::mission& m, const mx::sim::plane_state& plane);

// build 43: nothing selected: a new leg whose target parks at the point. Returns the leg id.
std::string add_leg_at_cai(mx::mission::mission& m, double lat, double lon, const std::string& icao = {}, const std::string& name = {},
                           double park_radius_m = 30.0);

std::string set_leg_target_position_cai(mx::mission::mission& m, const std::string& leg_id, double lat, double lon,
                                        const std::string& icao = {}, const std::string& name = {});

// Adds an instance. In a leg ("leg_id" set) it stands at the leg target; at the mission
// level ("leg_id" empty) at the plane. Returns its id.
std::string add_instance_cai(mx::mission::mission& m, const std::string& leg_id, const std::string& object_id,
                             const mx::sim::plane_state& plane);

// Deletes an instance (mission level when "leg_id" is empty).
bool delete_instance_cai(mx::mission::mission& m, const std::string& leg_id, const std::string& instance_id);

// Adds a trigger: a 50 m circle around the plane, with no actions yet. Returns its id.
std::string add_trigger_cai(mx::mission::mission& m, const mx::sim::plane_state& plane);

// Deletes a trigger.
bool delete_trigger_cai(mx::mission::mission& m, const std::string& trigger_id);

// Moves a trigger one place up (-1) or down (+1).
bool move_trigger_cai(mx::mission::mission& m, const std::string& trigger_id, int direction);

// Adds a message with a short text. Returns its id.
std::string add_message_cai(mx::mission::mission& m);

// Deletes a message.
bool delete_message_cai(mx::mission::mission& m, const std::string& message_id);

// Adds a 3D object entry with a placeholder file name. Returns its id.
std::string add_object_cai(mx::mission::mission& m);

// Deletes a 3D object entry.
bool delete_object_cai(mx::mission::mission& m, const std::string& object_id);

// True when "text" contains "filter" (case-insensitive for ASCII letters). An empty filter
// matches everything.
bool matches_filter_cai(const std::string& text, const std::string& filter);

} // namespace mx::designer::ops
