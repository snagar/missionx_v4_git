#pragma once
// =====================================================================================
// ui/common/panel.hpp
// Developer: Snagar.Dev
//
// Role:
//   One screen's content, independent of the window that shows it. A screen draws plain
//   ImGui in ui_draw_cai(); a host shows it:
//     - in X-Plane: xp_window_cai (an ImgWindow), ui/common/xp_window.hpp
//     - in the test app: ui_host_panel_cai() (an ImGui window), ui/common/test_host.hpp
//   The host draws the minimize button and remembers position and size; the screen
//   never needs to know which host it is in.
//
// Functions:
//   id_cai()           - a stable id, used as the key for the remembered geometry.
//   title_cai()        - the window title (may change, e.g. "random.json *").
//   default_size_cai() - the size the first time (inside 1280x720, UI_GUIDELINES 1).
//   min_size_cai()     - the smallest size; below it the content scrolls.
//   ui_draw_cai()      - draws the content (called every frame while shown).
// =====================================================================================

#include <string>

#include <imgui.h>

namespace mx::ui
{

// The largest window size (UI_GUIDELINES 1: 1920x1080 at 150% UI scale).
inline constexpr float k_max_window_width  = 1280.0f;
inline constexpr float k_max_window_height = 720.0f;

// panel_cai
// Role: one screen's content (see the file comment).
class panel_cai
{
public:
  virtual ~panel_cai() = default;

  // A stable id, for the remembered geometry ("designer_outline").
  virtual const char* id_cai() const = 0;

  // The window title.
  virtual std::string title_cai() const = 0;

  // The size the first time.
  virtual ImVec2 default_size_cai() const { return ImVec2(480.0f, 400.0f); }

  // The smallest size.
  virtual ImVec2 min_size_cai() const { return ImVec2(260.0f, 160.0f); }

  // Draws the content.
  virtual void ui_draw_cai() = 0;
};

} // namespace mx::ui
