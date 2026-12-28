// =====================================================================================
// ui/designer/outline_panel.cpp
// Developer: Snagar.Dev
//
// Role:
//   Draws the Designer's outline window (see outline_panel.hpp).
//
// How a tree row is drawn (ui_row_cai):
//   step 1: an ImGui tree node with no visible label, the full row wide (selection, arrow)
//   step 2: on the same line: the status icon in its colour, then the text
//   step 3: on the selected row only: small buttons at the right (add / up / down / delete)
//   Every change goes through document_cai::apply_cai(), so it can be undone.
// =====================================================================================

#include "ui/designer/outline_panel.hpp"

#include <algorithm>
#include <cfloat>
#include <optional>
#include <variant>

#include <IconsFontAwesome5.h>
#include <fmt/format.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include "core/activation/features.hpp"
#include "core/designer/edit_ops.hpp"
#include "ui/common/clipboard.hpp"
#include "ui/common/settings_panel.hpp"
#include "ui/common/severity_style.hpp"
#include "ui/common/theme.hpp"
#include "ui/common/designer_access.hpp"
#include "ui/common/widgets.hpp"

namespace mx::ui
{
namespace
{

using mx::designer::item_kind;
using mx::designer::item_ref;
using mx::mission::io::severity;
namespace ops = mx::designer::ops;
namespace mm  = mx::mission;

// Row buttons that were pressed on the selected row.
struct row_actions
{
  bool        add{ false };
  bool        up{ false };
  bool        down{ false };
  bool        remove{ false };
  bool        map{ false };         // build 32: show the leg on the Map window
  bool        duplicate{ false };   // build 46
  std::string dropped_id;           // build 46: a row of the same list was dropped here (its id)
  bool        from_plane{ false };  // build 48: the Start row: set it from the plane
};

// What a row offers (build 46: in its ⋮ menu; the map icon on the row).
struct row_buttons
{
  bool add{ false };
  bool move{ false };
  bool remove{ false };
  bool map{ false };
  bool duplicate{ false };
  bool from_plane{ false };   // build 48: the Start row's "Set from the plane"
};

// build 46: drag and drop of a row (plain data: ImGui copies it)
constexpr const char* k_row_payload = "MX_ROW";
struct row_payload
{
  int         kind{ 0 };
  char        leg[96]{};
  char        id[96]{};
  std::size_t index{ 0 };
};

// build 46: how many places "from" must move to land where "to" is (0 = not both found)
template <typename List, typename IdOf>
int drop_steps_cai(const List& list, IdOf id_of, const std::string& from, const std::string& to)
{
  int fi = -1;
  int ti = -1;
  for (std::size_t i = 0; i < list.size(); ++i)
  {
    if (id_of(list[i]) == from)
      fi = static_cast<int>(i);
    if (id_of(list[i]) == to)
      ti = static_cast<int>(i);
  }
  return fi < 0 || ti < 0 ? 0 : ti - fi;
}

// build 46: a chip word as a small icon ("target" -> flag); nullptr = no chip
const char* chip_icon_cai(const char* chip)
{
  if (chip == nullptr)
    return nullptr;
  const std::string c = chip;
  if (c == "target")
    return ICON_FA_FLAG_CHECKERED;
  if (c == "hidden")
    return ICON_FA_EYE_SLASH;
  if (c == "sound")
    return ICON_FA_VOLUME_UP;
  return ICON_FA_TAG;
}

const char* chip_tooltip_cai(const char* chip)
{
  const std::string c = chip != nullptr ? chip : "";
  if (c == "target")
    return "The leg's target";
  if (c == "hidden")
    return "Hidden (not shown to the pilot)";
  if (c == "sound")
    return "Has a sound";
  return chip != nullptr ? chip : "";
}

// Set by ui_tree_cai() while the tree is drawn: true when the selected row should scroll into view.
bool* g_scroll_pending = nullptr;

// Scrolls the last item into view when it is the selected row and the selection is new.
void scroll_if_selected_cai(bool selected)
{
  if (!selected || g_scroll_pending == nullptr || !*g_scroll_pending)
    return;
  if (!ImGui::IsItemVisible())
    ImGui::SetScrollHereY(0.3f);
  *g_scroll_pending = false;
}

// The status icon: ✔ all required data, no problems; ○ info needed; ⚠ warning; ✖ error.
void ui_status_icon_cai(std::optional<severity> s)
{
  if (!s)
    ImGui::TextColored(theme::k_saved_text, ICON_FA_CHECK);
  else
    ImGui::TextColored(severity_color_cai(*s), "%s", severity_icon_cai(*s));
}

// Set while the tree is drawn: a row was clicked (open the Inspector), and whether the
// Inspector is closed now (the selected row then shows a pencil hint). FIXES D14.
bool* g_open_inspector   = nullptr;
int   g_fold             = 0;   // collapse all (-1) / expand all (+1) in this frame, 0 = no
bool  g_inspector_closed = false;

// A click on a row: the Inspector opens (also when the row was selected already).
void row_clicked_cai()
{
  if (g_open_inspector != nullptr)
    *g_open_inspector = true;
}

// The pencil hint on the selected row while the Inspector is closed.
// fix1 (build 45): the width of the widest row icon button, so the buttons end inside the
// highlighted row (ICON_FA_MAP_MARKED_ALT is wider than a square button)
float row_button_side_cai()
{
  return std::max({ ui_icon_button_width_cai(ICON_FA_MAP_MARKED_ALT), ui_icon_button_width_cai(ICON_FA_TRASH), ui_icon_button_width_cai(ICON_FA_PLUS),
                    ImGui::GetFontSize() + 8.0f });
}

void ui_edit_hint_cai(bool selected)
{
  if (!selected || !g_inspector_closed)
    return;
  ImGui::SameLine();
  ImGui::TextColored(theme::k_text_dim, ICON_FA_PEN);
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Click the row to edit it in the Inspector");
}

// What a section header gives back.
struct section_state
{
  bool open{ false };
  bool add{ false };
};

// A section header that opens and closes (remembered in "remembered"), with its count
// and a "+" button. "force_open": a new selection inside it opens it.
section_state ui_section_cai(const char* id, const char* title, std::size_t count, const char* add_tip, bool force_open, bool& remembered)
{
  section_state out;
  ImGui::PushID(id);
  if (force_open)
    ImGui::SetNextItemOpen(true);
  else if (g_fold != 0)
    ImGui::SetNextItemOpen(g_fold > 0);
  else
    ImGui::SetNextItemOpen(remembered, ImGuiCond_Once);
  ImGui::AlignTextToFramePadding();
  ImGui::PushStyleColor(ImGuiCol_Text, theme::k_text_dim);
  out.open = ImGui::TreeNodeEx(fmt::format("{} ({})###section", title, count).c_str(),
                               ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_AllowOverlap | ImGuiTreeNodeFlags_NoTreePushOnOpen
                                 | ImGuiTreeNodeFlags_FramePadding);
  ImGui::PopStyleColor();
  remembered = out.open;
  ImGui::SameLine(ImGui::GetContentRegionMax().x - (ImGui::GetFontSize() + 8.0f));
  out.add = ui_icon_button_cai("##add", ICON_FA_PLUS);
  if (ImGui::IsItemHovered())
    ui_tooltip_cai(add_tip);
  ImGui::PopID();
  return out;
}

// A section's rows scroll inside the section when there are more than k_section_rows
// (FIXES D13). Ends the scroll area when it goes out of scope.
constexpr std::size_t k_section_rows = 8;
class section_body
{
public:
  section_body(const char* id, std::size_t rows) : m_child(rows > k_section_rows)
  {
    if (m_child)
      ImGui::BeginChild(id, ImVec2(0, ImGui::GetFrameHeightWithSpacing() * (static_cast<float>(k_section_rows) + 0.5f)), ImGuiChildFlags_None);
  }
  ~section_body()
  {
    if (m_child)
      ImGui::EndChild();
  }
  section_body(const section_body&)            = delete;
  section_body& operator=(const section_body&) = delete;

private:
  bool m_child{ false };
};

} // namespace


// "Designer: random.json *".
std::string outline_panel_cai::title_cai() const
{
  return "Designer: " + m_session.doc_cai().display_name_cai();
}

// Draws the outline. See outline_panel.hpp.
void outline_panel_cai::ui_draw_cai()
{
  // step 0: the Designer screens need a Designer access code (build 100: how to get and enter one)
  if (!mx::activation::has_feature_cai(mx::activation::feature::designer))
  {
    ui_designer_access_cai(m_session.settings_cai());
    ImGui::Spacing();
    ui_donate_button_cai("designer_closed");
    return;
  }
  m_session.open_last_cai();
  m_session.ui_shortcuts_cai();

  // step 1: the toolbar; then the Settings page (⚙ on), the start page (no mission), or
  // the mission (build 26)
  ui_toolbar_cai();
  if (m_show_settings && m_settings_page != nullptr)
  {
    if (ui_button_cai(ICON_FA_ARROW_LEFT " Back"))
      m_show_settings = false;
    ImGui::BeginChild("##settings_page", ImVec2(0, -ImGui::GetTextLineHeightWithSpacing()), ImGuiChildFlags_None);
    m_settings_page->ui_draw_cai();
    ImGui::EndChild();
    ui_version_line_cai();
    m_session.ui_popups_cai();
    return;
  }
  if (!m_session.has_mission_cai())
  {
    ImGui::BeginChild("##start_page", ImVec2(0, -(ImGui::GetTextLineHeightWithSpacing() + ImGui::GetFrameHeightWithSpacing())), ImGuiChildFlags_None);
    m_start.ui_draw_cai();
    ImGui::EndChild();
    ui_status_cai();
    ui_version_line_cai();
    m_session.ui_popups_cai();
    return;
  }
  ImGui::SetNextItemWidth(-1.0f);
  {
    // search, then collapse all / expand all (FIXES D53)
    const float side = ImGui::GetFontSize() + 8.0f;
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - (side + ImGui::GetStyle().ItemSpacing.x) * 2.0f);
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, theme::k_hint_text);
    ImGui::InputTextWithHint("##search", ICON_FA_SEARCH "  Search ids and titles", &m_filter);
    ImGui::PopStyleColor();
    ImGui::SameLine();
    if (ui_icon_button_cai("##collapse_all", ICON_FA_COMPRESS_ALT))
      m_fold = -1;
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("Collapse all");
    ImGui::SameLine();
    if (ui_icon_button_cai("##expand_all", ICON_FA_EXPAND_ALT))
      m_fold = +1;
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("Expand all");
  }

  // step 2: the tree and the problems share the height above the status strip
  const float status_h   = ImGui::GetFrameHeightWithSpacing() * 1.6f + ImGui::GetTextLineHeightWithSpacing();   // + the version line
  // shorter / default / taller: the buttons next to "Problems" (FIXES D57)
  static constexpr float k_problem_rows[] = { 4.0f, 7.0f, 11.0f };
  const int              size_index       = std::clamp(m_session.settings_cai().designer_problems_size, 0, 2);
  const float            problems_h       = ImGui::GetTextLineHeightWithSpacing() * k_problem_rows[size_index];
  const float tree_h     = ImGui::GetContentRegionAvail().y - status_h - problems_h - ImGui::GetStyle().ItemSpacing.y * 2.0f;
  ui_tree_cai(tree_h > 80.0f ? tree_h : 80.0f);
  ui_problems_cai(problems_h);
  ui_status_cai();
  ui_version_line_cai();   // which build runs (FIXES D43)
  // Close mission: back to the start page (build 26), at the right of the version line
  {
    const char* label = ICON_FA_TIMES_CIRCLE " Close mission";
    const float w     = ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2.0f;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetContentRegionMax().x - w));
    if (ImGui::SmallButton(label))
      m_session.request_close_cai();
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("Close this mission and go back to the start page (asks to save changes first)");
  }

  // step 3: the popups (Open, New, Save as, Discard) belong to this window
  m_session.ui_popups_cai();
}

