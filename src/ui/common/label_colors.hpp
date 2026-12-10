#pragma once
// =====================================================================================
// ui/common/label_colors.hpp
// Developer: Snagar.Dev
//
// Role:
//   The 20 colours a message label can have. The Designer shows them as swatches (no
//   colour codes to type); the file stores the name ("label_color": "orange"); the
//   Mission window draws the label in it. "#rrggbb" in a file still works.
//
// Functions:
//   k_label_colors          - the names and colours, in the swatch order.
//   label_color_cai()       - a name or "#rrggbb" -> colour (unknown: the button blue).
//   label_text_color_cai()  - readable text on that colour (dark on yellow / white).
//   ui_label_color_cai()    - the swatch button + popup; true when a colour was picked.
// =====================================================================================

#include <cstdio>
#include <optional>
#include <string>

#include <imgui.h>

#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"

namespace mx::ui
{

struct named_color
{
  const char* name;
  ImVec4      color;
};

inline const named_color k_label_colors[] = {
  { "red", { 0.80f, 0.15f, 0.15f, 1 } },     { "crimson", { 0.60f, 0.08f, 0.20f, 1 } },  { "orange", { 0.93f, 0.47f, 0.08f, 1 } },
  { "amber", { 0.95f, 0.65f, 0.05f, 1 } },   { "yellow", { 0.95f, 0.82f, 0.10f, 1 } },   { "olive", { 0.50f, 0.52f, 0.12f, 1 } },
  { "lime", { 0.50f, 0.78f, 0.18f, 1 } },    { "green", { 0.15f, 0.60f, 0.25f, 1 } },    { "teal", { 0.08f, 0.55f, 0.52f, 1 } },
  { "cyan", { 0.10f, 0.70f, 0.80f, 1 } },    { "sky", { 0.35f, 0.65f, 0.93f, 1 } },      { "blue", { 0.17f, 0.42f, 0.82f, 1 } },
  { "navy", { 0.10f, 0.18f, 0.48f, 1 } },    { "indigo", { 0.33f, 0.22f, 0.70f, 1 } },   { "purple", { 0.55f, 0.25f, 0.70f, 1 } },
  { "pink", { 0.90f, 0.40f, 0.65f, 1 } },    { "brown", { 0.50f, 0.30f, 0.15f, 1 } },    { "grey", { 0.45f, 0.47f, 0.52f, 1 } },
  { "black", { 0.08f, 0.08f, 0.10f, 1 } },   { "white", { 0.97f, 0.97f, 0.97f, 1 } },
};

// A name or "#rrggbb" -> colour; unknown -> the button blue.
inline ImVec4 label_color_cai(const std::string& text)
{
  if (text.size() == 7 && text[0] == '#')
  {
    unsigned r = 0, g = 0, b = 0;
    if (std::sscanf(text.c_str() + 1, "%02x%02x%02x", &r, &g, &b) == 3)
      return ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, 1.0f);
  }
  for (const auto& c : k_label_colors)
    if (text == c.name)
      return c.color;
  if (text == "gray")
    return ImVec4(0.45f, 0.47f, 0.52f, 1.0f);
  return theme::k_button;
}

// Dark text on light colours (yellow, white...), white text on the others.
inline ImVec4 label_text_color_cai(const ImVec4& bg)
{
  const float luminance = 0.299f * bg.x + 0.587f * bg.y + 0.114f * bg.z;
  return luminance > 0.6f ? theme::k_text_on_warn : theme::k_text_on_color;
}

// The swatch button; a click opens 20 swatches (and "none"). True when "value" changed.
inline bool ui_label_color_cai(const char* id, std::optional<std::string>& value)
{
  bool changed = false;
  ImGui::PushID(id);
  const float side  = ImGui::GetFrameHeight();
  const auto  shown = value ? label_color_cai(*value) : ImVec4(0, 0, 0, 0);
  if (ImGui::ColorButton("##current", shown, ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoAlpha, ImVec2(side * 1.6f, side)))
    ImGui::OpenPopup("##swatches");
  ImGui::SameLine();
  ImGui::TextUnformatted(value ? value->c_str() : "(none: the default blue)");
  if (ImGui::BeginPopup("##swatches"))
  {
    for (int i = 0; i < static_cast<int>(sizeof(k_label_colors) / sizeof(k_label_colors[0])); ++i)
    {
      const auto& c = k_label_colors[i];
      if (i % 5 != 0)
        ImGui::SameLine();
      if (ImGui::ColorButton(c.name, c.color, ImGuiColorEditFlags_NoAlpha, ImVec2(side * 1.4f, side * 1.4f)))
      {
        value   = std::string(c.name);
        changed = true;
        ImGui::CloseCurrentPopup();
      }
    }
    if (ui_button_cai("None (default)"))
    {
      value.reset();
      changed = true;
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }
  ImGui::PopID();
  return changed;
}

} // namespace mx::ui
