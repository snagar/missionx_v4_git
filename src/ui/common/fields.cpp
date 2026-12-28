// =====================================================================================
// ui/common/fields.cpp
// Developer: Snagar.Dev
//
// Role:
//   Committed input fields and length units (see fields.hpp).
//
// How an edit is kept until it is finished:
//   While a field is active, its text lives in a buffer keyed by the field's ImGui id.
//   When the field is not active, the buffer is filled from the value again, so undo /
//   redo and changes from other places always show.
// =====================================================================================

#include "ui/common/fields.hpp"

#include "core/mission/types.hpp"
#include "core/util/number_parse.hpp"

#include <cmath>
#include <map>

#include <fmt/format.h>
#include <imgui.h>
#include <imgui_internal.h>   // GetActiveID: refresh a field only while it is not being edited
#include <misc/cpp/imgui_stdlib.h>

#include "ui/common/theme.hpp"

namespace mx::ui
{
namespace
{

constexpr double k_m_per_ft = 0.3048;
constexpr double k_m_per_nm = 1852.0;

// The edit buffers of the active fields (one per field id).
std::map<ImGuiID, std::string>& buffers_cai()
{
  static std::map<ImGuiID, std::string> buffers;
  return buffers;
}

// A number as short text: "40", "2686.5", "0.25".
std::string number_text_cai(double v)
{
  if (std::fabs(v - std::round(v)) < 1e-9)
    return fmt::format("{}", static_cast<long long>(std::llround(v)));
  std::string t = fmt::format("{:.6f}", v);   // up to 6 decimals, trailing zeros dropped
  while (!t.empty() && t.back() == '0')
    t.pop_back();
  if (!t.empty() && t.back() == '.')
    t.pop_back();
  return t;
}

// Reads a number from text. Empty or not a number gives nullopt.
std::optional<double> parse_number_cai(const std::string& text)
{
  std::string t;
  for (char c : text)
    if (c != ' ')
      t += (c == ',' ? '.' : c);   // accept a decimal comma too
  if (t.empty())
    return std::nullopt;
  // 102 fix9: our own parser (Apple's C++ library has no std::from_chars for double)
  double      v     = 0.0;
  const char* p     = t.data();
  const char* end   = t.data() + t.size();
  if (!mx::util::parse_double_cai(p, end, v) || p != end)
    return std::nullopt;
  return v;
}

// Draws a text input whose buffer is refreshed from "shown" while it is not active.
// Returns true when the edit is finished, with the edited text in "out".
bool committed_input_cai(const char* id, const std::string& shown, float width, std::string& out, const char* hint = nullptr,
                         ImGuiInputTextFlags flags = 0, ImGuiInputTextCallback lmbda_filter = nullptr)
{
  const ImGuiID key = ImGui::GetID(id);
  auto&         buf = buffers_cai()[key];
  if (ImGui::GetActiveID() != key)
    buf = shown;

  ImGui::SetNextItemWidth(width);
  if (hint != nullptr && *hint != '\0')
  {
    // empty = left out; the hint is a light grey so it never looks like a value (FIXES D54)
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, theme::k_hint_text);
    ImGui::InputTextWithHint(id, hint, &buf, flags, lmbda_filter);
    ImGui::PopStyleColor();
  }
  else
    ImGui::InputText(id, &buf, flags, lmbda_filter);
  if (ImGui::IsItemDeactivatedAfterEdit())
  {
    out = buf;
    return true;
  }
  return false;
}

// The small hint after a length: the value in the other unit ("= 2686 ft").
void length_hint_cai(double file_value, length_unit file_unit, length_unit shown)
{
  if (file_unit == length_unit::nm || shown == length_unit::nm)
    return;
  const length_unit other = shown == length_unit::m ? length_unit::ft : length_unit::m;
  ImGui::SameLine();
  ImGui::TextColored(theme::k_text_dim, "= %s %s", number_text_cai(convert_length_cai(file_value, file_unit, other)).c_str(),
                     unit_name_cai(other));
}

} // namespace

// A latitude or longitude: always 6 decimals (about 0.1 m), FIXES D29.
bool ui_coordinate_field_cai(const char* id, double& value, float width)
{
  ImGui::PushID(id);
  std::string edited;
  const bool  done = committed_input_cai("##v", fmt::format("{:.6f}", value), width, edited);
  ImGui::PopID();
  if (!done)
    return false;
  const auto parsed = parse_number_cai(edited);
  if (!parsed)
    return false;
  value = std::round(*parsed * 1e6) / 1e6;
  return true;
}



// Converts "v" from one unit to another.
double convert_length_cai(double v, length_unit from, length_unit to)
{
  if (from == to)
    return v;
  const double meters = from == length_unit::m ? v : from == length_unit::ft ? v * k_m_per_ft : v * k_m_per_nm;
  return to == length_unit::m ? meters : to == length_unit::ft ? meters / k_m_per_ft : meters / k_m_per_nm;
}

// The unit a length is shown in.
length_unit shown_unit_cai(length_unit file_unit, mx::settings::unit_system system)
{
  if (file_unit == length_unit::nm)
    return length_unit::nm;
  return system == mx::settings::unit_system::imperial ? length_unit::ft : length_unit::m;
}

// "m", "ft", "nm".
const char* unit_name_cai(length_unit u)
{
  switch (u)
  {
    case length_unit::m:  return "m";
    case length_unit::ft: return "ft";
    case length_unit::nm: return "nm";
  }
  return "";
}

