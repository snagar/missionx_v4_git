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

#include <optional>
#include <variant>

#include <IconsFontAwesome5.h>
#include <fmt/format.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include "core/activation/features.hpp"
#include "core/designer/edit_ops.hpp"
#include "ui/common/clipboard.hpp"
#include "ui/common/severity_style.hpp"
#include "ui/common/theme.hpp"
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
  bool add{ false };
  bool up{ false };
  bool down{ false };
  bool remove{ false };
};

// Which buttons a row offers.
struct row_buttons
{
  bool add{ false };
  bool move{ false };
  bool remove{ false };
};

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
bool  g_inspector_closed = false;

// A click on a row: the Inspector opens (also when the row was selected already).
void row_clicked_cai()
{
  if (g_open_inspector != nullptr)
    *g_open_inspector = true;
}

// The pencil hint on the selected row while the Inspector is closed.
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
  // step 0: the Designer is a Pro feature
  if (!mx::activation::has_feature_cai(mx::activation::feature::designer))
  {
    ui_wrapped_text_cai("The Designer is a Pro feature. Activate the Pro features with a Pro activation code to use it.");
    return;
  }
  m_session.open_last_cai();
  m_session.ui_shortcuts_cai();

  // step 1: toolbar and search
  ui_toolbar_cai();
  ImGui::SetNextItemWidth(-1.0f);
  ImGui::InputTextWithHint("##search", ICON_FA_SEARCH "  Search ids and titles", &m_filter);

  // step 2: the tree and the problems share the height above the status strip
  const float status_h   = ImGui::GetFrameHeightWithSpacing() * 1.6f;
  const float problems_h = ImGui::GetTextLineHeightWithSpacing() * 7.0f;
  const float tree_h     = ImGui::GetContentRegionAvail().y - status_h - problems_h - ImGui::GetStyle().ItemSpacing.y * 2.0f;
  ui_tree_cai(tree_h > 80.0f ? tree_h : 80.0f);
  ui_problems_cai(problems_h);
  ui_status_cai();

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
  if (ui_icon_button_cai("##save", ICON_FA_SAVE, theme::k_button, false, doc.is_dirty_cai() || doc.file_cai().empty()))
    m_session.save_cai();
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Save");
  ImGui::SameLine();
  if (ui_icon_button_cai("##saveas", ICON_FA_COPY))
    m_session.request_save_as_cai();
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Save as (a new folder in the missions folder)");

  ImGui::SameLine(0.0f, 16.0f);
  if (ui_icon_button_cai("##undo", ICON_FA_UNDO, theme::k_button, false, doc.can_undo_cai()))
    doc.undo_cai();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(doc.can_undo_cai() ? ("Undo: " + doc.undo_label_cai()).c_str() : "Nothing to undo");
  ImGui::SameLine();
  if (ui_icon_button_cai("##redo", ICON_FA_REDO, theme::k_button, false, doc.can_redo_cai()))
    doc.redo_cai();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(doc.can_redo_cai() ? ("Redo: " + doc.redo_label_cai()).c_str() : "Nothing to redo");

  // Reload (was in the tools window, FIXES D1)
  ImGui::SameLine();
  if (ui_icon_button_cai("##reload", ICON_FA_SYNC_ALT, theme::k_button, false, !doc.file_cai().empty()))
  {
    if (doc.is_dirty_cai())
      m_session.request_discard_cai();
    else
      m_session.open_cai(doc.file_cai());
  }
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(doc.file_cai().empty() ? "A new mission has no file yet" : "Reload the file (picks up edits made in a text editor)");

  // Test fly / Stop
  if (auto* flight = m_session.flight_cai())
  {
    ImGui::SameLine(0.0f, 16.0f);
    const bool flying = flight->runner_cai() != nullptr && !flight->runner_cai()->is_finished_cai();
    if (!flying)
    {
      const bool ok = !doc.report_cai().has_errors();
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
  const float side = ImGui::GetFontSize() + 8.0f;
  ImGui::SameLine(ImGui::GetContentRegionMax().x - (side + ImGui::GetStyle().ItemSpacing.x) * 2.0f);
  if (ui_icon_button_cai("##settings", ICON_FA_COG))
    ImGui::OpenPopup("##designer_settings");
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Settings: units, text size");
  ImGui::SameLine();
  if (ui_icon_button_cai("##windows", ICON_FA_WINDOW_RESTORE, theme::k_button, false, m_session.windows_cai() != nullptr))
    ImGui::OpenPopup("##designer_windows");
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Open or close the other windows");

  if (ImGui::BeginPopup("##designer_settings"))
  {
    auto& settings = m_session.settings_cai();
    ImGui::TextUnformatted("Units");
    if (ImGui::RadioButton("metric (m)", settings.units == mx::settings::unit_system::metric))
      settings.units = mx::settings::unit_system::metric;
    ImGui::SameLine();
    if (ImGui::RadioButton("imperial (ft)", settings.units == mx::settings::unit_system::imperial))
      settings.units = mx::settings::unit_system::imperial;
    ImGui::TextUnformatted("Text size");
    ui_text_size_combo_cai("##text_size", settings.text_size);
    ImGui::EndPopup();
  }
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
    // a framed button (FIXES D34): light background and a border; selected = the selection colour
    const ImVec2 p0   = ImGui::GetCursorScreenPos();
    const ImVec2 size = ImVec2(ImGui::GetContentRegionAvail().x, ImGui::GetFrameHeight());
    auto*        dl   = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p0, ImVec2(p0.x + size.x, p0.y + size.y), ImGui::GetColorU32(theme::k_input_bg), ImGui::GetStyle().FrameRounding);
    dl->AddRect(p0, ImVec2(p0.x + size.x, p0.y + size.y), ImGui::GetColorU32(ImGuiCol_Border), ImGui::GetStyle().FrameRounding);
    ImGui::AlignTextToFramePadding();
    if (ImGui::Selectable("##row", selected, ImGuiSelectableFlags_AllowOverlap, size))
    {
      doc.select_cai(ref);
      row_clicked_cai();
    }
    scroll_if_selected_cai(selected);
    ImGui::SameLine(0.0f, 0.0f);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() - size.x + ImGui::GetStyle().FramePadding.x);
    ui_status_icon_cai(mx::designer::item_severity_cai(m, doc.report_cai(), ref, false));
    ImGui::SameLine();
    ImGui::TextUnformatted(label);
    ui_edit_hint_cai(selected);
    ImGui::PopID();
  };
  if (ImGui::BeginTable("##top", 2, ImGuiTableFlags_SizingStretchSame))
  {
    // order by row (FIXES D35): Mission info, Start / Briefer, Variables / GPS options, Scoring
    const std::pair<const char*, item_kind> k_top[] = { { "Mission info", item_kind::mission_info }, { "Start", item_kind::start },
                                                        { "Briefer", item_kind::briefer },           { "Variables", item_kind::variables },
                                                        { "GPS options", item_kind::gps },           { "Scoring", item_kind::scoring } };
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
  m_scroll_pending  = false;
  m_seen_selection  = doc.selected_cai();
  ImGui::PopStyleColor();
  ImGui::EndChild();

  // a click on a row opens the Inspector (also on the row that was selected already)
  if (open_inspector && m_session.windows_cai() != nullptr && doc.selected_cai().kind != item_kind::none)
    m_session.windows_cai()->set_open_cai(designer_session_cai::k_inspector_id, true);
}

