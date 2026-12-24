#pragma once
// =====================================================================================
// ui/designer/outline_panel.hpp
// Developer: Snagar.Dev
//
// Role:
//   The Designer's outline window (UI_GUIDELINES 5.1): the mission as a tree, a search
//   box, the problems list and the status strip. Selecting a row selects the item for
//   the inspector; each row shows its worst problem (a leg also its tasks').
//
// Layout (top to bottom):
//   toolbar   New, Open, Save, Save as, Undo, Redo, Reload, Test fly / Stop,
//             and on the right: Settings (units, text size), Windows (open / close the
//             Inspector and the other windows). The outline is the Designer's main window:
//             its popups live here (FIXES D1-D4).
//   search    filters the tree by id and title
//   tree      Mission info, Start, Briefer, Variables, Scoring, GPS options (two columns),
//             then sections that open and close (remembered; a section with more than
//             8 rows scrolls inside itself): Flight plan (legs > tasks / markers /
//             instances), Triggers, Messages, 3D objects, Instances; End screens.
//             One click on a row selects it and opens the Inspector; while the
//             Inspector is closed the selected row shows a pencil.
//   problems  error / warning badges, a scrollable list (click = select, copy button)
//   status    orange "Not saved yet" + Save / Discard, or green "Saved"
//
// Functions:
//   ui_draw_cai() - draws everything above.
// =====================================================================================

#include <string>

#include "ui/common/panel.hpp"
#include "ui/common/settings_panel.hpp"
#include "ui/designer/designer_session.hpp"
#include "ui/designer/start_page.hpp"

namespace mx::ui
{

// outline_panel_cai
// Role: the Designer's outline window (see the file comment).
class outline_panel_cai : public panel_cai
{
public:
  // "session" must live longer than the panel.
  explicit outline_panel_cai(designer_session_cai& session) : m_session(session), m_start(session) {}

  // The Settings page drawn in this window while ⚙ is on (build 26). nullptr = no ⚙.
  void set_settings_page_cai(settings_panel_cai* settings_page) { m_settings_page = settings_page; }

  const char* id_cai() const override { return "designer_outline"; }
  bool hosts_notes_cai() const override { return true; }   // build 79
  std::string title_cai() const override;
  ImVec2      default_size_cai() const override { return ImVec2(395.0f, 680.0f); }
  ImVec2      min_size_cai() const override { return ImVec2(315.0f, 340.0f); }

  // Draws the outline.
  void ui_draw_cai() override;

private:
  [[nodiscard]] std::string ramp_warning_mark_cai(mx::designer::item_kind kind, const std::string& leg) const;   // build 62
  // The parts, top to bottom.
  void ui_toolbar_cai();
  void ui_tree_cai(float height);
  void ui_problems_cai(float height);
  void ui_status_cai();

  // The remembered open / closed state of a section (missing = open).
  bool& section_open_cai(const std::string& id)
  {
    auto& map = m_session.settings_cai().outline_sections;
    if (map.find(id) == map.end())
      map[id] = true;
    return map[id];
  }

  // The tree's sections (each opens / closes; more than 8 rows scroll inside it).
  void ui_legs_cai();
  void ui_triggers_cai();
  void ui_messages_cai();
  void ui_objects_cai();
  void ui_mission_instances_cai();

  designer_session_cai&    m_session;
  start_page_cai           m_start;                   // no mission open (build 26)
  settings_panel_cai*      m_settings_page{ nullptr };
  bool                     m_show_settings{ false };  // ⚙ is on: the Settings page instead of the tree
  std::string              m_filter;
  mx::designer::item_ref   m_seen_selection;          // the selection in the last frame
  bool                     m_scroll_pending{ false }; // selection changed: scroll its row into view
  int                      m_fold{ 0 };               // collapse all (-1) / expand all (+1) on the next frame
};

} // namespace mx::ui