// New, Open, Save, Save as, Undo, Redo.
void outline_panel_cai::ui_toolbar_cai()
{
  auto& doc = m_session.doc_cai();

  if (ui_icon_button_cai("##new", ICON_FA_FILE))
    m_session.request_new_cai();
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("New mission (starts at the plane)");
  ImGui::SameLine();
  if (ui_icon_button_cai("##open", ICON_FA_FOLDER_OPEN))
    m_session.request_open_cai();
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Open a mission");
  ImGui::SameLine();
  const bool has_mission = m_session.has_mission_cai();   // no mission: only New, Open, Settings, Windows
  if (ui_icon_button_cai("##save", ICON_FA_SAVE, theme::k_button, false, has_mission && (doc.is_dirty_cai() || doc.file_cai().empty())))
    m_session.save_cai();
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Save");
  ImGui::SameLine();
  if (ui_icon_button_cai("##saveas", ICON_FA_COPY, theme::k_button, false, has_mission))
    m_session.request_save_as_cai();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai("Save as (a new folder in the missions folder)");


  ui_toolbar_divider_cai();   // files | edit (FIXES D66)
  if (ui_icon_button_cai("##undo", ICON_FA_UNDO, theme::k_button, false, has_mission && doc.can_undo_cai()))
    doc.undo_cai();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(doc.can_undo_cai() ? ("Undo: " + doc.undo_label_cai()).c_str() : "Nothing to undo");
  // build 35: Redo and Reload in a small menu next to Undo (frees room on the toolbar)
  ImGui::SameLine(0.0f, 2.0f);
  if (ui_icon_button_cai("##edit_menu", ICON_FA_CARET_DOWN, theme::k_button, false, has_mission))
    ImGui::OpenPopup("##designer_edit");
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai("Redo, Reload");
  if (ImGui::BeginPopup("##designer_edit"))
  {
    const std::string redo = doc.can_redo_cai() ? "Redo: " + doc.redo_label_cai() : std::string("Redo");
    if (ImGui::MenuItem((ICON_FA_REDO "  " + redo).c_str(), "Ctrl+Y", false, doc.can_redo_cai()))
      doc.redo_cai();
    if (ImGui::MenuItem(ICON_FA_SYNC_ALT "  Reload the file", nullptr, false, !doc.file_cai().empty()))
    {
      if (doc.is_dirty_cai())
        m_session.request_discard_cai();
      else
        m_session.open_cai(doc.file_cai());
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
      ui_tooltip_cai(doc.file_cai().empty() ? "A new mission has no file yet" : "Picks up edits made in a text editor");
    ImGui::EndPopup();
  }

  // Test fly / Stop
  if (auto* flight = m_session.flight_cai())
  {
    ui_toolbar_divider_cai();   // edit | run
    const bool flying = flight->runner_cai() != nullptr && !flight->runner_cai()->is_finished_cai();
    if (!flying)
    {
      const bool ok = has_mission && !doc.report_cai().has_errors();
      if (ui_icon_button_cai("##fly", ICON_FA_PLAY, theme::k_saved, false, ok))
        m_session.test_fly_cai();
      if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ui_tooltip_cai(ok ? "Test fly: fly this mission now from where the plane is (a copy: no need to save)" : "Test fly: fix the errors first (see Problems)");
    }
    else
    {
      if (ui_icon_button_cai("##stop", ICON_FA_STOP, theme::k_error))
        flight->stop_cai();
      if (ImGui::IsItemHovered())
        ui_tooltip_cai("Stop the test flight");
    }
  }

  // Settings and Windows (right side)
  // a divider before them: right-aligned when there is room, else right after the run group
  const float side       = ImGui::GetFontSize() + 8.0f;
  // the right group: settings, map, windows menu, with the same gap between them (build 34)
  const float gap        = ImGui::GetStyle().ItemSpacing.x;
  const float group_w    = side + gap + side + gap + ui_icon_button_width_cai(ICON_FA_BARS ICON_FA_CARET_DOWN) + gap;
  const float settings_x = ImGui::GetContentRegionMax().x - group_w - ui_top_right_reserve_cai();
  ImGui::SameLine(0.0f, 0.0f);
  const float natural_x = ImGui::GetCursorPosX();   // right after the run group
  ui_toolbar_divider_cai(std::max(natural_x, settings_x - ui_toolbar_divider_width_cai()));   // run | tools (FIXES D66)
  // ⚙: a toggle (lit while the Settings page shows, build 26)
  if (ui_icon_button_cai("##settings", ICON_FA_COG, theme::k_button, m_show_settings, m_settings_page != nullptr))
    m_show_settings = !m_show_settings;
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(m_show_settings ? "Back to the mission" : "Settings: units, text size, map cues, sound, new legs");
  ImGui::SameLine();
  // build 32: the Map window, one click away
  {
    const auto* windows = m_session.windows_cai();
    const window_list_cai::entry* map_entry = nullptr;
    if (windows != nullptr)
      for (const auto& e : windows->entries_cai())
        if (e.id == designer_session_cai::k_map_id)
          map_entry = &e;
    const bool map_open = map_entry != nullptr && map_entry->is_open && map_entry->is_open();
    if (ui_icon_button_cai("##map", ICON_FA_MAP_MARKED_ALT, theme::k_button, map_open, map_entry != nullptr) && map_entry->set_open)
      map_entry->set_open(!map_open);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
      ui_tooltip_cai(map_open ? "Close the map" : "Open the map");
  }
  ImGui::SameLine();
  notes_cai().ui_toggle_button_cai(id_cai(), true);   // build 79
  ImGui::SameLine();
  // build 32: looks like a menu (bars + a small arrow), so it is clear it opens a list
  if (ui_icon_button_cai("##windows", ICON_FA_BARS ICON_FA_CARET_DOWN, theme::k_button, false, m_session.windows_cai() != nullptr))
    ImGui::OpenPopup("##designer_windows");
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Windows: open or close the other Designer windows");

  if (ImGui::BeginPopup("##designer_windows"))
  {
    if (const auto* windows = m_session.windows_cai())
      for (const auto& e : windows->entries_cai())
      {
        if (e.id == designer_session_cai::k_outline_id)
          continue;
        const bool open = e.is_open && e.is_open();
        if (ImGui::MenuItem(e.label.c_str(), nullptr, open) && e.set_open)
          e.set_open(!open);
      }
    ImGui::EndPopup();
  }
}

// The mission tree.
// build 62: "  !" when the map found that this item's ramp may not suit the plane type
std::string outline_panel_cai::ramp_warning_mark_cai(item_kind kind, const std::string& leg) const
{
  for (const auto& [item, text] : m_session.ramp_warnings)
    if (item.kind == kind && item.leg == leg)
      return "  " ICON_FA_EXCLAMATION_TRIANGLE;
  return {};
}

void outline_panel_cai::ui_tree_cai(float height)
{
  ImGui::BeginChild("##tree", ImVec2(0, height), ImGuiChildFlags_Borders);
  ImGui::PushStyleColor(ImGuiCol_Header, theme::k_button_hover);   // the selected row: blue ("what you edit"), FIXES D28
  auto&       doc = m_session.doc_cai();
  const auto& m   = doc.mission_cai();

  // step 0: a new selection (from the problems list or the inspector) scrolls into view,
  // and opens the Inspector (FIXES D3)
  if (!(doc.selected_cai() == m_seen_selection))
  {
    m_scroll_pending = true;
    if (doc.selected_cai().kind != item_kind::none && m_session.windows_cai() != nullptr
        && !m_session.windows_cai()->is_open_cai(designer_session_cai::k_inspector_id))
      m_session.windows_cai()->set_open_cai(designer_session_cai::k_inspector_id, true);
  }
  g_scroll_pending = &m_scroll_pending;
  g_fold           = m_fold;
  m_fold           = 0;
  bool open_inspector = false;
  g_open_inspector    = &open_inspector;
  g_inspector_closed  = m_session.windows_cai() != nullptr && !m_session.windows_cai()->is_open_cai(designer_session_cai::k_inspector_id);

  // step 1: the single items at the top, in two columns (FIXES D12)
  auto lmbda_single = [&](const char* label, item_kind kind) {
    const item_ref ref{ kind, "", "", 0 };
    if (!ops::matches_filter_cai(label, m_filter))
      return;
    ImGui::PushID(label);
    const bool selected = doc.selected_cai() == ref;
    // a framed button (FIXES D34, D42), drawn by hand so the text never moves:
    // light background + border; hovered: a light blue fill; selected: the blue fill and a darker border
    const ImVec2 p0      = ImGui::GetCursorScreenPos();
    const ImVec2 size    = ImVec2(ImGui::GetContentRegionAvail().x, ImGui::GetFrameHeight());
    const bool   clicked = ImGui::InvisibleButton("##row", size);
    const bool   hovered = ImGui::IsItemHovered();
    if (clicked)
    {
      doc.select_cai(ref);
      row_clicked_cai();
    }
    scroll_if_selected_cai(selected);
    auto*        dl      = ImGui::GetWindowDrawList();
    const ImVec2 p1      = ImVec2(p0.x + size.x, p0.y + size.y);
    const float  round   = ImGui::GetStyle().FrameRounding;
    const ImVec4 fill    = selected ? theme::k_button_hover : (hovered ? ImVec4(0.85f, 0.90f, 0.98f, 1.0f) : theme::k_input_bg);
    dl->AddRectFilled(p0, p1, ImGui::GetColorU32(fill), round);
    dl->AddRect(p0, p1, ImGui::GetColorU32(selected ? theme::k_button : ImGui::GetStyleColorVec4(ImGuiCol_Border)), round, 0, selected ? 2.0f : 1.0f);
    // icon and label on top, at the same place whatever the state
    const ImVec2 after = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos(ImVec2(p0.x + ImGui::GetStyle().FramePadding.x, p0.y + ImGui::GetStyle().FramePadding.y));
    // an optional item that is empty (variables, GPS options, scoring) has no icon (FIXES D52)
    const bool empty_optional = (kind == item_kind::variables && m.variables.empty()) || (kind == item_kind::gps && !m.flight_plan.gps)
                             || (kind == item_kind::scoring && !m.scoring) || (kind == item_kind::end_mission && !m.end_mission);
    const auto level          = mx::designer::item_severity_cai(m, doc.report_cai(), ref, false);
    if (empty_optional && !level)
      ImGui::TextUnformatted("   ");   // keeps the label in line with the others
    else
      ui_status_icon_cai(level);
    ImGui::SameLine();
    ImGui::TextUnformatted(label);
    ui_edit_hint_cai(selected);
    ImGui::SetCursorScreenPos(after);
    ImGui::Dummy(ImVec2(0, 0));
    ImGui::PopID();
  };
  if (ImGui::BeginTable("##top", 2, ImGuiTableFlags_SizingStretchSame))
  {
    // order by row (FIXES D35): Mission info, Briefer / Variables, GPS options / Scoring
    // build 48: the Start is the first row of the flight plan (not here)
    const std::pair<const char*, item_kind> k_top[] = { { "Mission info", item_kind::mission_info }, { "Briefer", item_kind::briefer },
                                                        { "Variables", item_kind::variables },       { "GPS, legs on the map", item_kind::gps },
                                                        { "Scoring", item_kind::scoring } };
    for (const auto& [label, kind] : k_top)
    {
      ImGui::TableNextColumn();
      lmbda_single(label, kind);
    }
    ImGui::EndTable();
  }

  // step 2: the sections
  ImGui::Separator();
  ui_legs_cai();
  ImGui::Separator();
  ui_triggers_cai();
  ImGui::Separator();
  ui_messages_cai();
  ImGui::Separator();
  ui_objects_cai();
  ImGui::Separator();
  ui_mission_instances_cai();
  ImGui::Separator();
  lmbda_single("End screens", item_kind::end_mission);

  g_scroll_pending  = nullptr;
  g_open_inspector  = nullptr;
  g_fold            = 0;
  m_scroll_pending  = false;
  m_seen_selection  = doc.selected_cai();
  ImGui::PopStyleColor();
  ImGui::EndChild();

  // a click on a row opens the Inspector (also on the row that was selected already);
  // build 54: and brings it in front with the focus, even when it was open behind others
  if (open_inspector && m_session.windows_cai() != nullptr && doc.selected_cai().kind != item_kind::none)
    m_session.windows_cai()->bring_front_cai(designer_session_cai::k_inspector_id);
}

namespace
{

// One tree row (see the file comment). Returns what was asked for (menu, drag, map icon).
// "open": nullptr for a leaf; otherwise the row is a tree node and *open tells if it is open.
// build 46: the row is  [status] [icon name] [chip icon] ........ [map] [⋮]
//   - map: on every row with a position; the ☰ menu button on every row that has a menu (fix3)
//   - ⋮ and right-click open the row menu (Add, Move up / down, Duplicate, Show on map, Delete)
//   - rows of a list that can move can be dragged onto another row of the same list
//   - Delete key: deletes the selected row when the outline has focus (Undo brings it back)
row_actions ui_row_cai(mx::designer::document_cai& doc, const item_ref& ref, const std::string& text, const char* chip,
                       row_buttons buttons, bool* open, bool force_open)
{
  row_actions out;
  const auto& m        = doc.mission_cai();
  const bool  selected = doc.selected_cai() == ref;
  ImGui::PushID((ref.leg + "|" + ref.id + "|" + std::to_string(static_cast<int>(ref.kind)) + "|" + std::to_string(ref.index)).c_str());

  // step 1: the node (full width, no visible label)
  ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_AllowOverlap;
  if (selected)
    flags |= ImGuiTreeNodeFlags_Selected;
  if (open == nullptr)
    flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
  if (force_open)
    ImGui::SetNextItemOpen(true);
  else if (open != nullptr && g_fold != 0)
    ImGui::SetNextItemOpen(g_fold > 0);
  else if (open != nullptr)
    ImGui::SetNextItemOpen(true, ImGuiCond_Once);   // legs start open (FIXES D31)
  const bool is_open = ImGui::TreeNodeEx("##node", flags);
  scroll_if_selected_cai(selected);
  // the click selects the row only when it is not on one of the row's buttons (build 42 fix3)
  const bool row_click   = ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen();
  const bool right_click = ImGui::IsItemClicked(ImGuiMouseButton_Right);
  const bool has_menu    = buttons.add || buttons.move || buttons.remove || buttons.duplicate || buttons.from_plane;

  // drag and drop: a row of a list that can move, onto another row of the same list
  if (buttons.move)
  {
    if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_None))
    {
      row_payload p{};
      p.kind  = static_cast<int>(ref.kind);
      p.index = ref.index;
      std::snprintf(p.leg, sizeof(p.leg), "%s", ref.leg.c_str());
      std::snprintf(p.id, sizeof(p.id), "%s", ref.id.c_str());
      ImGui::SetDragDropPayload(k_row_payload, &p, sizeof(p));
      ImGui::TextUnformatted(text.c_str());
      ImGui::TextColored(theme::k_text_dim, "Drop it on a row of the same list");
      ImGui::EndDragDropSource();
    }
    if (ImGui::BeginDragDropTarget())
    {
      if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload(k_row_payload); pl != nullptr && pl->DataSize == sizeof(row_payload))
      {
        const auto* p = static_cast<const row_payload*>(pl->Data);
        if (p->kind == static_cast<int>(ref.kind) && ref.leg == p->leg && ref.id != p->id)
          out.dropped_id = p->id;   // the caller moves it here
      }
      ImGui::EndDragDropTarget();
    }
  }
  bool       on_button = false;
  auto lmbda_note_button = [&] {
    if (ImGui::IsMouseHoveringRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax()))
      on_button = true;
  };
  if (open != nullptr)
    *open = is_open;

  // step 2: status, icon and name (the name gets all the room the two icons leave)
  const bool  show_menu_btn = has_menu;   // fix3: always visible (not only on hover / selection)
  const float side          = row_button_side_cai();
  const int   count         = (buttons.map ? 1 : 0) + (show_menu_btn ? 1 : 0);
  ImGui::SameLine();
  ui_status_icon_cai(mx::designer::item_severity_cai(m, doc.report_cai(), ref, ref.kind == item_kind::leg));
  ImGui::SameLine();
  {
    const char* chip_icon = chip_icon_cai(chip);
    const float chip_w    = chip_icon != nullptr ? ImGui::CalcTextSize(chip_icon).x + ImGui::GetStyle().ItemSpacing.x : 0.0f;
    const float room      = ImGui::GetContentRegionMax().x - ImGui::GetCursorPosX() - (side + ImGui::GetStyle().ItemSpacing.x) * static_cast<float>(count)
                       - chip_w - ImGui::GetStyle().ItemSpacing.x;
    ui_text_ellipsis_cai(text, room);   // keeps the icon + 10 characters; the whole name in a tooltip
    if (chip_icon != nullptr)
    {
      // the chip as a small icon ("target" -> flag), its word in the tooltip
      ImGui::SameLine();
      ImGui::TextColored(theme::k_text_dim, "%s", chip_icon);
      if (ImGui::IsItemHovered())
        ui_tooltip_cai(chip_tooltip_cai(chip));
    }
  }

  // step 3: map icon and ⋮, at the right edge
  if (count > 0)
  {
    ImGui::SameLine(ImGui::GetContentRegionMax().x - (side + ImGui::GetStyle().ItemSpacing.x) * static_cast<float>(count));
    if (buttons.map)
    {
      out.map = ui_icon_button_cai("##map", ICON_FA_MAP_MARKED_ALT);
      lmbda_note_button();
      if (ImGui::IsItemHovered())
        ui_tooltip_cai(ref.kind == item_kind::leg ? "Show this leg's target on the map" : "Show it on the map");
      if (show_menu_btn)
        ImGui::SameLine();
    }
    if (show_menu_btn)
    {
      if (ui_icon_button_cai("##menu", ICON_FA_BARS))   // fix3: a hamburger, about as wide as the map icon
        ImGui::OpenPopup("##row_menu");
      lmbda_note_button();
      if (ImGui::IsItemHovered())
        ui_tooltip_cai(buttons.from_plane ? "More: show on map, set from the plane (also a right-click on the row)"
                                          : "More: add, move, duplicate, delete (also a right-click on the row)");
    }
  }
  if (right_click && has_menu)
    ImGui::OpenPopup("##row_menu");

  // step 4: the row menu (the whole name at the top); fix1: at least 16 characters wide
  ImGui::SetNextWindowSizeConstraints(ImVec2(ImGui::GetFontSize() * 16.0f, 0.0f), ImVec2(FLT_MAX, FLT_MAX));
  if (ImGui::BeginPopup("##row_menu"))
  {
    ImGui::TextUnformatted(text.c_str());
    ImGui::Separator();
    if (buttons.add && ImGui::MenuItem(ICON_FA_PLUS "  Add a task, marker or instance..."))
      out.add = true;
    if (buttons.move)
    {
      if (ImGui::MenuItem(ICON_FA_ARROW_UP "  Move up"))
        out.up = true;
      if (ImGui::MenuItem(ICON_FA_ARROW_DOWN "  Move down"))
        out.down = true;
    }
    if (buttons.duplicate && ImGui::MenuItem(ICON_FA_CLONE "  Duplicate"))
      out.duplicate = true;
    if (buttons.map && ImGui::MenuItem(ICON_FA_MAP_MARKED_ALT "  Show on map"))
      out.map = true;
    if (buttons.from_plane && ImGui::MenuItem(ICON_FA_PLANE "  Set from the plane (position and heading)"))
      out.from_plane = true;
    if (buttons.remove)
    {
      ImGui::Separator();
      ImGui::PushStyleColor(ImGuiCol_Text, theme::k_error);
      if (ImGui::MenuItem(ICON_FA_TRASH "  Delete", "Del"))
        out.remove = true;
      ImGui::PopStyleColor();
    }
    ImGui::EndPopup();
  }

  // the Delete key on the selected row, when the outline has focus (not while typing)
  if (selected && buttons.remove && !ImGui::GetIO().WantTextInput && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) &&
      ImGui::IsKeyPressed(ImGuiKey_Delete, false))
    out.remove = true;

  if (row_click && !on_button)
  {
    doc.select_cai(ref);
    row_clicked_cai();
  }
  ImGui::PopID();
  return out;
}


