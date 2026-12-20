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

void map_layer_list_cai::ui_menu_cai()
{
  ImGui::TextColored(theme::k_text_dim, "Top layer first. Clicks go to the top layer first.");
  const auto order = ordered_cai();
  const float slider = ImGui::GetFontSize() * 6.0f;
  for (auto it = order.rbegin(); it != order.rend(); ++it)
  {
    map_layer_cai* l = *it;
    ImGui::PushID(l->id_cai());
    ImGui::Separator();
    // up / down (up = drawn later, over the others)
    const bool top    = it == order.rbegin();
    const bool bottom = it + 1 == order.rend();
    ImGui::BeginDisabled(top);
    if (ui_icon_button_cai("##up", ICON_FA_ARROW_UP, theme::k_button))
      move_cai(l, +1);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("Up: drawn over the layer above");
    ImGui::SameLine(0.0f, 2.0f);
    ImGui::BeginDisabled(bottom);
    if (ui_icon_button_cai("##down", ICON_FA_ARROW_DOWN, theme::k_button))
      move_cai(l, -1);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("Down: drawn under the layer below");
    ImGui::SameLine();
    // on / off
    const auto* e = find_cai(l);
    if (e != nullptr && e->on != nullptr)
      ImGui::Checkbox("##on", e->on);
    else
    {
      bool always = true;
      ImGui::BeginDisabled();
      ImGui::Checkbox("##on", &always);
      ImGui::EndDisabled();
    }
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::Text("%s %s", l->icon_cai(), l->title_cai());
    if (*l->help_cai() != '\0' && ImGui::IsItemHovered())
      ui_tooltip_cai(l->help_cai());
    // opacity
    if (m_opacity != nullptr)
    {
      ImGui::SameLine(ImGui::GetFontSize() * 13.0f);
      ImGui::SetNextItemWidth(slider);
      int pct = static_cast<int>(opacity_cai(l) * 100.0f + 0.5f);
      if (ImGui::SliderInt("##opacity", &pct, static_cast<int>(k_layer_min_opacity * 100.0f), 100, "%d%%"))
        (*m_opacity)[l->id_cai()] = static_cast<float>(pct) / 100.0f;
      if (ImGui::IsItemHovered())
        ui_tooltip_cai("How solid the layer is");
    }
    // its options
    if (l->has_options_cai())
    {
      ImGui::Indent(ImGui::GetFontSize() * 2.0f);
      ImGui::BeginDisabled(!is_on_cai(l));
      l->ui_options_cai();
      ImGui::EndDisabled();
      ImGui::Unindent(ImGui::GetFontSize() * 2.0f);
    }
    ImGui::PopID();
  }
}

} // namespace mx::ui
