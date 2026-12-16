// =====================================================================================
// ui/designer/object_browser_panel.cpp
// Developer: Snagar.Dev
//
// Role:
//   Draws the 3D object browser (see object_browser_panel.hpp).
// =====================================================================================

#include "ui/designer/object_browser_panel.hpp"

#include <algorithm>
#include <cctype>

#include <IconsFontAwesome5.h>
#include <fmt/format.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include "core/designer/edit_ops.hpp"
#include "core/util/utf8_path.hpp"
#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"

namespace mx::ui
{
namespace
{

namespace mm = mx::mission;
using mx::designer::item_kind;

constexpr std::size_t k_max_search_results = 300;

std::string lower_cai(std::string s)
{
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}

} // namespace

void object_browser_panel_cai::ui_draw_cai()
{
  m_browser.update_cai();

  // step 0: no X-Plane folder yet (the test app): ask for it
  if (m_browser.root_cai().empty())
  {
    ui_wrapped_text_cai("Where is X-Plane? (the folder with Custom Scenery and Resources)");
    ImGui::SetNextItemWidth(-90.0f);
    ImGui::InputTextWithHint("##root", "e.g. /home/me/X-Plane 12", &m_root_edit);
    ImGui::SameLine();
    if (ui_button_cai("Use", ImVec2(80, 0)) && !m_root_edit.empty())
      m_browser.set_root_cai(mx::util::from_utf8_cai(m_root_edit));
    return;
  }

  // step 1: search, empty packs, refresh
  ImGui::PushStyleColor(ImGuiCol_TextDisabled, theme::k_hint_text);
  ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);
  ImGui::InputTextWithHint("##search", ICON_FA_SEARCH "  Search opened packs", &m_filter);
  ImGui::PopStyleColor();
  ImGui::SameLine();
  ImGui::Checkbox("empty packs", &m_show_empty);
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Also show packs that have no 3D objects (meshes, photos)");
  ImGui::SameLine();
  if (ui_icon_button_cai("##refresh", ICON_FA_SYNC_ALT))
    m_browser.set_root_cai(m_browser.root_cai());
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Read the scenery packs again (after you installed new scenery)");

  // step 2: the packs
  const float bottom_h  = ImGui::GetFrameHeightWithSpacing() * 2.6f;
  const bool  previewed = m_preview != nullptr && m_has_choice;
  const float preview_h = previewed ? std::max(ImGui::GetContentRegionAvail().y / 3.0f, 8.0f * ImGui::GetFrameHeight()) : 0.0f;
  ImGui::BeginChild("##packs", ImVec2(0, -(bottom_h + preview_h)), ImGuiChildFlags_Borders);
  const std::string filter = lower_cai(m_filter);
  std::size_t       shown  = 0;
  for (std::size_t i = 0; i < m_browser.size_cai(); ++i)
  {
    const auto& p = m_browser.pack_cai(i);
    if (p.load == mx::objects::pack_load::loaded && p.paths.empty() && !m_show_empty)
      continue;

    // with a search text: the matches of loaded packs, flat
    if (!filter.empty())
    {
      if (p.load != mx::objects::pack_load::loaded)
        continue;
      bool header = false;
      for (const auto& path : p.paths)
      {
        if (shown >= k_max_search_results || lower_cai(path).find(filter) == std::string::npos)
          continue;
        if (!header)
        {
          ImGui::TextColored(theme::k_text_dim, "%s", p.pack.name.c_str());
          header = true;
        }
        ImGui::PushID(static_cast<int>(i));
        ui_object_row_cai(i, path, path);
        ImGui::PopID();
        ++shown;
      }
      continue;
    }

    // the pack row
    std::string label = p.pack.name;
    if (p.pack.disabled)
      label += "  (disabled)";
    if (!p.pack.has_library)
      label += "  (no library: physical files)";
    if (p.load == mx::objects::pack_load::loaded)
      label += fmt::format("  [{}]", p.paths.size());
    ImGui::PushID(static_cast<int>(i));
    if (p.pack.disabled)
      ImGui::PushStyleColor(ImGuiCol_Text, theme::k_text_dim);
    const bool open = ImGui::TreeNodeEx(fmt::format("{}###pack", label).c_str(), ImGuiTreeNodeFlags_SpanAvailWidth);
    if (p.pack.disabled)
      ImGui::PopStyleColor();
    if (open)
    {
      m_browser.request_cai(i);   // loads it the first time
      if (p.load == mx::objects::pack_load::loading)
      {
        ImGui::TextColored(theme::k_text_dim, ICON_FA_SPINNER "  searching... %d found", p.found.load());
        ImGui::SameLine();
        if (ui_button_cai("Cancel"))
          m_browser.cancel_cai(i);
      }
      else if (p.load == mx::objects::pack_load::loaded)
      {
        if (p.paths.empty())
          ImGui::TextColored(theme::k_text_dim, "(no 3D objects)");
        else
          ui_tree_cai(i, p.tree);
      }
      ImGui::TreePop();
    }
    ImGui::PopID();
  }
  if (!filter.empty() && shown == 0)
    ImGui::TextColored(theme::k_text_dim, "Nothing found in the opened packs. Open a pack to search it too.");
  if (shown >= k_max_search_results)
    ImGui::TextColored(theme::k_text_dim, "Only the first %zu results: type more to narrow it down.", k_max_search_results);
  ImGui::EndChild();

