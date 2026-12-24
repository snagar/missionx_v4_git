#pragma once
// =====================================================================================
// ui/designer/inspector_panel.hpp
// Developer: Snagar.Dev
//
// Role:
//   The Designer's inspector window (UI_GUIDELINES 5.2, mockup docs/mockups/designer.md).
//   It edits the item selected in the outline: mission info, start, briefer, variables,
//   scoring, GPS, a leg, a task, a marker, an instance, a trigger, a message, a 3D object
//   or the end screens.
//
// Layout:
//   header    the item's kind and id, its problems (copy button)
//   form      the fields of that kind (see inspector_parts.hpp for the editors)
//   bottom    where the plane and the camera are now (for the capture buttons), copy buttons
//             (was the "Designer tools" window, FIXES D1)
//
// Flow of one edit:
//   step 1: copy the selected item out of the mission
//   step 2: the form edits the copy; an editor returns true when a value is committed
//   step 3: on a commit: document_cai::apply_cai() writes the copy back (one undo step)
//   Renaming an id is its own step: rename_ops updates every reference, then the
//   selection follows the new id.
//
// Functions:
//   ui_draw_cai() - draws the header and the form of the selected item.
// =====================================================================================

#include <optional>
#include <random>
#include <vector>
#include <string>

#include "core/db/xp_queries.hpp"

#include "ui/common/panel.hpp"
#include "ui/common/object_preview.hpp"
#include "ui/designer/designer_session.hpp"
#include "ui/designer/inspector_parts.hpp"

namespace mx::ui
{

// "35.033300, -85.206200" (6 digits is about 0.1 m).
std::string position_text_cai(double lat, double lon);

// inspector_panel_cai
// Role: the Designer's inspector window (see the file comment).
class inspector_panel_cai : public panel_cai
{
public:
  explicit inspector_panel_cai(designer_session_cai& session) : m_session(session) {}

  // The 3D object preview at the bottom (step 14b-1). Without it, no preview section.
  void set_preview_cai(object_preview_cai* preview) { m_preview = preview; }

private:
  void ui_top_bar_cai();

public:

  const char* id_cai() const override { return "designer_inspector"; }
  bool hosts_notes_cai() const override { return true; }   // build 79
  std::string title_cai() const override { return "Inspector"; }
  ImVec2      default_size_cai() const override { return ImVec2(560.0f, 640.0f); }
  ImVec2      min_size_cai() const override { return ImVec2(420.0f, 300.0f); }

  void ui_draw_cai() override;

private:
  // The bottom bar: plane and camera positions.
  void ui_positions_bar_cai();
  void ui_close_button_cai(bool same_line);   // build 79 fix3

  // The 3D object preview section (collapsible, about a third of the window).
  void ui_preview_cai(float height);

  // The .obj of the selection: a 3D object, an instance's or a marker's object ("" = none).
  std::string selected_object_file_cai() const;

  // The header: kind, id and the item's problems.
  void ui_header_cai(const char* kind_name, const std::string& id);

  // One form per kind.
  void ui_mission_info_cai(const form_ctx& ctx);
  void ui_start_cai(const form_ctx& ctx);
  void ui_briefer_cai(const form_ctx& ctx);
  void ui_variables_cai(const form_ctx& ctx);
  void ui_scoring_cai(const form_ctx& ctx);
  void ui_gps_cai(const form_ctx& ctx);
  void ui_leg_cai(const form_ctx& ctx);
  void ui_task_cai(const form_ctx& ctx);
  void ui_marker_cai(const form_ctx& ctx);
  void ui_instance_cai(const form_ctx& ctx);
  void ui_trigger_cai(const form_ctx& ctx);
  void ui_message_cai(const form_ctx& ctx);
  void ui_object_cai(const form_ctx& ctx);
  void ui_end_mission_cai(const form_ctx& ctx);

  // The id field. Returns true when the id was renamed (the form must stop for this frame).
  // "lmbda_rename" does the rename in the mission and returns false when it was refused.
  template <class Fn>
  bool ui_id_field_cai(const std::string& id, const char* label, Fn lmbda_rename);

  designer_session_cai& m_session;
  object_preview_cai*   m_preview{ nullptr };
  std::string           m_icao_find_note;   // build 37: the ICAO button's result ("" = none)
  // build 47: a typed ICAO asks to move the start / the leg's target there
  struct icao_move
  {
    bool                            is_start{ false };
    std::string                     leg;
    mx::db::airport_row             row;
    std::vector<mx::db::runway_row> runways;
    std::vector<mx::db::ramp_row>   ramps;
    std::string                     boundary;
    std::optional<std::string>      old_icao;   // fix1: Cancel puts it back
  };
  std::optional<icao_move> m_icao_move;
  bool                     m_icao_popup{ false };
  std::string              m_icao_unknown;
  std::mt19937             m_rng{ std::random_device{}() };
  static constexpr double  k_icao_same_place_m = 3000.0;   // already this close: nothing to ask
  void ask_icao_move_cai(bool is_start, const std::string& leg_id, const std::string& icao, double cur_lat, double cur_lon,
                         std::optional<std::string> old_icao);
  void revert_icao_cai();
  std::optional<std::string> ui_icao_finder_cai(const char* id, double ref_lat, double ref_lon);
  std::string                      m_finder_text;   // fix1: the ICAO finder
  std::vector<mx::db::airport_row> m_finder_rows;
  static constexpr int             k_icao_finder_rows = 12;
  void ui_icao_move_popup_cai(const form_ctx& ctx);
  bool                  m_icao_find_failed{ false };
  std::string           m_header_kind;   // the fixed bar's title (set by the form's ui_header_cai)
  std::string           m_header_id;
};

} // namespace mx::ui
