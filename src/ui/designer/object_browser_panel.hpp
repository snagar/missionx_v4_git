#pragma once
// =====================================================================================
// ui/designer/object_browser_panel.hpp
// Developer: Snagar.Dev
//
// Role:
//   The "3D object browser" window (step 14a): X-Plane's libraries and Custom Scenery as
//   a tree; pick a .obj and put it in the mission.
//
// Layout:
//   top     search (all packs; applied 0.3 s after the last key; ✕ clears), expand all,
//           collapse all, "empty packs", Refresh; while the search loads packs not loaded
//           yet: "searching packs: N of M" + Stop
//   tree    one row per pack: name, "(disabled)", "(no library: physical files)", count.
//           Opening a pack loads it (see core/objects/object_browser.hpp); a library shows
//           its virtual names as folders, a pack without one its .obj files. While a pack
//           is searched: "searching... N found" + Cancel.
//           With a search text: the matching objects of the loaded packs, flat (300 at most).
//   preview the chosen object, drawn (step 14b-1), about a third of the window
//   bottom  the chosen object, "Use for the selected 3D object", "Add as a new 3D object".
//           A double click = "Use..." when a 3D object is selected, else "Add...".
//
// What is written in the mission (the "file" of a 3D object):
//   a virtual name as it is; a physical file relative to the mission folder (or its full
//   path when the mission is not saved yet - the checks warn, save and pick it again).
// =====================================================================================

#include <string>

#include "core/objects/object_browser.hpp"
#include "ui/common/object_preview.hpp"
#include "ui/common/panel.hpp"
#include "ui/designer/designer_session.hpp"

namespace mx::ui
{

// object_browser_panel_cai
// Role: the 3D object browser window (see the file comment).
class object_browser_panel_cai : public panel_cai
{
public:
  object_browser_panel_cai(designer_session_cai& session, mx::objects::object_browser_cai& browser) : m_session(session), m_browser(browser) {}

  const char* id_cai() const override { return "object_browser"; }
  std::string title_cai() const override { return "3D object browser"; }
  ImVec2      default_size_cai() const override { return ImVec2(520.0f, 600.0f); }
  ImVec2      min_size_cai() const override { return ImVec2(360.0f, 300.0f); }

  void ui_draw_cai() override;

  // The 3D object preview at the bottom (step 14b-1). Without it, no preview.
  void set_preview_cai(object_preview_cai* preview) { m_preview = preview; }

private:
  void ui_tree_cai(std::size_t pack, const mx::objects::tree_node& node, int fold);
  void ui_object_row_cai(std::size_t pack, const std::string& label, const std::string& full);
  void ui_bottom_cai();

  // The text for the mission's "file" of the chosen object ("" = none chosen).
  std::string mission_path_cai() const;
  void        use_cai(bool as_new);

  designer_session_cai&            m_session;
  mx::objects::object_browser_cai& m_browser;
  std::string                      m_filter;                    // as typed
  double                           m_filter_typed_at{ -1.0e9 };  // ImGui time of the last key
  std::string                      m_root_edit;
  bool                             m_show_empty{ false };
  bool                             m_has_choice{ false };
  std::size_t                      m_pack{ 0 };
  std::string                      m_path;
  object_preview_cai*              m_preview{ nullptr };
};

} // namespace mx::ui
