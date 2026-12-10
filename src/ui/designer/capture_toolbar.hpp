#pragma once
// =====================================================================================
// ui/designer/capture_toolbar.hpp
// Developer: Snagar.Dev
//
// Role:
//   The Designer's small toolbar window (UI_GUIDELINES 5.3). It shows where the plane and
//   the camera are right now, so the designer can fly or look somewhere and then press a
//   capture button in the inspector (the inspector comes in step 7e).
//
// Rows:
//   1  Reload, Save, Undo, Redo | units (metric / imperial) | larger text | Map (later)
//   2  plane:  lat, lon, height above ground, heading, on ground / in the air  [copy]
//   3  camera: lat, lon, height above ground, heading                          [copy]
//
// Functions:
//   ui_draw_cai() - draws the rows.
//   position_text_cai() - "35.03330, -85.20620" (6 digits is about 0.1 m).
// =====================================================================================

#include <string>

#include "ui/common/panel.hpp"
#include "ui/designer/designer_session.hpp"

namespace mx::ui
{

// "35.033300, -85.206200".
std::string position_text_cai(double lat, double lon);

// capture_toolbar_cai
// Role: the Designer's toolbar window (see the file comment).
class capture_toolbar_cai : public panel_cai
{
public:
  // "session" must live longer than the panel.
  explicit capture_toolbar_cai(designer_session_cai& session) : m_session(session) {}

  const char* id_cai() const override { return "designer_toolbar"; }
  std::string title_cai() const override { return "Designer tools"; }
  ImVec2      default_size_cai() const override { return ImVec2(660.0f, 150.0f); }
  ImVec2      min_size_cai() const override { return ImVec2(480.0f, 120.0f); }

  // Draws the rows.
  void ui_draw_cai() override;

private:
  designer_session_cai& m_session;
};

} // namespace mx::ui
