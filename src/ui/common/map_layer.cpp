// =====================================================================================
// ui/common/map_layer.cpp
// Developer: Snagar.Dev
//
// Role:
//   The map's layers (see map_layer.hpp).
// =====================================================================================

#include "ui/common/map_layer.hpp"

#include <algorithm>

#include <IconsFontAwesome5.h>
#include <fmt/format.h>

#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"
#include "ui/common/world_map_view.hpp"

namespace mx::ui
{

void map_layer_list_cai::add_cai(map_layer_cai* layer, bool* on)
{
  if (layer != nullptr && find_cai(layer) == nullptr)
    m_entries.push_back({ layer, on });
}

const map_layer_list_cai::entry* map_layer_list_cai::find_cai(const map_layer_cai* layer) const
{
  for (const auto& e : m_entries)
    if (e.layer == layer)
      return &e;
  return nullptr;
}

std::vector<map_layer_cai*> map_layer_list_cai::ordered_cai() const
{
  std::vector<map_layer_cai*> out;
  // the saved order first (ids that exist), then the others in the order they were added,
  // each placed after the layer added before it
  if (m_order != nullptr)
    for (const auto& id : *m_order)
      for (const auto& e : m_entries)
        if (id == e.layer->id_cai() && std::find(out.begin(), out.end(), e.layer) == out.end())
          out.push_back(e.layer);
  for (std::size_t i = 0; i < m_entries.size(); ++i)
  {
    auto* l = m_entries[i].layer;
    if (std::find(out.begin(), out.end(), l) != out.end())
      continue;
    auto at = out.begin();   // after the nearest earlier-added layer that is placed
    for (std::size_t k = i; k-- > 0;)
    {
      const auto it = std::find(out.begin(), out.end(), m_entries[k].layer);
      if (it != out.end())
      {
        at = it + 1;
        break;
      }
    }
    out.insert(at, l);
  }
  return out;
}

bool map_layer_list_cai::is_on_cai(const map_layer_cai* layer) const
{
  const auto* e = find_cai(layer);
  return e != nullptr && (e->on == nullptr || *e->on);
}

float map_layer_list_cai::opacity_cai(const map_layer_cai* layer) const
{
  if (m_opacity == nullptr)
    return 1.0f;
  const auto it = m_opacity->find(layer->id_cai());
  return it == m_opacity->end() ? 1.0f : std::clamp(it->second, k_layer_min_opacity, 1.0f);
}

void map_layer_list_cai::scale_alpha_cai(ImDrawList* dl, int first_vtx, float opacity)
{
  if (opacity >= 0.999f)
    return;
  for (int i = first_vtx; i < dl->VtxBuffer.Size; ++i)
  {
    ImU32&      c = dl->VtxBuffer[i].col;
    const ImU32 a = (c >> IM_COL32_A_SHIFT) & 0xFF;
    c             = (c & ~IM_COL32_A_MASK) | (static_cast<ImU32>(static_cast<float>(a) * opacity + 0.5f) << IM_COL32_A_SHIFT);
  }
}

void map_layer_list_cai::draw_cai(world_map_view_cai& view, ImDrawList* dl, bool hovered) const
{
  for (auto* l : ordered_cai())
  {
    if (!is_on_cai(l))
      continue;
    const int first = dl->VtxBuffer.Size;
    l->draw_cai(view, dl, hovered);
    scale_alpha_cai(dl, first, opacity_cai(l));
  }
}

bool map_layer_list_cai::click_cai(world_map_view_cai& view, ImVec2 screen) const
{
  const auto order = ordered_cai();
  for (auto it = order.rbegin(); it != order.rend(); ++it)
    if (is_on_cai(*it) && (*it)->click_cai(view, screen))
      return true;
  return false;
}

void map_layer_list_cai::move_cai(const map_layer_cai* layer, int step)
{
  if (m_order == nullptr)
    return;
  auto order = ordered_cai();
  const auto it = std::find(order.begin(), order.end(), layer);
  if (it == order.end())
    return;
  const auto i = static_cast<int>(it - order.begin());
  const int  j = i + step;
  if (j < 0 || j >= static_cast<int>(order.size()))
    return;
  std::swap(order[static_cast<std::size_t>(i)], order[static_cast<std::size_t>(j)]);
  m_order->clear();
  for (const auto* l : order)
    m_order->push_back(l->id_cai());
}

// build 74: one row per layer in a table (order, on, name, how solid, show from, more);
// the header row stays while the rows scroll. A layer's other options are in its ⋯ popup.
void map_layer_list_cai::ui_menu_cai()
{
  const auto  order   = ordered_cai();
  const float font    = ImGui::GetFontSize();
  const float row_h   = ImGui::GetFrameHeightWithSpacing();
  const float max_h   = std::max(row_h * 4.0f, ImGui::GetIO().DisplaySize.y * k_layer_menu_max_screen);
  const float table_h = std::min(max_h, row_h * (static_cast<float>(order.size()) + 1.4f));
  const ImGuiTableFlags flags = ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_BordersInnerH;
  if (!ImGui::BeginTable("##layers", 6, flags, ImVec2(font * k_layer_menu_width_em, table_h)))
    return;
  ImGui::TableSetupScrollFreeze(0, 1);
  ImGui::TableSetupColumn("Order", ImGuiTableColumnFlags_WidthFixed);
  ImGui::TableSetupColumn("On", ImGuiTableColumnFlags_WidthFixed);
  ImGui::TableSetupColumn("Part (top first)", ImGuiTableColumnFlags_WidthStretch);
  ImGui::TableSetupColumn("Solid", ImGuiTableColumnFlags_WidthFixed, font * 4.2f);
  ImGui::TableSetupColumn("Show from", ImGuiTableColumnFlags_WidthFixed, font * 7.0f);
  ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed);
  ImGui::TableHeadersRow();
  for (auto it = order.rbegin(); it != order.rend(); ++it)
  {
    map_layer_cai* layer = *it;
    ImGui::PushID(layer->id_cai());
    ImGui::TableNextRow();
    // up / down (up = drawn later, over the others)
    ImGui::TableSetColumnIndex(0);
    const bool top    = it == order.rbegin();
    const bool bottom = it + 1 == order.rend();
    ImGui::BeginDisabled(top);
    if (ui_icon_button_cai("##up", ICON_FA_ARROW_UP, theme::k_button))
      move_cai(layer, +1);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("Up: drawn over the part above");
    ImGui::SameLine(0.0f, 2.0f);
    ImGui::BeginDisabled(bottom);
    if (ui_icon_button_cai("##down", ICON_FA_ARROW_DOWN, theme::k_button))
      move_cai(layer, -1);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("Down: drawn under the part below");
    // on / off
    ImGui::TableSetColumnIndex(1);
    const auto* layer_entry = find_cai(layer);
    if (layer_entry != nullptr && layer_entry->on != nullptr)
      ImGui::Checkbox("##on", layer_entry->on);
    else
    {
      bool always = true;
      ImGui::BeginDisabled();
      ImGui::Checkbox("##on", &always);
      ImGui::EndDisabled();
    }
    // its name
    ImGui::TableSetColumnIndex(2);
    ImGui::AlignTextToFramePadding();
    ImGui::Text("%s %s", layer->icon_cai(), layer->title_cai());
    if (*layer->help_cai() != '\0' && ImGui::IsItemHovered())
      ui_tooltip_cai(layer->help_cai());
    ImGui::BeginDisabled(!is_on_cai(layer));
    // how solid: 0 .. 100 % in 20 % steps
    ImGui::TableSetColumnIndex(3);
    if (m_opacity != nullptr)
    {
      const int pct = static_cast<int>(opacity_cai(layer) * 100.0f + 0.5f);
      ImGui::SetNextItemWidth(-FLT_MIN);
      if (ImGui::BeginCombo("##solid", fmt::format("{}%", pct).c_str(), ImGuiComboFlags_HeightLargest))
      {
        for (int step = 100; step >= 0; step -= k_layer_opacity_step_pct)
          if (ImGui::Selectable(fmt::format("{}%", step).c_str(), step == pct))
            (*m_opacity)[layer->id_cai()] = static_cast<float>(step) / 100.0f;
        ImGui::EndCombo();
      }
      if (ImGui::IsItemHovered())
        ui_tooltip_cai("How solid the part is (0 %: hidden)");
    }
    // show from
    ImGui::TableSetColumnIndex(4);
    if (layer->has_row_option_cai())
    {
      ImGui::SetNextItemWidth(-FLT_MIN);
      layer->ui_row_option_cai();
    }
    // more options
    ImGui::TableSetColumnIndex(5);
    if (layer->has_options_cai())
    {
      if (ui_icon_button_cai("##more", ICON_FA_ELLIPSIS_H, theme::k_button))
        ImGui::OpenPopup("##layer_more");
      if (ImGui::IsItemHovered())
        ui_tooltip_cai("More options");
      if (ImGui::BeginPopup("##layer_more"))
      {
        ImGui::TextUnformatted(layer->title_cai());
        ImGui::Separator();
        ImGui::PushTextWrapPos(font * 26.0f);
        layer->ui_options_cai();
        ImGui::PopTextWrapPos();
        ImGui::EndPopup();
      }
    }
    ImGui::EndDisabled();
    ImGui::PopID();
  }
  ImGui::EndTable();
}

} // namespace mx::ui