// A short text for a marker: "marker 1  marker_q" or "ring 24  marker".
std::string marker_text_cai(const mm::marker& mk, std::size_t index)
{
  if (const auto* r = std::get_if<mm::marker_ring>(&mk.kind))
    return fmt::format(ICON_FA_FLAG "  ring of {}  {}", r->count, r->object);
  const auto* s = std::get_if<mm::marker_single>(&mk.kind);
  return fmt::format(ICON_FA_FLAG "  marker {}  {}", index + 1, s != nullptr ? s->object : std::string{});
}

} // namespace

// The legs, each with its tasks, markers and instances.
void outline_panel_cai::ui_legs_cai()
{
  auto&       doc   = m_session.doc_cai();
  const auto& m     = doc.mission_cai();
  const auto  plane = m_session.sim_cai().plane_cai();

  const auto& sel      = doc.selected_cai();
  const bool  in_legs  = m_scroll_pending
                      && (sel.kind == item_kind::start
                          || (!sel.leg.empty()
                              && (sel.kind == item_kind::leg || sel.kind == item_kind::task || sel.kind == item_kind::marker || sel.kind == item_kind::instance)));
  const auto  sec      = ui_section_cai("legs", "Flight plan: legs", m.flight_plan.legs.size(), "Add a leg (its target starts at the plane)",
                                        in_legs || !m_filter.empty(), section_open_cai("legs"));
  if (sec.add)
    doc.apply_cai("add leg", [&](mm::mission& mm_) {
      const auto id = ops::add_leg_cai(mm_, plane);
      m_session.after_new_leg_cai(mm_, id);
      doc.select_cai({ item_kind::leg, id, "", 0 });
    });
  if (!sec.open)
    return;
  std::size_t rows = m.flight_plan.legs.size() + 1;   // + the Start row (build 48)
  for (const auto& l : m.flight_plan.legs)
    rows += l.tasks.size() + l.markers.size() + l.instances.size() + 3;   // + the three group rows
  const section_body body("##legs_body", rows);

  // build 48: the Start: always the first row. It is not a leg: no drag (and nothing can be
  // dropped on it, so no leg can go above it), no delete or duplicate.
  {
    const std::string where = m.start.icao && !m.start.icao->empty()
                                ? *m.start.icao + (m.start.name && !m.start.name->empty() ? " - " + *m.start.name : std::string{})
                                : (m.start.lat == 0.0 && m.start.lon == 0.0 ? std::string("not set yet")
                                                                            : fmt::format("{:.4f}, {:.4f}", m.start.lat, m.start.lon));
    // build 62: a ! when its ramp may not suit the plane type (the map checks)
    const std::string start_text = std::string(ICON_FA_PLANE_DEPARTURE " Start  ") + where + ramp_warning_mark_cai(item_kind::start, "");
    if (ops::matches_filter_cai(start_text, m_filter))
    {
      row_buttons b;
      b.map        = true;
      b.from_plane = true;
      const auto act = ui_row_cai(doc, { item_kind::start, "", "", 0 }, start_text, nullptr, b, nullptr, false);
      if (act.map && m_session.show_point_on_map)
        m_session.show_point_on_map(m.start.lat, m.start.lon, "Start");
      if (act.from_plane)
        doc.apply_cai("start from the plane", [&](mm::mission& x) { ops::set_start_from_plane_cai(x, plane); });
    }
  }

  for (const auto& l : m.flight_plan.legs)
  {
    // step 1: does this leg (or one of its children) match the search?
    const std::string leg_text  = std::string(ICON_FA_ROUTE " ") + l.id + (l.title ? "  " + *l.title : std::string{}) + ramp_warning_mark_cai(item_kind::leg, l.id);   // build 62
    bool              child_hit = false;
    for (const auto& t : l.tasks)
      child_hit = child_hit || ops::matches_filter_cai(t.id, m_filter);
    for (const auto& in : l.instances)
      child_hit = child_hit || ops::matches_filter_cai(in.id, m_filter);
    if (!ops::matches_filter_cai(leg_text, m_filter) && !child_hit)
      continue;

    // step 2: the leg row
    const item_ref leg_ref{ item_kind::leg, l.id, "", 0 };
    bool           open = false;
    // a new selection inside this leg opens it
    const bool child_selected = m_scroll_pending && doc.selected_cai().leg == l.id && doc.selected_cai().kind != item_kind::leg;
    const auto     act  = ui_row_cai(doc, leg_ref, leg_text, l.hidden.value_or(false) ? "hidden" : nullptr, { true, true, true, true, true }, &open,
                                     !m_filter.empty() || child_selected);
    const std::string leg_id = l.id;   // the leg may move or go away below
    if (act.map && m_session.show_leg_on_map)
      m_session.show_leg_on_map(leg_id);
    if (act.add)
      ImGui::OpenPopup(("##add_to_" + leg_id).c_str());
    if (act.duplicate)
      doc.apply_cai("duplicate leg", [&](mm::mission& x) {
        const auto id = ops::duplicate_leg_cai(x, leg_id);
        doc.select_cai({ item_kind::leg, id, "", 0 });
      });
    if (!act.dropped_id.empty())
    {
      // build 46: a leg dragged onto this one takes its place
      const auto steps = drop_steps_cai(m.flight_plan.legs, [](const mm::leg& x) { return x.id; }, act.dropped_id, leg_id);
      const auto moved = act.dropped_id;
      doc.apply_cai("move leg", [&](mm::mission& x) {
        for (int k = 0; k < std::abs(steps); ++k)
          ops::move_leg_cai(x, moved, steps > 0 ? +1 : -1);
      });
    }
    if (act.up)
      doc.apply_cai("move leg up", [&](mm::mission& x) { ops::move_leg_cai(x, leg_id, -1); });
    if (act.down)
      doc.apply_cai("move leg down", [&](mm::mission& x) { ops::move_leg_cai(x, leg_id, +1); });
    if (act.duplicate || !act.dropped_id.empty())
    {
      if (open)
        ImGui::TreePop();
      break;   // the list changed: draw it again next frame
    }
    if (act.remove)
    {
      doc.apply_cai("delete leg", [&](mm::mission& x) { ops::delete_leg_cai(x, leg_id); });
      if (open)
        ImGui::TreePop();
      break;   // the list changed: draw it again next frame
    }

    // step 3: the add menu for this leg
    if (ImGui::BeginPopup(("##add_to_" + leg_id).c_str()))
    {
      const std::string first_object_id = m.objects.empty() ? std::string{} : m.objects.front().id;
      if (ImGui::MenuItem(ICON_FA_MAP_MARKER_ALT "  Task: location"))
        doc.apply_cai("add task", [&](mm::mission& x) {
          doc.select_cai({ item_kind::task, leg_id, ops::add_task_cai(x, leg_id, ops::new_task_kind::location, plane), 0 });
        });
      if (ImGui::MenuItem(ICON_FA_HELICOPTER "  Task: land or hover"))
        doc.apply_cai("add task", [&](mm::mission& x) {
          doc.select_cai({ item_kind::task, leg_id, ops::add_task_cai(x, leg_id, ops::new_task_kind::land_hover, plane), 0 });
        });
      if (ImGui::MenuItem(ICON_FA_FLAG "  Marker (at the leg target)"))
        doc.apply_cai("add marker", [&](mm::mission& x) { ops::add_marker_cai(x, leg_id, ops::ensure_marker_object_cai(x)); });
      if (ImGui::MenuItem(ICON_FA_CUBE "  Instance (at the leg target)"))
        doc.apply_cai("add instance", [&](mm::mission& x) {
          doc.select_cai({ item_kind::instance, leg_id, ops::add_instance_cai(x, leg_id, first_object_id, plane), 0 });
        });
      ImGui::EndPopup();
    }

    if (!open)
      continue;

    // step 4: tasks, markers, instances, each group with its own "+" (FIXES D31)
    const std::string first_object = m.objects.empty() ? std::string{} : m.objects.front().id;
    auto lmbda_group = [&](const char* gid, const char* title, std::size_t count, const char* tip) {
      ImGui::PushID(gid);
      ImGui::Indent(ImGui::GetFontSize() * 0.6f);
      ImGui::AlignTextToFramePadding();
      ImGui::TextColored(theme::k_text_dim, "%s (%zu)", title, count);
      ImGui::SameLine(ImGui::GetContentRegionMax().x - (ImGui::GetFontSize() + 8.0f));
      const bool add = ui_icon_button_cai("##add", ICON_FA_PLUS);
      if (ImGui::IsItemHovered())
        ui_tooltip_cai(tip);
      ImGui::Unindent(ImGui::GetFontSize() * 0.6f);
      ImGui::PopID();
      return add;
    };
    bool changed = false;
    if (lmbda_group("tasks", "Tasks", l.tasks.size(), "Add a task (location or land / hover)"))
      ImGui::OpenPopup(("##add_task_to_" + leg_id).c_str());
    if (ImGui::BeginPopup(("##add_task_to_" + leg_id).c_str()))
    {
      if (ImGui::MenuItem(ICON_FA_MAP_MARKER_ALT "  location: be inside an area"))
        doc.apply_cai("add task", [&](mm::mission& x) {
          doc.select_cai({ item_kind::task, leg_id, ops::add_task_cai(x, leg_id, ops::new_task_kind::location, plane), 0 });
        });
      if (ImGui::MenuItem(ICON_FA_HELICOPTER "  land or hover"))
        doc.apply_cai("add task", [&](mm::mission& x) {
          doc.select_cai({ item_kind::task, leg_id, ops::add_task_cai(x, leg_id, ops::new_task_kind::land_hover, plane), 0 });
        });
      ImGui::EndPopup();
    }
    for (const auto& t : l.tasks)
    {
      if (!ops::matches_filter_cai(t.id, m_filter) && !ops::matches_filter_cai(leg_text, m_filter))
        continue;
      const std::string task_id = t.id;
      // the type as an icon, "target" as a chip (FIXES D46)
      const std::string row_text = std::string(std::holds_alternative<mm::task_land_hover>(t.kind) ? ICON_FA_HELICOPTER : ICON_FA_MAP_MARKER_ALT) + "  " + task_id;
      const item_ref    task_ref{ item_kind::task, leg_id, task_id, 0 };
      const auto        task_pos = ops::item_position_cai(m, task_ref);   // build 42: a map icon when it has a position
      const auto        a = ui_row_cai(doc, task_ref, row_text, l.target.task == task_id ? "target" : nullptr, { false, true, true, task_pos.has_value(), true },
                                       nullptr, false);
      if (a.map && task_pos && m_session.show_point_on_map)
        m_session.show_point_on_map(task_pos->first, task_pos->second, leg_id + " / " + task_id);
      if (a.up)
        doc.apply_cai("move task up", [&](mm::mission& x) { ops::move_task_cai(x, leg_id, task_id, -1); });
      if (a.down)
        doc.apply_cai("move task down", [&](mm::mission& x) { ops::move_task_cai(x, leg_id, task_id, +1); });
      if (a.remove)
        doc.apply_cai("delete task", [&](mm::mission& x) { ops::delete_task_cai(x, leg_id, task_id); });
      if (a.duplicate)
        doc.apply_cai("duplicate task", [&](mm::mission& x) {
          const auto id = ops::duplicate_task_cai(x, leg_id, task_id);
          doc.select_cai({ item_kind::task, leg_id, id, 0 });
        });
      if (!a.dropped_id.empty())
      {
        const auto steps = drop_steps_cai(l.tasks, [](const mm::task& x) { return x.id; }, a.dropped_id, task_id);
        const auto moved = a.dropped_id;
        doc.apply_cai("move task", [&](mm::mission& x) {
          for (int k = 0; k < std::abs(steps); ++k)
            ops::move_task_cai(x, leg_id, moved, steps > 0 ? +1 : -1);
        });
      }
      if (a.up || a.down || a.remove || a.duplicate || !a.dropped_id.empty())
      {
        changed = true;
        break;
      }
    }
    if (!changed && lmbda_group("markers", ICON_FA_FLAG "  Markers", l.markers.size(),
                                "Add a marker (at the leg target).\nMarkers guide the pilot; the pilot can hide them all."))
    {
      doc.apply_cai("add marker", [&](mm::mission& x) { ops::add_marker_cai(x, leg_id, ops::ensure_marker_object_cai(x)); });
      changed = true;
    }
    for (std::size_t i = 0; !changed && i < l.markers.size(); ++i)
    {
      const item_ref mk_ref{ item_kind::marker, leg_id, "", i };
      const auto     mk_pos = ops::item_position_cai(m, mk_ref);   // build 42
      const auto a = ui_row_cai(doc, mk_ref, marker_text_cai(l.markers[i], i), nullptr, { false, false, true, mk_pos.has_value(), true }, nullptr, false);
      if (a.map && mk_pos && m_session.show_point_on_map)
        m_session.show_point_on_map(mk_pos->first, mk_pos->second, leg_id + " / marker " + std::to_string(i + 1));
      if (a.remove)
      {
        doc.apply_cai("delete marker", [&](mm::mission& x) { ops::delete_marker_cai(x, leg_id, i); });
        changed = true;
      }
      else if (a.duplicate)
      {
        doc.apply_cai("duplicate marker", [&](mm::mission& x) { ops::duplicate_marker_cai(x, leg_id, i); });
        doc.select_cai({ item_kind::marker, leg_id, "", i + 1 });
        changed = true;
      }
    }
    if (!changed && lmbda_group("instances", ICON_FA_CUBE "  Scenery Instances", l.instances.size(),
                                "Add a scenery instance (at the leg target).\nScenery: always shown while the leg runs (tents, cars, people)."))
    {
      doc.apply_cai("add instance", [&](mm::mission& x) {
        doc.select_cai({ item_kind::instance, leg_id, ops::add_instance_cai(x, leg_id, first_object, plane), 0 });
      });
      changed = true;
    }
    for (std::size_t i = 0; !changed && i < l.instances.size(); ++i)
    {
      const std::string inst_id = l.instances[i].id;
      const item_ref    in_ref{ item_kind::instance, leg_id, inst_id, 0 };
      const auto        in_pos = ops::item_position_cai(m, in_ref);   // build 42
      const auto        a = ui_row_cai(doc, in_ref, ICON_FA_CUBE "  " + inst_id + "  " + l.instances[i].object, nullptr,
                                       { false, false, true, in_pos.has_value() }, nullptr, false);
      if (a.map && in_pos && m_session.show_point_on_map)
        m_session.show_point_on_map(in_pos->first, in_pos->second, leg_id + " / " + inst_id);
      if (a.remove)
      {
        doc.apply_cai("delete instance", [&](mm::mission& x) { ops::delete_instance_cai(x, leg_id, inst_id); });
        changed = true;
      }
    }
    ImGui::TreePop();
    if (changed)
      break;
  }
}

