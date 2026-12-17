// =====================================================================================
// ui/designer/object_browser_panel.cpp
// Developer: Snagar.Dev
//
// Role:
//   Draws the 3D object browser (see object_browser_panel.hpp).
// =====================================================================================

#include "core/mission/io/paths.hpp"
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

// The search is applied this long after the last key (no work on every key press).
constexpr double k_browser_search_delay_sec = 0.3;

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

  // step 1: search (all packs, applied k_browser_search_delay_sec after the last key),
  // clear, expand / collapse all, empty packs, refresh
  ImGui::PushStyleColor(ImGuiCol_TextDisabled, theme::k_hint_text);
  ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.45f);
  if (ImGui::InputTextWithHint("##search", ICON_FA_SEARCH "  Search all packs", &m_filter))
    m_filter_typed_at = ImGui::GetTime();
  ImGui::PopStyleColor();
  ImGui::SameLine();
  if (ui_icon_button_cai("##clear", ICON_FA_TIMES, theme::k_button, false, !m_filter.empty()))
  {
    m_filter.clear();
    m_filter_typed_at = -1.0e9;   // at once
  }
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Clear the search");
  if (m_filter != m_browser.filter_cai() && ImGui::GetTime() - m_filter_typed_at >= k_browser_search_delay_sec)
  {
    m_browser.set_filter_cai(m_filter);
    if (m_browser.filter_active_cai())
      m_browser.search_all_cai();   // the packs not loaded yet, in the background
    else
      m_browser.stop_search_cai();
  }
  const bool searching = m_browser.filter_active_cai();
  ImGui::SameLine();
  int fold = 0;   // this frame: 1 = open every loaded pack and folder, -1 = close them all
  if (ui_icon_button_cai("##expand", ICON_FA_EXPAND_ALT, theme::k_button, false, !searching))
    fold = 1;
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai("Expand all (the packs already loaded)");
  ImGui::SameLine();
  if (ui_icon_button_cai("##collapse", ICON_FA_COMPRESS_ALT, theme::k_button, false, !searching))
    fold = -1;
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai("Collapse all");
  ImGui::SameLine();
  ImGui::Checkbox("empty packs", &m_show_empty);
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Also show packs that have no 3D objects (meshes, photos)");
  ImGui::SameLine();
  if (ui_icon_button_cai("##refresh", ICON_FA_SYNC_ALT))
  {
    m_browser.set_root_cai(m_browser.root_cai());
    if (searching)
      m_browser.search_all_cai();
  }
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Read the scenery packs again (after you installed new scenery)");

  // the search's progress over the packs not loaded yet
  if (searching && m_browser.searching_cai())
  {
    ImGui::TextColored(theme::k_text_dim, ICON_FA_SPINNER "  searching packs: %d of %d", m_browser.search_done_cai(), m_browser.search_total_cai());
    ImGui::SameLine();
    if (ui_button_cai("Stop"))
      m_browser.stop_search_cai();
  }

  // step 2: the packs: the whole tree, or (searching) only what matches, opened
  const float bottom_h  = ImGui::GetFrameHeightWithSpacing() * 2.6f;
  const bool  previewed = m_preview != nullptr && m_has_choice;
  const float preview_h = previewed ? std::max(ImGui::GetContentRegionAvail().y / 3.0f, 8.0f * ImGui::GetFrameHeight()) : 0.0f;
  ImGui::BeginChild("##packs", ImVec2(0, -(bottom_h + preview_h)), ImGuiChildFlags_Borders);
  ImGui::PushID(searching ? "search" : "tree");   // the search's open states do not touch the tree's
  for (std::size_t i = 0; i < m_browser.size_cai(); ++i)
  {
    const auto& p = m_browser.pack_cai(i);
    if (searching && p.matches == 0)
      continue;
    if (!searching && p.load == mx::objects::pack_load::loaded && p.paths.empty() && !m_show_empty)
      continue;

    // the pack row
    std::string label = p.pack.name;
    if (p.pack.disabled)
      label += "  (disabled)";
    if (!p.pack.has_library)
      label += "  (no library: physical files)";
    if (searching)
      label += fmt::format("  ({})", p.matches);
    else if (p.load == mx::objects::pack_load::loaded)
      label += fmt::format("  [{}]", p.paths.size());
    ImGui::PushID(static_cast<int>(i));
    if (searching)
      ImGui::SetNextItemOpen(true, ImGuiCond_Appearing);
    else if (fold == -1 || (fold == 1 && p.load == mx::objects::pack_load::loaded))
      ImGui::SetNextItemOpen(fold == 1, ImGuiCond_Always);
    if (p.pack.disabled)
      ImGui::PushStyleColor(ImGuiCol_Text, theme::k_text_dim);
    const bool open = ImGui::TreeNodeEx(fmt::format("{}###pack", label).c_str(), ImGuiTreeNodeFlags_SpanAvailWidth);
    if (p.pack.disabled)
      ImGui::PopStyleColor();
    if (open)
    {
      if (searching)
        ui_tree_cai(i, p.filtered, 2);
      else
      {
        m_browser.request_cai(i);   // loads it the first time
        if (p.load == mx::objects::pack_load::loading)
        {
          ImGui::TextColored(theme::k_text_dim, ICON_FA_SPINNER "  loading... %d found", p.found.load());
          ImGui::SameLine();
          if (ui_button_cai("Cancel"))
            m_browser.cancel_cai(i);
        }
        else if (p.load == mx::objects::pack_load::loaded)
        {
          if (p.paths.empty())
            ImGui::TextColored(theme::k_text_dim, "(no 3D objects)");
          else
            ui_tree_cai(i, p.tree, fold);
        }
      }
      ImGui::TreePop();
    }
    ImGui::PopID();
  }
  ImGui::PopID();
  if (searching && m_browser.total_matches_cai() == 0)
    ImGui::TextColored(theme::k_text_dim, "%s", m_browser.searching_cai() ? "Nothing found yet..." : "Nothing found.");
  if (searching && m_browser.more_matches_cai())
    ImGui::TextColored(theme::k_text_dim, "More than %zu found: type more to narrow it down.", mx::objects::k_browser_max_matches);
  ImGui::EndChild();

  // step 3: the chosen object, drawn (the real file is known here: no lookup)
  if (previewed)
    m_preview->ui_draw_cai("##browser_preview", m_path, m_browser.file_of_cai(m_pack, m_path), {},
                           ImVec2(0.0f, preview_h - ImGui::GetStyle().ItemSpacing.y));

  // step 4: what to do with it
  ui_bottom_cai();
}

