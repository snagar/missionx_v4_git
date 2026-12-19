#pragma once
// =====================================================================================
// ui/designer/inspector_parts.hpp
// Developer: Snagar.Dev
//
// Role:
//   The editors the inspector forms are built from: labels, optional texts, text blocks,
//   positions with capture buttons, areas, action lists, success rules and values.
//
// How every editor works:
//   It edits a COPY of the item (the form owns the copy for one frame) and returns true
//   when something was committed. The form then writes the copy back with one
//   document_cai::apply_cai(), so every commit is one undo step.
//
// Main types:
//   form_ctx - what the editors need to know: the mission (for id lists), the sim (for
//              the capture buttons), the unit system, and the leg being edited.
//
// Functions (all return true when committed):
//   ui_label_cai()           - the label column; the field follows on the same line.
//   ui_opt_text_cai()        - an optional text (empty = left out of the file).
//   ui_text_block_cai()      - a text typed here, or a file in text/ (one line is stored as
//                              one string, more lines as a list; a file never has an
//                              empty name: "default_file" is filled in).
//   ui_lat_lon_cai()         - lat / lon with ✈ (plane) and 👁 (camera) capture buttons.
//   ui_center_ref_cai()      - where something is: own target / point / leg target /
//                              task / trigger / plane, plus an optional offset.
//   ui_area_cai()            - circle or polygon, and the height bands.
//   ui_actions_cai()         - a list of actions (play message, start leg, ...).
//   ui_success_cai()         - a leg's success rule (all_of / any_of / not / task).
//   ui_value_cai()           - a variable's value (yes-no, whole number, number, text).
//   ui_id_combo_cai()        - choose one id from a list.
//   ui_subject_cai()         - plane or camera.
// =====================================================================================

#include <optional>
#include <string>
#include <vector>

#include "core/mission/types.hpp"
#include "core/settings/settings.hpp"
#include "core/sim/sim_interface.hpp"

namespace mx::ui
{

// form_ctx
// Role: what the inspector editors need (see the file comment).
struct form_ctx
{
  const mx::mission::mission&       mission;
  const mx::sim::sim_interface_cai& sim;
  mx::settings::unit_system         units{ mx::settings::unit_system::metric };
  std::string                       leg;   // the leg being edited ("" outside legs)
  class designer_session_cai*       session{ nullptr };   // build 40: "Pick on map" (nullptr = no button)
};

// The width of the label column and of a normal field, for the current text size.
float label_width_cai();
float field_width_cai();

// The label column. "help" (optional) adds a (?) marker after the label.
void ui_label_cai(const char* text, const char* help = nullptr);

// An optional text: empty = left out.
bool ui_opt_text_cai(const char* id, std::optional<std::string>& value, float width, const char* hint = nullptr);

// A required number (empty input keeps the old value).
bool ui_required_number_cai(const char* id, double& value, const char* unit_label, float width);

// A whole number in [low, high].
bool ui_int_cai(const char* id, int& value, int low, int high, float width);

// A text block (one text / lines / file).
bool ui_text_block_cai(const char* id, mx::mission::text_block& value, const std::string& default_file);

// An optional text block, with a check box "use".
bool ui_opt_text_block_cai(const char* id, const char* label, std::optional<mx::mission::text_block>& value, const std::string& default_file);

// lat / lon (+ the height above sea level when "elev_ft" is given) with capture buttons.
bool ui_lat_lon_cai(const char* id, double& lat, double& lon, std::optional<double>* elev_ft, const form_ctx& ctx);

// Where something is. "allow_own_target": the "own target" choice (empty center).
// "allow_plane": the "plane" choice (instances and markers only).
// "with_elevation": a point shows its "on the ground" / height above sea level (not for
// placed objects: they use ui_object_height_cai()).
bool ui_center_ref_cai(const char* id, mx::mission::center_ref& value, const form_ctx& ctx, bool allow_own_target, bool allow_plane,
                       bool with_elevation = true);

// The height of a placed object: relative to the ground (default) or above sea level (points).
bool ui_object_height_cai(const char* id, mx::mission::center_ref& at, std::optional<double>& above_ground_ft, const form_ctx& ctx);

// "10 nm (default)": the hint for an empty "show within".
std::string show_distance_hint_cai(double m, const char* source);

// "show within" (FIXES E1): typed in nm, kept in meters (show_distance_m). Empty = the
// inherited value, shown as the hint ("10 nm (default)", "5 nm (the object's)").
bool ui_show_distance_cai(const char* id, std::optional<double>& value_m, const std::string& inherited_hint);

// An optional center: empty = the own target.
bool ui_opt_center_ref_cai(const char* id, std::optional<mx::mission::center_ref>& value, const form_ctx& ctx, bool allow_plane,
                           bool with_elevation = true);

// An optional low..high band in feet (shown in the unit system).
bool ui_range_ft_cai(const char* id, const char* label, std::optional<mx::mission::value_range>& value, const form_ctx& ctx,
                     const char* help = nullptr);

// An area: circle or polygon, and the height bands.
// "allow_own_center": a circle may leave its center out (triggers: the active leg's
// target). A task's area may not (the leg's target comes from a task, FIXES D30).
// "on_ground": the subject must be on the ground: the height band row is hidden, unless a
// band is still set (an old file): then it shows so it can be removed (FIXES D59).
// on_ground: the task's / trigger's "on ground" choice, drawn in the area just above the
// height band (build 34); nullptr = no such row. The height band shows only for "In the air"
// (or when one is still set); choosing anything else clears it in the same edit.
bool ui_area_cai(const char* id, mx::mission::area& value, const form_ctx& ctx, bool allow_own_center, std::optional<bool>* on_ground = nullptr);

// A list of actions.
bool ui_actions_cai(const char* id, mx::mission::action_list& value, const form_ctx& ctx);

// A leg's success rule. Empty = every mandatory task.
bool ui_success_cai(const char* id, std::optional<mx::mission::success_expr>& value, const mx::mission::leg& leg);

// A variable's value.
bool ui_value_cai(const char* id, mx::mission::value& value);

// Choose one id. "allow_empty": an empty first choice "(none)".
bool ui_id_combo_cai(const char* id, std::string& value, const std::vector<std::string>& choices, bool allow_empty, float width);

// Plane (default) or camera.
bool ui_subject_cai(const char* id, std::optional<mx::mission::subject_type>& value);

// Id lists for the combos.
std::vector<std::string> leg_ids_of_cai(const mx::mission::mission& m);
std::vector<std::string> task_ids_of_cai(const mx::mission::mission& m, const std::string& leg_id);
std::vector<std::string> trigger_ids_of_cai(const mx::mission::mission& m);
std::vector<std::string> message_ids_of_cai(const mx::mission::mission& m);
std::vector<std::string> object_ids_of_cai(const mx::mission::mission& m);
std::vector<std::string> variable_ids_of_cai(const mx::mission::mission& m);

} // namespace mx::ui