// The standalone triggers.
void outline_panel_cai::ui_triggers_cai()
{
  auto&       doc   = m_session.doc_cai();
  const auto& m     = doc.mission_cai();
  const auto  plane = m_session.sim_cai().plane_cai();

  const auto sec = ui_section_cai("triggers", "Triggers", m.triggers.size(), "Add a trigger (a 50 m circle around the plane)",
                                  (m_scroll_pending && doc.selected_cai().kind == item_kind::trigger) || !m_filter.empty(),
                                  section_open_cai("triggers"));
  if (sec.add)
    doc.apply_cai("add trigger", [&](mm::mission& x) { doc.select_cai({ item_kind::trigger, "", ops::add_trigger_cai(x, plane), 0 }); });
  if (!sec.open)
    return;
  const section_body body("##triggers_body", m.triggers.size());

  for (const auto& t : m.triggers)
  {
    if (!ops::matches_filter_cai(t.id, m_filter))
      continue;
    const std::string id = t.id;
    const item_ref    tr_ref{ item_kind::trigger, "", id, 0 };
    const auto        tr_pos = ops::item_position_cai(m, tr_ref);   // build 42
    const auto        a  = ui_row_cai(doc, tr_ref, id, nullptr, { false, true, true, tr_pos.has_value() }, nullptr, false);
    if (a.map && tr_pos && m_session.show_point_on_map)
      m_session.show_point_on_map(tr_pos->first, tr_pos->second, "trigger " + id);
    if (a.up)
      doc.apply_cai("move trigger up", [&](mm::mission& x) { ops::move_trigger_cai(x, id, -1); });
    if (a.down)
      doc.apply_cai("move trigger down", [&](mm::mission& x) { ops::move_trigger_cai(x, id, +1); });
    if (a.remove)
      doc.apply_cai("delete trigger", [&](mm::mission& x) { ops::delete_trigger_cai(x, id); });
    if (!a.dropped_id.empty())
    {
      const auto steps = drop_steps_cai(m.triggers, [](const mm::trigger& x) { return x.id; }, a.dropped_id, id);
      const auto moved = a.dropped_id;
      doc.apply_cai("move trigger", [&](mm::mission& x) {
        for (int k = 0; k < std::abs(steps); ++k)
          ops::move_trigger_cai(x, moved, steps > 0 ? +1 : -1);
      });
    }
    if (a.up || a.down || a.remove || !a.dropped_id.empty())
      break;
  }
}