namespace
{

// One tree row (see the file comment). Returns which row buttons were pressed.
// "open": nullptr for a leaf; otherwise the row is a tree node and *open tells if it is open.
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
  else if (open != nullptr)
    ImGui::SetNextItemOpen(true, ImGuiCond_Once);   // legs start open (FIXES D31)
  const bool is_open = ImGui::TreeNodeEx("##node", flags);
  scroll_if_selected_cai(selected);
  if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
  {
    doc.select_cai(ref);
    row_clicked_cai();
  }
  if (open != nullptr)
    *open = is_open;

  // step 2: icon and text
  ImGui::SameLine();
  ui_status_icon_cai(mx::designer::item_severity_cai(m, doc.report_cai(), ref, ref.kind == item_kind::leg));
  ImGui::SameLine();
  ImGui::TextUnformatted(text.c_str());
  if (chip != nullptr)
  {
    ImGui::SameLine();
    ui_badge_cai(chip, theme::k_text_dim);
  }
  ui_edit_hint_cai(selected);

  // step 3: buttons on the selected row
  if (selected && (buttons.add || buttons.move || buttons.remove))
  {
    const float side  = ImGui::GetFontSize() + 8.0f;
    const int   count = (buttons.add ? 1 : 0) + (buttons.move ? 2 : 0) + (buttons.remove ? 1 : 0);
    ImGui::SameLine(ImGui::GetContentRegionMax().x - (side + ImGui::GetStyle().ItemSpacing.x) * static_cast<float>(count));
    if (buttons.add)
    {
      out.add = ui_icon_button_cai("##add", ICON_FA_PLUS);
      if (ImGui::IsItemHovered())
        ui_tooltip_cai("Add a task, marker or instance to this leg");
      ImGui::SameLine();
    }
    if (buttons.move)
    {
      out.up = ui_icon_button_cai("##up", ICON_FA_ARROW_UP);
      if (ImGui::IsItemHovered())
        ui_tooltip_cai("Move up");
      ImGui::SameLine();
      out.down = ui_icon_button_cai("##down", ICON_FA_ARROW_DOWN);
      if (ImGui::IsItemHovered())
        ui_tooltip_cai("Move down");
      ImGui::SameLine();
    }
    if (buttons.remove)
    {
      out.remove = ui_icon_button_cai("##remove", ICON_FA_TRASH, theme::k_error);
      if (ImGui::IsItemHovered())
        ui_tooltip_cai("Delete (Undo brings it back)");
    }
  }
  ImGui::PopID();
  return out;
}

