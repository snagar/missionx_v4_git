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

#include "ui/common/fonts.hpp"
#include "ui/common/notes_panel.hpp"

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

  // build 80 fix1: the largest size (x the text scale)
  virtual ImVec2 max_size_cai() const { return ImVec2(k_max_window_width, k_max_window_height); }

  // build 80 fix1: the size in pixels the first time and on "Reset size and place", for a screen
  // this big ("scale": the text size's layout scale). Default: default_size_cai() x scale.
  virtual ImVec2 default_pixels_cai(ImVec2 /*screen*/, float scale) const { return ImVec2(default_size_cai().x * scale, default_size_cai().y * scale); }

  // build 80 fix1: where the window goes the first time and on Reset
  enum class first_place
  {
    center,
    top_right
  };
  virtual first_place first_place_cai() const { return first_place::center; }

  // Draws the content.
  virtual void ui_draw_cai() = 0;

  // build 88: the window's own background alpha (1 = the theme's; the deck draws its own, 0)
  virtual float window_bg_alpha_cai() const { return 1.0f; }
  // 112 fix2: the background when the window is folded to its header (1 = solid)
  virtual float folded_bg_alpha_cai() const { return 1.0f; }
  // build 88: the content height the window should have (pixels, from the window's top inside,
  // padding included; 0 = the user's size). The deck fits its content.
  virtual float wanted_content_height_cai() const { return 0.0f; }
  // 88 fix2: X-Plane draws no frame around the window (its own background shows through, so a
  // see-through window is really see-through); dragged by its top band, resized at its edges
  virtual bool self_decorated_cai() const { return false; }

  // build 79: can this window show the Notes card (host name = id_cai())?
  virtual bool hosts_notes_cai() const { return false; }
  // build 79: where the Notes card was drawn this frame (the map keeps the mouse off it)
  virtual void notes_card_rect_cai(ImVec2 /*min*/, ImVec2 /*max*/) {}
};

// build 79: after the panel's content: its Notes card, when the card is open in it
inline void ui_panel_notes_cai(panel_cai& panel)
{
  if (!panel.hosts_notes_cai())
    return;
  notes_cai().set_markdown_fonts_cai(fonts::regular, fonts::bold, fonts::bold_italic);   // build 79 fix2
  if (const auto rect = notes_cai().ui_card_cai(panel.id_cai()))
    panel.notes_card_rect_cai(rect->first, rect->second);
}

} // namespace mx::ui