// The messages.
void outline_panel_cai::ui_messages_cai()
{
  auto&       doc = m_session.doc_cai();
  const auto& m   = doc.mission_cai();

  const auto sec = ui_section_cai("messages", "Messages", m.messages.size(), "Add a message",
                                  (m_scroll_pending && doc.selected_cai().kind == item_kind::message) || !m_filter.empty(),
                                  section_open_cai("messages"));
  if (sec.add)
    doc.apply_cai("add message", [&](mm::mission& x) { doc.select_cai({ item_kind::message, "", ops::add_message_cai(x), 0 }); });
  if (!sec.open)
    return;
  const section_body body("##messages_body", m.messages.size());

  for (const auto& msg : m.messages)
  {
    if (!ops::matches_filter_cai(msg.id, m_filter))
      continue;
    const std::string id = msg.id;
    const auto        a  = ui_row_cai(doc, { item_kind::message, "", id, 0 }, id, msg.sound ? "sound" : nullptr, { false, false, true }, nullptr, false);
    if (a.remove)
    {
      doc.apply_cai("delete message", [&](mm::mission& x) { ops::delete_message_cai(x, id); });
      break;
    }
  }
}

// The 3D object files.
void outline_panel_cai::ui_objects_cai()
{
  auto&       doc = m_session.doc_cai();
  const auto& m   = doc.mission_cai();

  const auto sec = ui_section_cai("objects", "3D objects", m.objects.size(), "Add a 3D object file",
                                  (m_scroll_pending && doc.selected_cai().kind == item_kind::object) || !m_filter.empty(),
                                  section_open_cai("objects"));
  if (sec.add)
    doc.apply_cai("add 3D object", [&](mm::mission& x) { doc.select_cai({ item_kind::object, "", ops::add_object_cai(x), 0 }); });
  if (!sec.open)
    return;
  const section_body body("##objects_body", m.objects.size());

  for (const auto& o : m.objects)
  {
    if (!ops::matches_filter_cai(o.id + " " + o.file, m_filter))
      continue;
    const std::string id = o.id;
    const auto        a  = ui_row_cai(doc, { item_kind::object, "", id, 0 }, id + "  " + o.file, nullptr, { false, false, true }, nullptr, false);
    if (a.remove)
    {
      doc.apply_cai("delete 3D object", [&](mm::mission& x) { ops::delete_object_cai(x, id); });
      break;
    }
  }
}