  // step 3: the chosen object, drawn (the real file is known here: no lookup)
  if (previewed)
    m_preview->ui_draw_cai("##browser_preview", m_path, m_browser.file_of_cai(m_pack, m_path), {},
                           ImVec2(0.0f, preview_h - ImGui::GetStyle().ItemSpacing.y));

  // step 4: what to do with it
  ui_bottom_cai();
}

void object_browser_panel_cai::ui_tree_cai(std::size_t pack, const mx::objects::tree_node& node)
{
  for (const auto& [name, sub] : node.folders)
  {
    if (ImGui::TreeNodeEx(fmt::format(ICON_FA_FOLDER "  {}  ({})###{}", name, sub.count, name).c_str()))
    {
      ui_tree_cai(pack, sub);
      ImGui::TreePop();
    }
  }
  for (const auto& [label, full] : node.objects)
    ui_object_row_cai(pack, label, full);
}

void object_browser_panel_cai::ui_object_row_cai(std::size_t pack, const std::string& label, const std::string& full)
{
  const bool selected = m_has_choice && m_pack == pack && m_path == full;
  ImGui::PushID(full.c_str());
  if (ImGui::Selectable((ICON_FA_CUBE "  " + label).c_str(), selected, ImGuiSelectableFlags_AllowDoubleClick))
  {
    m_has_choice = true;
    m_pack       = pack;
    m_path       = full;
    if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
      use_cai(m_session.doc_cai().selected_cai().kind != item_kind::object);
  }
  if (ImGui::IsItemHovered())
    ui_tooltip_cai(full.c_str());
  ImGui::PopID();
}

std::string object_browser_panel_cai::mission_path_cai() const
{
  if (!m_has_choice || m_pack >= m_browser.size_cai())
    return {};
  if (m_browser.pack_cai(m_pack).pack.has_library)
    return m_path;   // a virtual name: portable
  const auto& file = m_session.doc_cai().file_cai();
  return mx::objects::physical_path_for_mission_cai(m_browser.file_of_cai(m_pack, m_path), file.empty() ? std::filesystem::path{} : file.parent_path());
}

void object_browser_panel_cai::use_cai(bool as_new)
{
  const std::string path = mission_path_cai();
  if (path.empty())
    return;
  auto&       doc = m_session.doc_cai();
  const auto  sel = doc.selected_cai();
  if (!as_new && sel.kind == item_kind::object)
  {
    const std::string id = sel.id;
    doc.apply_cai("3D object file from the browser", [&](mm::mission& x) {
      for (auto& o : x.objects)
        if (o.id == id)
          o.file = path;
    });
    m_session.set_status_cai("3D object '" + id + "': " + path, false);
    return;
  }
  doc.apply_cai("add 3D object from the browser", [&](mm::mission& x) {
    const std::string id = mx::designer::ops::add_object_cai(x);
    for (auto& o : x.objects)
      if (o.id == id)
        o.file = path;
    doc.select_cai({ item_kind::object, "", id, 0 });
  });
  m_session.set_status_cai("Added the 3D object " + path, false);
}

void object_browser_panel_cai::ui_bottom_cai()
{
  const std::string path   = mission_path_cai();
  const bool        chosen = !path.empty();
  ImGui::TextColored(theme::k_text_dim, "Chosen:");
  ImGui::SameLine();
  ui_text_ellipsis_cai(chosen ? path : std::string("(click an object)"), ImGui::GetContentRegionAvail().x);

  const bool object_selected = m_session.doc_cai().selected_cai().kind == item_kind::object;
  if (ui_button_cai(ICON_FA_CHECK " Use for the selected 3D object", ImVec2(0, 0), chosen && object_selected))
    use_cai(false);
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) && !object_selected)
    ui_tooltip_cai("Select a 3D object in the outline first");
  ImGui::SameLine();
  if (ui_button_cai(ICON_FA_PLUS " Add as a new 3D object", ImVec2(0, 0), chosen))
    use_cai(true);
  if (chosen && !m_browser.pack_cai(m_pack).pack.has_library && m_session.doc_cai().file_cai().empty())
    ImGui::TextColored(theme::k_warn_text, ICON_FA_EXCLAMATION_TRIANGLE " Save the mission first: the file is then written relative to it.");
}

} // namespace mx::ui
