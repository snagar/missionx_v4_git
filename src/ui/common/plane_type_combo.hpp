#pragma once
// =====================================================================================
// ui/common/plane_type_combo.hpp
// Developer: Snagar.Dev
//
// Role:
//   build 42: one dropdown for a Mission-X plane type (Mission info, Settings > "Force
//   plane type"). The values are the plane_category words ("props", "jets", ...); v3's
//   "ga_floats" and "heavy" are read too. Any other text in a field is shown as unknown and
//   kept until another value is picked.
// =====================================================================================

#include <array>
#include <string>

#include <imgui.h>

namespace mx::ui
{

struct plane_type_item
{
  const char* value;
  const char* label;
};

inline constexpr std::array<plane_type_item, 7> k_plane_type_items = { {
  { "helos", "Helicopter" },
  { "props", "Props (GA)" },
  { "prop_floats", "Props on floats" },
  { "turboprops", "Turboprops" },
  { "jets", "Jets (business)" },
  { "airliner", "Airliner" },
  { "heavy_airliner", "Heavy airliner" },
} };

// The label of a value ("" = empty_label, unknown text = "<text> (unknown)").
inline std::string plane_type_label_cai(const std::string& value, const char* empty_label)
{
  if (value.empty())
    return empty_label;
  const std::string v = value == "ga_floats" ? "prop_floats" : (value == "heavy" ? "heavy_airliner" : value);
  for (const auto& it : k_plane_type_items)
    if (v == it.value)
      return it.label;
  return value + " (unknown)";
}

// True when the value changed. empty_label: the first item, which clears the value.
inline bool ui_plane_type_combo_cai(const char* id, std::string& value, const char* empty_label, float width)
{
  bool changed = false;
  ImGui::SetNextItemWidth(width);
  if (ImGui::BeginCombo(id, plane_type_label_cai(value, empty_label).c_str()))
  {
    if (ImGui::Selectable(empty_label, value.empty()))
    {
      changed = !value.empty();
      value.clear();
    }
    for (const auto& it : k_plane_type_items)
      if (ImGui::Selectable(it.label, value == it.value) && value != it.value)
      {
        value   = it.value;
        changed = true;
      }
    ImGui::EndCombo();
  }
  return changed;
}

} // namespace mx::ui