// The mission-level instances (they stay for the whole mission).
void outline_panel_cai::ui_mission_instances_cai()
{
  auto&       doc   = m_session.doc_cai();
  const auto& m     = doc.mission_cai();
  const auto  plane = m_session.sim_cai().plane_cai();

  const auto sec = ui_section_cai("instances", ICON_FA_CUBE "  Scenery Instances (whole mission)", m.instances.size(),
                                  "Add an instance at the plane (it stays for the whole mission)",
                                  (m_scroll_pending && doc.selected_cai().kind == item_kind::instance && doc.selected_cai().leg.empty())
                                    || !m_filter.empty(),
                                  section_open_cai("instances"));
  if (sec.add)
  {
    const std::string first_object = m.objects.empty() ? std::string{} : m.objects.front().id;
    doc.apply_cai("add instance", [&](mm::mission& x) {
      doc.select_cai({ item_kind::instance, "", ops::add_instance_cai(x, "", first_object, plane), 0 });
    });
  }
  if (!sec.open)
    return;
  const section_body body("##instances_body", m.instances.size());

  for (const auto& in : m.instances)
  {
    if (!ops::matches_filter_cai(in.id, m_filter))
      continue;
    const std::string id = in.id;
    const auto        a  = ui_row_cai(doc, { item_kind::instance, "", id, 0 }, ICON_FA_CUBE "  " + id + "  " + in.object, nullptr, { false, false, true }, nullptr, false);
    if (a.remove)
    {
      doc.apply_cai("delete instance", [&](mm::mission& x) { ops::delete_instance_cai(x, "", id); });
      break;
    }
  }
}

