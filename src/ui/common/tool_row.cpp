// =====================================================================================
// src/ui/common/tool_row.cpp
// Developer: Snagar.Dev
//
// Role: 114 fix1 / fix2: see tool_row.hpp.
// =====================================================================================

#include "ui/common/tool_row.hpp"

#include <algorithm>

#include <IconsFontAwesome5.h>
#include <fmt/format.h>
#include <imgui.h>

#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"

namespace mx::ui
{

namespace
{
constexpr const char* k_more_popup     = "##tool_row_more";
constexpr float       k_menu_min_em    = 13.0f;   // the "..." menu's least width
constexpr float       k_divider_line_w = 2.0f;    // ui_toolbar_separator_cai's line
} // namespace

float tool_row_cai::text_button_width_cai(const char* text)
{
  return ImGui::CalcTextSize(text, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2.0f;
}

float tool_row_cai::icon_button_width_cai(const char* icon)
{
  return ui_icon_button_width_cai(icon);
}

bool tool_row_cai::menu_item_cai(const char* icon, const std::string& name, bool lit, bool enabled, bool keep_open)
{
  ImGuiSelectableFlags flags = ImGuiSelectableFlags_None;
  if (!enabled)
    flags |= ImGuiSelectableFlags_Disabled;
  if (keep_open)
    flags |= ImGuiSelectableFlags_NoAutoClosePopups;
  const std::string text = fmt::format("{}  {}##menu_item", icon, name);
  return ImGui::Selectable(text.c_str(), lit, flags);
}

void tool_row_cai::draw_cai(float avail)
{
  const auto& style = ImGui::GetStyle();
  if (avail <= 0.0f)
    avail = ImGui::GetContentRegionAvail().x;
  const float divider_w = k_divider_line_w + style.ItemSpacing.x * 2.0f;   // the Dummy and its SameLine
  const float more_w    = text_button_width_cai(ICON_FA_ELLIPSIS_H) + style.ItemSpacing.x;

  // the widths, declared for this frame (the first tool has no spacing before it)
  std::vector<float> widths(m_tools.size());
  float              total      = 0.0f;
  float              can_shrink = 0.0f;
  for (std::size_t each = 0; each < m_tools.size(); ++each)
  {
    const float own = m_tools[each].width ? m_tools[each].width() : ImGui::GetFrameHeight();
    widths[each]    = own + (each > 0 ? style.ItemSpacing.x : 0.0f) + (m_tools[each].group && each > 0 ? divider_w : 0.0f);
    total += widths[each];
    can_shrink += m_tools[each].shrink;
  }
  m_needed = total;
  // 1. shrink (the search box); 2. hide the highest priority numbers, the last added first,
  //    leaving room for "..."
  m_narrow.clear();
  if (total > avail)
  {
    for (const auto& each : m_tools)
      if (each.shrink > 0.0f)
        m_narrow.insert(each.id);
    total -= can_shrink;
  }
  std::vector<bool> shown(m_tools.size(), true);
  m_hidden = 0;
  while (total + (m_hidden > 0 ? more_w : 0.0f) > avail)
  {
    int pick = -1;
    for (int each = static_cast<int>(m_tools.size()) - 1; each >= 0; --each)
    {
      const auto& candidate = m_tools[static_cast<std::size_t>(each)];
      if (shown[static_cast<std::size_t>(each)] && candidate.priority > 0 &&
          (pick < 0 || candidate.priority > m_tools[static_cast<std::size_t>(pick)].priority))
        pick = each;
    }
    if (pick < 0)
      break;   // only priority 0 tools are left: they stay
    shown[static_cast<std::size_t>(pick)] = false;
    total -= widths[static_cast<std::size_t>(pick)];
    ++m_hidden;
  }

  // the row
  bool first = true;
  for (std::size_t each = 0; each < m_tools.size(); ++each)
  {
    if (!shown[each])
      continue;
    auto& one = m_tools[each];
    if (!first)
      ImGui::SameLine();
    if (one.group && !first)
      ui_toolbar_separator_cai();
    ImGui::PushID(one.id.c_str());
    one.draw(false);
    ImGui::PopID();
    first = false;
  }
  // the rest behind "...": each a line with its icon and name
  if (m_hidden > 0)
  {
    if (!first)
      ImGui::SameLine();
    if (ui_button_cai(ICON_FA_ELLIPSIS_H "##tool_row_more"))
      ImGui::OpenPopup(k_more_popup);
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("More tools (the window is too narrow to show them all)");
    ImGui::SetNextWindowSizeConstraints(ImVec2(ImGui::GetFontSize() * k_menu_min_em, 0.0f), ImVec2(FLT_MAX, FLT_MAX));
    if (ImGui::BeginPopup(k_more_popup))
    {
      for (std::size_t each = 0; each < m_tools.size(); ++each)
        if (!shown[each])
        {
          ImGui::PushID(m_tools[each].id.c_str());
          m_tools[each].draw(true);
          ImGui::PopID();
        }
      ImGui::EndPopup();
    }
  }
}

} // namespace mx::ui