// An optional length. See fields.hpp.
bool ui_length_field_cai(const char* id, std::optional<double>& value, length_unit file_unit,
                         mx::settings::unit_system system, float width, const char* hint)
{
  // step 1: show it in the designer's unit
  const length_unit shown = shown_unit_cai(file_unit, system);
  // a converted value is rounded to 1 decimal ("164 ft", not "164.041995 ft"); the file keeps what was typed
  std::string text;
  if (value)
  {
    double v = convert_length_cai(*value, file_unit, shown);
    if (shown != file_unit)
      v = std::round(v * 10.0) / 10.0;
    text = number_text_cai(v);
  }

  ImGui::PushID(id);
  std::string edited;
  const bool  done = committed_input_cai("##v", text, width, edited, hint);
  ImGui::SameLine();
  ImGui::TextUnformatted(unit_name_cai(shown));
  if (value)
    length_hint_cai(*value, file_unit, shown);
  ImGui::PopID();

  // step 2: write it back in the file's unit (empty = not set)
  if (!done)
    return false;
  const auto parsed = parse_number_cai(edited);
  if (!parsed && !edited.empty())
    return false;   // not a number: keep the old value
  value = parsed ? std::optional<double>(convert_length_cai(*parsed, shown, file_unit)) : std::nullopt;
  return true;
}

// A required length. See fields.hpp.
bool ui_length_field_cai(const char* id, double& value, length_unit file_unit, mx::settings::unit_system system, float width, const char* hint)
{
  std::optional<double> v = value;
  if (!ui_length_field_cai(id, v, file_unit, system, width, hint) || !v)
    return false;
  value = *v;
  return true;
}

// An optional plain number. See fields.hpp.
bool ui_number_field_cai(const char* id, std::optional<double>& value, const char* unit_label, float width, const char* hint)
{
  ImGui::PushID(id);
  std::string edited;
  const bool  done = committed_input_cai("##v", value ? number_text_cai(*value) : std::string{}, width, edited, hint);
  if (unit_label != nullptr && unit_label[0] != '\0')
  {
    ImGui::SameLine();
    ImGui::TextUnformatted(unit_label);
  }
  ImGui::PopID();

  if (!done)
    return false;
  const auto parsed = parse_number_cai(edited);
  if (!parsed && !edited.empty())
    return false;
  value = parsed;
  return true;
}

// A text. See fields.hpp.
bool ui_text_field_cai(const char* id, std::string& value, float width, const char* hint)
{
  std::string edited;
  if (!committed_input_cai(id, value, width, edited, hint) || edited == value)
    return false;
  value = edited;
  return true;
}

// build 49: the character rules, used by the fields and by plain InputText calls. See fields.hpp.
int icao_char_filter_cai(ImGuiInputTextCallbackData* data)
{
  const ImWchar c = data->EventChar;
  if (c >= 'a' && c <= 'z')
  {
    data->EventChar = static_cast<ImWchar>(c - 'a' + 'A');
    return 0;
  }
  return ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) ? 0 : 1;   // 1 = drop the character
}

int id_char_filter_cai(ImGuiInputTextCallbackData* data)
{
  const ImWchar c = data->EventChar;
  if (c >= 'A' && c <= 'Z')
  {
    data->EventChar = static_cast<ImWchar>(c - 'A' + 'a');
    return 0;
  }
  if (c == ' ' || c == '-')
  {
    data->EventChar = static_cast<ImWchar>('_');
    return 0;
  }
  return ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_') ? 0 : 1;
}

// build 49: an id field. See fields.hpp.
bool ui_id_text_field_cai(const char* id, std::string& value, float width, const char* hint)
{
  std::string edited;
  if (!committed_input_cai(id, value, width, edited, hint, ImGuiInputTextFlags_CallbackCharFilter, id_char_filter_cai))
    return false;
  // pasted text skips the filter: the same rule here
  std::string clean;
  for (char ch : edited)
  {
    if (ch >= 'A' && ch <= 'Z')
      ch = static_cast<char>(ch - 'A' + 'a');
    else if (ch == ' ' || ch == '-')
      ch = '_';
    if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_')
      clean.push_back(ch);
  }
  if (clean == value)
    return false;
  value = clean;
  return true;
}

// An ICAO code: upper case, letters and digits only (FIXES D61). See fields.hpp.
bool ui_icao_field_cai(const char* id, std::optional<std::string>& value, float width, const char* hint)
{
  std::string edited;
  if (!committed_input_cai(id, value.value_or(""), width, edited, hint, ImGuiInputTextFlags_CallbackCharFilter, icao_char_filter_cai))
    return false;
  edited = mx::mission::icao_upper_cai(edited);   // pasted text too
  if (edited == value.value_or(""))
    return false;
  value = edited.empty() ? std::nullopt : std::optional<std::string>(edited);
  return true;
}

// A three-way choice for an optional bool. See fields.hpp.
bool ui_optional_bool_cai(const char* id, std::optional<bool>& value, const char* when_empty,
                          const char* when_true, const char* when_false, float width)
{
  const char* labels[] = { when_empty, when_true, when_false };
  int         current  = !value ? 0 : (*value ? 1 : 2);

  ImGui::SetNextItemWidth(width);
  if (!ImGui::Combo(id, &current, labels, 3))
    return false;
  value = current == 0 ? std::nullopt : std::optional<bool>(current == 1);
  return true;
}

} // namespace mx::ui