// A short name for a task's type.
const char* task_type_cai(const mm::task& t)
{
  return std::holds_alternative<mm::task_land_hover>(t.kind) ? "land_hover" : "location";
}

// A short text for a marker: "marker 1  marker_q" or "ring 24  marker".
std::string marker_text_cai(const mm::marker& mk, std::size_t index)
{
  if (const auto* r = std::get_if<mm::marker_ring>(&mk.kind))
    return fmt::format("ring {}  {}", r->count, r->object);
  const auto* s = std::get_if<mm::marker_single>(&mk.kind);
  return fmt::format("marker {}  {}", index + 1, s != nullptr ? s->object : std::string{});
}

} // namespace

// The legs, each with its tasks, markers and instances.
void outline_panel_cai::ui_legs_cai()
{
  auto&       doc   = m_session.doc_cai();
  const auto& m     = doc.mission_cai();
  const auto  plane = m_session.sim_cai().plane_cai();

  const auto& sel      = doc.selected_cai();
  const bool  in_legs  = m_scroll_pending && !sel.leg.empty()
                      && (sel.kind == item_kind::leg || sel.kind == item_kind::task || sel.kind == item_kind::marker || sel.kind == item_kind::instance);
  const auto  sec      = ui_section_cai("legs", "Flight plan: legs", m.flight_plan.legs.size(), "Add a leg (its target starts at the plane)",
                                        in_legs || !m_filter.empty(), section_open_cai("legs"));
  if (sec.add)
    doc.apply_cai("add leg", [&](mm::mission& mm_) { doc.select_cai({ item_kind::leg, ops::add_leg_cai(mm_, plane), "", 0 }); });
  if (!sec.open)
    return;
  std::size_t rows = m.flight_plan.legs.size();
  for (const auto& l : m.flight_plan.legs)
    rows += l.tasks.size() + l.markers.size() + l.instances.size() + 3;   // + the three group rows
  const section_body body("##legs_body", rows);

  for (const auto& l : m.flight_plan.legs)
  {
    // step 1: does this leg (or one of its children) match the search?
    const std::string leg_text  = l.id + (l.title ? "  " + *l.title : std::string{});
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
    const auto     act  = ui_row_cai(doc, leg_ref, leg_text, l.hidden.value_or(false) ? "hidden" : nullptr, { true, true, true }, &open,
                                     !m_filter.empty() || child_selected);
    const std::string leg_id = l.id;   // the leg may move or go away below
    if (act.add)
      ImGui::OpenPopup(("##add_to_" + leg_id).c_str());
    if (act.up)
      doc.apply_cai("move leg up", [&](mm::mission& x) { ops::move_leg_cai(x, leg_id, -1); });
    if (act.down)
      doc.apply_cai("move leg down", [&](mm::mission& x) { ops::move_leg_cai(x, leg_id, +1); });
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
        doc.apply_cai("add marker", [&](mm::mission& x) { ops::add_marker_cai(x, leg_id, first_object_id); });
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
      const auto        a = ui_row_cai(doc, { item_kind::task, leg_id, task_id, 0 }, "task  " + task_id, task_type_cai(t), { false, true, true },
                                       nullptr, false);
      if (a.up)
        doc.apply_cai("move task up", [&](mm::mission& x) { ops::move_task_cai(x, leg_id, task_id, -1); });
      if (a.down)
        doc.apply_cai("move task down", [&](mm::mission& x) { ops::move_task_cai(x, leg_id, task_id, +1); });
      if (a.remove)
        doc.apply_cai("delete task", [&](mm::mission& x) { ops::delete_task_cai(x, leg_id, task_id); });
      if (a.up || a.down || a.remove)
      {
        changed = true;
        break;
      }
    }
    if (!changed && lmbda_group("markers", "Markers", l.markers.size(), "Add a marker (at the leg target)"))
    {
      doc.apply_cai("add marker", [&](mm::mission& x) { ops::add_marker_cai(x, leg_id, first_object); });
      changed = true;
    }
    for (std::size_t i = 0; !changed && i < l.markers.size(); ++i)
    {
      const auto a = ui_row_cai(doc, { item_kind::marker, leg_id, "", i }, marker_text_cai(l.markers[i], i), nullptr, { false, false, true },
                                nullptr, false);
      if (a.remove)
      {
        doc.apply_cai("delete marker", [&](mm::mission& x) { ops::delete_marker_cai(x, leg_id, i); });
        changed = true;
      }
    }
    if (!changed && lmbda_group("instances", "Instances", l.instances.size(), "Add an instance (at the leg target)"))
    {
      doc.apply_cai("add instance", [&](mm::mission& x) {
        doc.select_cai({ item_kind::instance, leg_id, ops::add_instance_cai(x, leg_id, first_object, plane), 0 });
      });
      changed = true;
    }
    for (std::size_t i = 0; !changed && i < l.instances.size(); ++i)
    {
      const std::string inst_id = l.instances[i].id;
      const auto        a = ui_row_cai(doc, { item_kind::instance, leg_id, inst_id, 0 }, "instance  " + inst_id + "  " + l.instances[i].object,
                                       nullptr, { false, false, true }, nullptr, false);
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
    const auto        a  = ui_row_cai(doc, { item_kind::trigger, "", id, 0 }, id, nullptr, { false, true, true }, nullptr, false);
    if (a.up)
      doc.apply_cai("move trigger up", [&](mm::mission& x) { ops::move_trigger_cai(x, id, -1); });
    if (a.down)
      doc.apply_cai("move trigger down", [&](mm::mission& x) { ops::move_trigger_cai(x, id, +1); });
    if (a.remove)
      doc.apply_cai("delete trigger", [&](mm::mission& x) { ops::delete_trigger_cai(x, id); });
    if (a.up || a.down || a.remove)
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

  const auto sec = ui_section_cai("instances", "Instances (whole mission)", m.instances.size(),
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
    const auto        a  = ui_row_cai(doc, { item_kind::instance, "", id, 0 }, id + "  " + in.object, nullptr, { false, false, true }, nullptr, false);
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
  ui_badge_cai(fmt::format("{} errors", report.error_count()).c_str(), report.error_count() > 0 ? theme::k_error : theme::k_saved);
  ImGui::SameLine();
  ui_badge_cai(fmt::format("{} warnings", report.warning_count()).c_str(), theme::k_warn_yellow, theme::k_text_on_warn);
  ImGui::SameLine();
  ui_badge_cai(fmt::format("{} to fill in", report.info_count()).c_str(), theme::k_button_off);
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
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(severity_color_cai(r.level), "%s", severity_icon_cai(r.level));
    ImGui::SameLine();
    const std::string line = r.path + "  " + r.text;
    const float       w    = ImGui::GetContentRegionAvail().x - side - ImGui::GetStyle().ItemSpacing.x;
    const float       x    = ImGui::GetCursorPosX();   // the text is drawn over the selectable, from here
    if (ImGui::Selectable(("##p" + std::to_string(i)).c_str(), false, ImGuiSelectableFlags_AllowOverlap, ImVec2(w, 0)))
      doc.select_cai(mx::designer::item_for_path_cai(doc.mission_cai(), r.path));
    if (ImGui::IsItemHovered())
      ui_tooltip_cai(line.c_str());
    ImGui::SameLine(x);
    ui_text_ellipsis_cai(line, w);
    ImGui::SameLine(ImGui::GetContentRegionMax().x - side);
    if (ui_icon_button_cai("##copy", ICON_FA_COPY, theme::k_button, false, can_copy_cai()))
      copy_cai(line);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
      ui_tooltip_cai(can_copy_cai() ? "Copy this problem" : ("Copying needs " + copy_needs_cai()).c_str());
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
  const float       strip  = ImGui::GetContentRegionAvail().x - (doc.is_dirty_cai() ? (btn_w + ImGui::GetStyle().ItemSpacing.x) * 2.0f : 0.0f);

  // step 1: the strip
  if (!status.empty())
    ui_status_strip_cai(status, m_session.status_is_error_cai() ? theme::k_error : theme::k_button, theme::k_text_on_color, strip);
  else if (doc.is_dirty_cai())
    ui_status_strip_cai(doc.file_cai().empty() ? "New mission, not saved yet" : "Not saved yet", theme::k_changed, theme::k_text_on_color, strip);
  else
    ui_status_strip_cai(ICON_FA_CHECK "  Saved", theme::k_saved, theme::k_text_on_color, strip);

  // step 2: Save / Discard when there are changes
  if (doc.is_dirty_cai())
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
}

} // namespace mx::ui