// The problems: badges, then a scrollable list. Click = select the item; copy button.
void outline_panel_cai::ui_problems_cai(float height)
{
  auto&       doc    = m_session.doc_cai();
  const auto& report = doc.report_cai();

  // step 1: the header with the counts
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Problems");
  ImGui::SameLine();
  // shorter / taller, right after the title (FIXES D57)
  {
    auto& size = m_session.settings_cai().designer_problems_size;
    if (ui_icon_button_cai("##shorter", ICON_FA_CHEVRON_DOWN, theme::k_button, false, size > 0))
      --size;
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
      ui_tooltip_cai("A shorter problems list (more room for the tree)");
    ImGui::SameLine(0.0f, 2.0f);   // the two buttons side by side
    if (ui_icon_button_cai("##taller", ICON_FA_CHEVRON_UP, theme::k_button, false, size < 2))
      ++size;
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
      ui_tooltip_cai("A taller problems list");
    ImGui::SameLine();
  }
  ui_badge_cai(fmt::format(ICON_FA_TIMES_CIRCLE " {} errors", report.error_count()).c_str(), report.error_count() > 0 ? theme::k_error : theme::k_saved);
  ImGui::SameLine();
  ui_badge_cai(fmt::format(ICON_FA_EXCLAMATION_TRIANGLE " {} warnings", report.warning_count()).c_str(), theme::k_warn_yellow, theme::k_text_on_warn);
  ImGui::SameLine();
  ui_badge_cai(fmt::format(ICON_FA_DOT_CIRCLE " {} to fill in", report.info_count()).c_str(), theme::k_button_off);
  ImGui::SameLine();
  ui_help_marker_cai("Errors stop the mission from starting; warnings do not.\n"
                     "Grey: something is not filled in yet (never blocks).\n"
                     "Click a problem to select its item. The copy button copies the text\n"
                     "(handy for an editor or an LLM).");

  // step 2: the list
  ImGui::BeginChild("##problems", ImVec2(0, height - ImGui::GetFrameHeightWithSpacing()), ImGuiChildFlags_Borders);
  if (report.results.empty())
    ImGui::TextColored(theme::k_saved_text, ICON_FA_CHECK " No problems, nothing to fill in");

  const float side = ImGui::GetFontSize() + 8.0f;
  for (std::size_t i = 0; i < report.results.size(); ++i)
  {
    const auto& r = report.results[i];
    ImGui::PushID(static_cast<int>(i));
    // the message first (wrapped, up to two lines), the path after it in grey (FIXES D45)
    const std::string line = r.text + "  (" + r.path + ")";
    const ImVec2      top  = ImGui::GetCursorPos();
    ImGui::TextColored(severity_color_cai(r.level), "%s", severity_icon_cai(r.level));
    ImGui::SameLine();
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(ImGui::GetContentRegionMax().x - side - ImGui::GetStyle().ItemSpacing.x);
    ImGui::TextWrapped("%s", r.text.c_str());
    ImGui::TextColored(theme::k_text_dim, "%s", r.path.c_str());
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    const ImVec2 bottom = ImGui::GetCursorPos();
    if (ImGui::IsItemHovered())
      ui_tooltip_cai((line + "\nClick: select the item").c_str());
    if (ImGui::IsItemClicked())
      doc.select_cai(mx::designer::item_for_path_cai(doc.mission_cai(), r.path));
    // the copy button at the right of the first line
    ImGui::SetCursorPos(ImVec2(ImGui::GetContentRegionMax().x - side, top.y));
    if (ui_icon_button_cai("##copy", ICON_FA_COPY, theme::k_button, false, can_copy_cai()))
      copy_cai(line);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
      ui_tooltip_cai(can_copy_cai() ? "Copy this problem" : ("Copying needs " + copy_needs_cai()).c_str());
    ImGui::SetCursorPos(bottom);
    ImGui::Separator();
    ImGui::PopID();
  }
  ImGui::EndChild();
}

