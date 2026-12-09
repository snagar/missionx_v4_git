#pragma once
// =====================================================================================
// core/designer/item_ref.hpp
// Developer: Snagar.Dev
//
// Role:
//   A stable reference to one item of a mission (a leg, a task, a message, ...), used
//   for the Designer's selection and to link errors to items. It uses ids, not list
//   positions, so it still points at the same item after items are reordered.
//   Markers have no id, so they use their position in the leg's marker list.
//
// Functions:
//   item_for_path_cai()  - the item a JSON path (from the error list) belongs to.
//   item_exists_cai()    - true when the item is still in the mission.
//   item_severity_cai()  - the worst result (error / warning / none) for an item,
//                          optionally including its children (a leg and its tasks).
//   item_results_cai()   - the results that belong to an item.
//
// Flow:
//   error list click -> item_for_path_cai() -> selection
//   outline row      -> item_severity_cai() -> status icon
// =====================================================================================

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "core/mission/io/report.hpp"
#include "core/mission/types.hpp"

namespace mx::designer
{

// The kind of item.
enum class item_kind
{
  none,
  mission_info,
  start,
  briefer,
  variables,
  scoring,
  gps,
  leg,
  task,
  marker,
  instance,
  trigger,
  message,
  object,
  end_mission
};

// item_ref
// Role: one item of a mission (see the file comment).
//   leg   - the owning leg id (tasks, markers, leg instances); the leg's own id for a leg.
//   id    - the item's id (task, instance, trigger, message, object).
//   index - the marker's position in its leg (markers only).
struct item_ref
{
  item_kind   kind{ item_kind::none };
  std::string leg;
  std::string id;
  std::size_t index{ 0 };

  // True when both refer to the same item.
  bool operator==(const item_ref& other) const
  {
    return kind == other.kind && leg == other.leg && id == other.id && index == other.index;
  }
};

// The item a JSON path belongs to, for example "/flight_plan/legs/0/tasks/1/area"
// -> the task. Unknown paths give item_kind::none.
item_ref item_for_path_cai(const mx::mission::mission& m, const std::string& json_path);

// True when the item is still in the mission (none is always true).
bool item_exists_cai(const mx::mission::mission& m, const item_ref& item);

// The worst severity of the results that belong to the item. With include_children,
// a leg also counts its tasks, markers and instances. Empty when there is none.
std::optional<mx::mission::io::severity> item_severity_cai(const mx::mission::mission& m,
                                                           const mx::mission::io::load_report& report,
                                                           const item_ref& item,
                                                           bool include_children);

// The results that belong to the item (not its children).
std::vector<mx::mission::io::check_result> item_results_cai(const mx::mission::mission& m,
                                                            const mx::mission::io::load_report& report,
                                                            const item_ref& item);

} // namespace mx::designer
