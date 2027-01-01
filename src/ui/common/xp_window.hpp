#pragma once
// =====================================================================================
// ui/common/xp_window.hpp
// Developer: Snagar.Dev
//
// Role:
//   The X-Plane window host: an ImgWindow that shows one panel. It adds what every
//   window needs (UI_GUIDELINES 3):
//     - a minimize button: the window shrinks to a one-line header, so it no longer
//       blocks clicks on the world below; the same button restores it
//     - the remembered position, size and minimized state (in the settings)
//     - the title from the panel, updated when it changes ("random.json *")
//     - the text size from the settings (normal / larger); when it changes, the window
//       grows or shrinks by the same ratio
//     - the base style, no imgui.ini, and the Linux clipboard
//   Plugin only (it calls XPLM through ImgWindow).
//
// Functions:
//   xp_window_cai()          - creates the window from the remembered geometry.
//   show_cai() / hide_cai()  - shows / hides it (and remembers that).
//   is_minimized_cai()
//   initialize_xp_fonts_cai() / shutdown_xp_fonts_cai() - the shared font atlas
//                              (call before the first window / after the last one).
//
// Flow:
//   XPluginEnable -> initialize_xp_fonts_cai() -> xp_window_cai(panel, settings)
//   -> X-Plane draws -> buildInterface() -> header + panel.ui_draw_cai()
//   -> XPluginDisable -> windows destroyed -> shutdown_xp_fonts_cai()
// =====================================================================================

#include <filesystem>
#include <string>

#include <ImgWindow.h>

#include "core/settings/settings.hpp"
#include "ui/common/panel.hpp"

namespace mx::ui
{

// Creates the shared font atlas and loads the fonts. Returns a report for the log.
std::string initialize_xp_fonts_cai(const std::filesystem::path& fonts_dir, const std::filesystem::path& xplane_fonts_dir);

// Frees the shared font atlas (after all windows are gone).
void shutdown_xp_fonts_cai();

inline constexpr int k_fit_slack_px = 3;   // build 88: a fitted window changes height only past this

// xp_window_cai
// Role: an ImgWindow that shows one panel (see the file comment).
inline constexpr double k_focus_rest_sec = 1.0;   // build 78: the mouse rests this long before the window comes to the front
inline constexpr int    k_focus_rest_px  = 4;     // moving less than this still counts as resting

// build 80 fix1: "top_right" windows (the deck) keep this far from the screen's edges (pixels)
inline constexpr int k_top_right_margin_x = 20;
inline constexpr int k_top_right_margin_y = 60;

class xp_window_cai : public ImgWindow
{
public:
  // Creates the window from the remembered geometry (or the panel's default size,
  // centered). "panel" and "settings" must live longer than the window.
  xp_window_cai(panel_cai& panel, mx::settings::settings_data& settings);
  ~xp_window_cai() override = default;

  xp_window_cai(const xp_window_cai&)            = delete;
  xp_window_cai& operator=(const xp_window_cai&) = delete;

  // Shows the window (and remembers that it is open).
  void show_cai();

  // Hides the window (and remembers that it is closed).
  void hide_cai();
  // build 93: a text field of this window had the keyboard (the last frame): Esc is left to it
  [[nodiscard]] bool typing_cai() const { return m_typing; }

  // True when the window is minimized to its header.
  bool is_minimized_cai() const { return m_minimized; }

  // build 80 fix1: back to the panel's default size and place (centred, or the top right),
  // restored from minimized. In VR: the default size; popped out: the default size in place.
  void reset_geometry_cai();
  // 102 fix12: the window's width now (VR, popped out or in X-Plane), and the screen and text scale
  // its default size is worked out from
  float width_now_cai(ImVec2& screen, float& scale) const;

protected:
  // ImgWindow: no scroll bar on the window itself (panels scroll their own parts).
  ImGuiWindowFlags_ beforeBegin() override;

  // ImgWindow: draws the header (title, minimize) and the panel.
  void buildInterface() override;

private:
  // Shrinks the window to its header, or restores it.
  void toggle_minimized_cai();
  void ui_fold_button_cai();   // 112 fix3

  // Keeps the current geometry in the settings.
  void remember_geometry_cai();

  // Follows the "larger text" setting: text size, size limits, and the window size.
  void follow_text_size_cai();
  void follow_mouse_focus_cai();   // build 78: "focus follows the mouse"

  panel_cai&                   m_panel;
  mx::settings::settings_data& m_settings;
  std::string                  m_title;
  bool                         m_minimized{ false };
  int                          m_theme_revision{ -1 };   // build 80: the theme these colours are from
  bool                         m_was_in_vr{ false };     // build 80 fix1: entering VR sets the default VR size
  bool m_typing{ false };   // build 93: see typing_cai()
  double                       m_mouse_rest_since{ -1.0 };   // build 78: < 0 = the mouse is not resting here
  int                          m_mouse_rest_x{ 0 };
  int                          m_mouse_rest_y{ 0 };
  int                          m_restore_height{ 0 };   // the height before minimizing
  int                          m_text_size{ 1 };        // the text size this window uses now (settings text_size)
};

} // namespace mx::ui
