#pragma once
// =====================================================================================
// ui/common/fields.hpp
// Developer: Snagar.Dev
//
// Role:
//   Input fields that edit a value and say when the edit is finished ("committed"), so
//   the Designer keeps one undo step per edit, not one per key press.
//   Length fields show the value in the designer's unit system (metric / imperial) and
//   write it back in the file's own unit; the other unit is shown as a small hint.
//
// Functions:
//   convert_length_cai()     - converts between m, ft and nm.
//   shown_unit_cai()         - the unit a length is shown in, for a file unit and a system.
//   unit_name_cai()          - "m", "ft", "nm".
//   ui_length_field_cai()    - an optional length (empty field = not set).
//   ui_number_field_cai()    - an optional plain number (seconds, degrees, ...).
//   ui_text_field_cai()      - a text.
//   ui_icao_field_cai()      - an ICAO code (upper case, letters and digits).
//   ui_optional_bool_cai()   - a three-way choice for an optional bool
//                              (for example: Any / On ground / In the air).
//
// Rule:
//   Each function returns true once, when the edit is finished (Enter, Tab, or click
//   elsewhere), and only then writes the new value.
// =====================================================================================

#include <optional>
#include <string>

#include "core/settings/settings.hpp"

struct ImGuiInputTextCallbackData;

namespace mx::ui
{

// A unit of length.
enum class length_unit { m, ft, nm };

// Converts "v" from one unit to another.
double convert_length_cai(double v, length_unit from, length_unit to);

// The unit a length is shown in. Nautical miles stay nautical miles; meters and feet
// follow the unit system.
length_unit shown_unit_cai(length_unit file_unit, mx::settings::unit_system system);

// "m", "ft", "nm".
const char* unit_name_cai(length_unit u);

// "hint" (all fields): grey text shown while the field is empty (what empty means).

// An optional length. "id" must be unique in the window. Returns true when committed.
bool ui_length_field_cai(const char* id, std::optional<double>& value, length_unit file_unit,
                         mx::settings::unit_system system, float width, const char* hint = nullptr);

// A required length (the field cannot be emptied). Returns true when committed.
bool ui_length_field_cai(const char* id, double& value, length_unit file_unit,
                         mx::settings::unit_system system, float width, const char* hint = nullptr);

// An optional plain number with a unit label after it ("sec", "deg"). Returns true when committed.
bool ui_number_field_cai(const char* id, std::optional<double>& value, const char* unit_label, float width,
                         const char* hint = nullptr);

// A latitude or longitude, shown and stored with 6 decimals. Returns true when committed.
bool ui_coordinate_field_cai(const char* id, double& value, float width);

// A text. Returns true when committed.
bool ui_text_field_cai(const char* id, std::string& value, float width, const char* hint = nullptr);

// build 49: an id (lowercase letters, digits and _): upper-case letters become lower case
// and a space becomes "_" as typed; other characters are not taken. Returns true when committed.
bool ui_id_text_field_cai(const char* id, std::string& value, float width, const char* hint = nullptr);
// The same rule for a plain ImGui::InputText (flags: ImGuiInputTextFlags_CallbackCharFilter).
int id_char_filter_cai(ImGuiInputTextCallbackData* data);
// The ICAO rule (upper case letters and digits) for a plain ImGui::InputText.
int icao_char_filter_cai(ImGuiInputTextCallbackData* data);

// An optional ICAO code: letters become upper case as typed; other characters are not
// taken (FIXES D61). Empty = left out. Returns true when committed and changed.
bool ui_icao_field_cai(const char* id, std::optional<std::string>& value, float width, const char* hint = nullptr);

// A three-way choice: empty / true / false, with a label for each. Returns true when changed.
bool ui_optional_bool_cai(const char* id, std::optional<bool>& value, const char* when_empty,
                          const char* when_true, const char* when_false, float width);

} // namespace mx::ui