// The status strip: unsaved (orange, Save / Discard), saved (green), or the last action.
void outline_panel_cai::ui_status_cai()
{
  auto&             doc    = m_session.doc_cai();
  const std::string status = m_session.status_cai();
  const float       btn_w  = 80.0f;
  // build 37: while a popup is open (Save as, Discard, ...) it has the buttons: none here (FIXES D79)
  const bool        popup  = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
  const bool        btns   = doc.is_dirty_cai() && !popup;
  const float       clock  = ui_clock_text_cai(true) + ImGui::GetStyle().ItemSpacing.x;   // build 79: PC and sim time at the end
  const float       strip  = ImGui::GetContentRegionAvail().x - clock - (btns ? (btn_w + ImGui::GetStyle().ItemSpacing.x) * 2.0f : 0.0f);

  // step 1: the strip
  if (!status.empty())
    ui_status_strip_cai(status, m_session.status_is_error_cai() ? theme::k_error : theme::k_button, theme::k_text_on_color, strip);
  else if (doc.is_dirty_cai() && popup)
    ui_status_strip_cai("Waiting for the open window", theme::k_changed, theme::k_text_on_color, strip);
  else if (doc.is_dirty_cai())
    ui_status_strip_cai(doc.file_cai().empty() ? "New mission, not saved yet" : "Not saved yet", theme::k_changed, theme::k_text_on_color, strip);
  else
    ui_status_strip_cai(ICON_FA_CHECK "  Saved", theme::k_saved, theme::k_text_on_color, strip);

  // step 2: Save / Discard when there are changes
  if (btns)
  {
    ImGui::SameLine();
    if (ui_color_button_cai(ICON_FA_SAVE " Save", ImVec2(btn_w, ImGui::GetItemRectSize().y), theme::k_saved))
      m_session.save_cai();
    ImGui::SameLine();
    if (ui_button_cai(ICON_FA_UNDO " Discard", ImVec2(btn_w, ImGui::GetItemRectSize().y), !doc.file_cai().empty()))
      m_session.request_discard_cai();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
      ui_tooltip_cai(doc.file_cai().empty() ? "A new mission has no saved file to go back to" : "Go back to the saved file");
  }

  // step 3 (build 79): the clocks
  ImGui::SameLine();
  ImGui::AlignTextToFramePadding();
  ui_clock_text_cai();
}

} // namespace mx::ui
