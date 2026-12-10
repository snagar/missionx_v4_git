#pragma once
// =====================================================================================
// ui/flight/flight_panel.hpp
// Developer: Snagar.Dev
//
// Role:
//   The "Mission" window while a mission is flown (works in VR: big buttons, no hover-only
//   information). Until the user screens (step 12) it is also the message window.
//
// Layout:
//   title, state chip, time
//   message box: label (in its colour) + text, [Next]
//   leg: title, description, time left, tasks with ✔ / ⏳ / ○
//   [Stop] [Close]  - Close only after the mission ended
//   What happened (collapsed): the event lines
//
// Functions:
//   ui_draw_cai() - draws the above for flight_session_cai::runner_cai().
//   label_color_cai() - "#rrggbb" or a colour name -> ImVec4 (fallback: button blue).
// =====================================================================================

#include <filesystem>
#include <string>

#include "core/engine/flight_session.hpp"
#include "ui/common/panel.hpp"

namespace mx::ui
{

// A message label colour: "#rrggbb", "red", "green", "blue", "yellow", "orange", "white", "black", "grey".
ImVec4 label_color_cai(const std::string& text);

// flight_panel_cai
// Role: the Mission window (see the file comment).
class flight_panel_cai : public panel_cai
{
public:
  explicit flight_panel_cai(mx::engine::flight_session_cai& flight) : m_flight(flight) {}

  const char* id_cai() const override { return "flight"; }
  std::string title_cai() const override { return "Mission"; }
  ImVec2      default_size_cai() const override { return ImVec2(460.0f, 420.0f); }
  ImVec2      min_size_cai() const override { return ImVec2(340.0f, 220.0f); }

  void ui_draw_cai() override;

  // Where "Save checkpoint" writes, and the datarefs to save (registry may be nullptr).
  void set_checkpoints_cai(std::filesystem::path saves_folder, mx::sim::dataref_registry_cai* datarefs)
  {
    m_saves_folder = std::move(saves_folder);
    m_datarefs     = datarefs;
  }

private:
  mx::engine::flight_session_cai& m_flight;
  std::filesystem::path           m_saves_folder;
  mx::sim::dataref_registry_cai*  m_datarefs{ nullptr };
  std::string                     m_saved_note;
};

} // namespace mx::ui