// fold: 1 = open every folder, -1 = close them, 2 = open when first shown (search), 0 = as left
void object_browser_panel_cai::ui_tree_cai(std::size_t pack, const mx::objects::tree_node& node, int fold)
{
  for (const auto& [name, sub] : node.folders)
  {
    if (fold == 2)
      ImGui::SetNextItemOpen(true, ImGuiCond_Appearing);
    else if (fold != 0)
      ImGui::SetNextItemOpen(fold == 1, ImGuiCond_Always);
    // "###dir_" + name: never an empty id (it clashed with the pack's row, fix5)
    if (ImGui::TreeNodeEx(fmt::format(ICON_FA_FOLDER "  {}  ({})###dir_{}", name, sub.count, name).c_str()))
    {
      ui_tree_cai(pack, sub, fold);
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
  return mx::objects::physical_path_for_mission_cai(m_browser.file_of_cai(m_pack, m_path), file.empty() ? std::filesystem::path{} : mx::mission::io::pack_folder_cai(file));
}

void object_browser_panel_cai::use_cai(bool as_new)
{
  const std::string path = mission_path_cai();
  if (path.empty() || !m_session.has_mission_cai())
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
  const bool has_mission = m_session.has_mission_cai();   // build 26: nothing to add to before a mission is open
  if (ui_button_cai(ICON_FA_CHECK " Use for the selected 3D object", ImVec2(0, 0), has_mission && chosen && object_selected))
    use_cai(false);
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) && !object_selected)
    ui_tooltip_cai("Select a 3D object in the outline first");
  ImGui::SameLine();
  if (ui_button_cai(ICON_FA_PLUS " Add as a new 3D object", ImVec2(0, 0), has_mission && chosen))
    use_cai(true);
  if (chosen && !m_browser.pack_cai(m_pack).pack.has_library && m_session.doc_cai().file_cai().empty())
    ImGui::TextColored(theme::k_warn_text, ICON_FA_EXCLAMATION_TRIANGLE " Save the mission first: the file is then written relative to it.");
}

} // namespace mx::ui
