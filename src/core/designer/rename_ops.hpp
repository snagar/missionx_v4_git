#pragma once
// =====================================================================================
// core/designer/rename_ops.hpp
// Developer: Snagar.Dev
//
// Role:
//   Renames an id and every reference to it, so a rename in the inspector never leaves
//   a broken link (CODING_STANDARD 11.3: references are ids, never JSON paths).
//
// What each rename updates:
//   leg      - the leg, leg_target refs, {leg,task} refs, start_leg / reveal_leg actions,
//              triggers' active_in_legs
//   task     - the task, {leg,task} refs to it, depends_on in its leg, its leg's success rule,
//              its leg's target task
//   trigger  - the trigger, {trigger} refs
//   message  - the message, play_message actions
//   object   - the object, markers' and instances' "object"
//   instance - the instance only (nothing refers to instances)
//   variable - the variable, set_variable actions
//
// Functions:
//   is_valid_id_cai()  - lowercase letters, digits and _ (the schema's "id").
//   rename_*_cai()     - false when the old id is missing, the new id is not valid or is
//                        already used (nothing changes then).
//   for_each_center_ref_cai() / for_each_action_cai() - visit every place of that kind.
// =====================================================================================

#include <functional>
#include <string>

#include "core/mission/types.hpp"

namespace mx::designer::ops
{

// Lowercase letters, digits and _ only, not empty.
bool is_valid_id_cai(const std::string& id);

// Every center_ref in the mission (areas, markers, instances), wherever it is.
void for_each_center_ref_cai(mx::mission::mission& m, const std::function<void(mx::mission::center_ref&)>& lmbda_visit);

// Every action in the mission (legs, triggers, messages).
void for_each_action_cai(mx::mission::mission& m, const std::function<void(mx::mission::action&)>& lmbda_visit);

bool rename_leg_cai(mx::mission::mission& m, const std::string& old_id, const std::string& new_id);
bool rename_task_cai(mx::mission::mission& m, const std::string& leg_id, const std::string& old_id, const std::string& new_id);
bool rename_trigger_cai(mx::mission::mission& m, const std::string& old_id, const std::string& new_id);
bool rename_message_cai(mx::mission::mission& m, const std::string& old_id, const std::string& new_id);
bool rename_object_cai(mx::mission::mission& m, const std::string& old_id, const std::string& new_id);
// "leg_id" empty = a mission-level instance.
bool rename_instance_cai(mx::mission::mission& m, const std::string& leg_id, const std::string& old_id, const std::string& new_id);
bool rename_variable_cai(mx::mission::mission& m, const std::string& old_id, const std::string& new_id);

} // namespace mx::designer::ops
