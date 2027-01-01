// =====================================================================================
// ui/common/xp_window.cpp
// Developer: Snagar.Dev
//
// Role:
//   The X-Plane window host (see xp_window.hpp).
//
// X-Plane window coordinates: "top" is larger than "bottom" (y grows upwards), so a
// window's height is top - bottom. Minimizing keeps the top edge and moves the bottom.
// =====================================================================================

#include "ui/common/xp_window.hpp"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <optional>

#include <ImgFontAtlas.h>
#include <IconsFontAwesome5.h>
#include <XPLMDisplay.h>
#include <XPLMProcessing.h>

#include "core/log/log.hpp"
#include "ui/common/clipboard.hpp"
#include "ui/common/fonts.hpp"
#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"

namespace mx::ui
{
namespace
{

// The height of a minimized window: one header line and the padding around it.
int header_height_cai()
{
  return static_cast<int>(ImGui::GetFrameHeight() + ImGui::GetStyle().WindowPadding.y * 2.0f + 4.0f);
}

// 88 fix2: the deck has no X-Plane frame (its opacity then shows the world behind it)
XPLMWindowDecoration decoration_for_cai(const panel_cai& panel)
{
  return panel.self_decorated_cai() ? xplm_WindowDecorationSelfDecoratedResizable : xplm_WindowDecorationRoundRectangle;
}

} // namespace


// Creates the shared font atlas and loads the fonts. See xp_window.hpp.
std::string initialize_xp_fonts_cai(const std::filesystem::path& fonts_dir, const std::filesystem::path& xplane_fonts_dir)
{
  ImgWindow::sFontAtlas = std::make_shared<ImgFontAtlas>();
  return fonts::load_fonts_cai(*ImgWindow::sFontAtlas, fonts_dir, xplane_fonts_dir);
}

// Frees the shared font atlas (after all windows are gone). Same order as Shared Cockpit.
void shutdown_xp_fonts_cai()
{
#if defined(IMGUI_VERSION_NUM) && (IMGUI_VERSION_NUM >= 19200)
  if (ImGui::GetCurrentContext() != nullptr)
    ImGui::GetIO().Fonts = nullptr;
#endif
  fonts::clear_fonts_cai();
  ImgWindow::sFontAtlas.reset();
  ImgWindow::Shutdown();   // flush deferred texture deletions
}

// Creates the window from the remembered geometry. See xp_window.hpp.
xp_window_cai::xp_window_cai(panel_cai& panel, mx::settings::settings_data& settings)
  : ImgWindow(WindowGeometry::Centered(static_cast<int>(panel.default_size_cai().x * theme::layout_scale_cai(settings.text_size)),
                                       static_cast<int>(panel.default_size_cai().y * theme::layout_scale_cai(settings.text_size)),
                                       decoration_for_cai(panel)),
              decoration_for_cai(panel), xplm_WindowLayerFloatingWindows),
    m_panel(panel),
    m_settings(settings),
    m_text_size(settings.text_size)
{
  // step 1: the ImgWindow constructor leaves this window's ImGui context current
  ImGui::GetIO().IniFilename = nullptr;   // no imgui.ini in X-Plane's folder
  theme::apply_base_style_cai(m_text_size);
  m_theme_revision = theme::theme_revision_cai();
  install_clipboard_cai();

  // step 2: limits (scaled with the text size) and title
  const float  scale    = theme::layout_scale_cai(m_text_size);
  const ImVec2 min_size = panel.min_size_cai();
  SetWindowResizingLimits(static_cast<int>(min_size.x * scale), header_height_cai(), static_cast<int>(panel.max_size_cai().x * scale),
                          static_cast<int>(panel.max_size_cai().y * scale));
  m_title = panel.title_cai();
  SetWindowTitle(m_title);

  // step 3: the remembered geometry (when there is one)
  const auto& g = m_settings.window_cai(panel.id_cai());
  if (g.width > 0 && g.height > 0)
  {
    const auto safe = WindowGeometry::Sanitize(g.left, g.top, g.left + g.width, g.top - g.height,
                                               static_cast<int>(panel.default_size_cai().x * scale),
                                               static_cast<int>(panel.default_size_cai().y * scale));
    SetWindowGeometry(safe.left, safe.top, safe.right, safe.bottom);
  }
  else
    reset_geometry_cai();   // build 80 fix1: the first time: the panel's size and place
  if (g.minimized)
    toggle_minimized_cai();
}

// 102 fix12: see xp_window.hpp
float xp_window_cai::width_now_cai(ImVec2& screen, float& scale) const
{
  int screen_left = 0, screen_top = 0, screen_right = 0, screen_bottom = 0;
  XPLMGetScreenBoundsGlobal(&screen_left, &screen_top, &screen_right, &screen_bottom);
  screen = ImVec2(static_cast<float>(screen_right - screen_left), static_cast<float>(screen_top - screen_bottom));
  scale  = theme::layout_scale_cai(m_text_size);
  int left = 0, top = 0, right = 0, bottom = 0;
  if (IsInVR())
  {
    int width = 0, height = 0;
    GetWindowGeometryVR(width, height);
    return static_cast<float>(width);
  }
  if (IsPoppedOut())
    GetWindowGeometryOS(left, top, right, bottom);
  else
    GetWindowGeometry(left, top, right, bottom);
  return static_cast<float>(right - left);
}

// build 80 fix1: the panel's default size and place. See xp_window.hpp.
void xp_window_cai::reset_geometry_cai()
{
  int screen_left = 0, screen_top = 0, screen_right = 0, screen_bottom = 0;
  XPLMGetScreenBoundsGlobal(&screen_left, &screen_top, &screen_right, &screen_bottom);
  const float  scale  = theme::layout_scale_cai(m_text_size);
  const ImVec2 pixels = m_panel.default_pixels_cai(ImVec2(static_cast<float>(screen_right - screen_left), static_cast<float>(screen_top - screen_bottom)), scale);
  const int    width  = static_cast<int>(pixels.x);
  const int    height = static_cast<int>(pixels.y);
  if (m_minimized)
  {
    m_minimized      = false;
    m_restore_height = height;
  }
  if (IsInVR())
  {
    SetWindowGeometryVR(width, height);
    LOG_INFO("ui: {}: reset to {} x {} (VR)", m_panel.id_cai(), width, height);
    return;
  }
  if (IsPoppedOut())
  {
    int left = 0, top = 0, right = 0, bottom = 0;
    GetWindowGeometryOS(left, top, right, bottom);
    SetWindowGeometryOS(left, top, left + width, top - height);
    LOG_INFO("ui: {}: reset to {} x {} (popped out)", m_panel.id_cai(), width, height);
    return;
  }
  int left = screen_left + (screen_right - screen_left - width) / 2;
  int top  = screen_top - (screen_top - screen_bottom - height) / 2;
  if (m_panel.first_place_cai() == panel_cai::first_place::top_right)
  {
    left = screen_right - k_top_right_margin_x - width;
    top  = screen_top - k_top_right_margin_y;
  }
  SetWindowGeometry(left, top, left + width, top - height);
  remember_geometry_cai();
  LOG_INFO("ui: {}: reset to {} x {} at {}, {}", m_panel.id_cai(), width, height, left, top);
}

// Shows the window. See xp_window.hpp.
void xp_window_cai::show_cai()
{
  SetVisible(true);
  m_settings.window_cai(m_panel.id_cai()).open = true;
}

// Hides the window. See xp_window.hpp.
void xp_window_cai::hide_cai()
{
  SetVisible(false);
  m_settings.window_cai(m_panel.id_cai()).open = false;
}

// No scroll bar on the window itself.
ImGuiWindowFlags_ xp_window_cai::beforeBegin()
{
  // build 88: the deck draws its own background; 112: not when minimized (its content is not
  // drawn then: the header was fully transparent)
  if (m_minimized)
  {
    if (const float folded = m_panel.folded_bg_alpha_cai(); folded < 1.0f)   // 112 fix2: see-through, not empty
      ImGui::SetNextWindowBgAlpha(folded);
  }
  else if (const float alpha = m_panel.window_bg_alpha_cai(); alpha < 1.0f)
    ImGui::SetNextWindowBgAlpha(alpha);
  return static_cast<ImGuiWindowFlags_>(ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
}

// Draws the header and the panel.
// build 78: "focus follows the mouse": when the mouse rests on this window (moves less than
// k_focus_rest_px) for k_focus_rest_sec with no button held, it comes to the front. Inside the
// sim only (popped out and VR windows belong to the OS / headset).
void xp_window_cai::follow_mouse_focus_cai()
{
  if (!m_settings.focus_follows_mouse || !IsInsideSim() || IsWindowInFront())
  {
    m_mouse_rest_since = -1.0;
    return;
  }
  int mouse_x = 0;
  int mouse_y = 0;
  XPLMGetMouseLocationGlobal(&mouse_x, &mouse_y);
  int left = 0, top = 0, right = 0, bottom = 0;
  GetCurrentWindowGeometry(left, top, right, bottom);
  const bool inside = mouse_x >= left && mouse_x <= right && mouse_y <= top && mouse_y >= bottom;
  const auto& io    = ImGui::GetIO();
  const bool held   = io.MouseDown[0] || io.MouseDown[1] || io.MouseDown[2];
  if (!inside || held)
  {
    m_mouse_rest_since = -1.0;
    return;
  }
  const double now = static_cast<double>(XPLMGetElapsedTime());
  if (m_mouse_rest_since < 0.0 || std::abs(mouse_x - m_mouse_rest_x) > k_focus_rest_px || std::abs(mouse_y - m_mouse_rest_y) > k_focus_rest_px)
  {
    m_mouse_rest_since = now;
    m_mouse_rest_x     = mouse_x;
    m_mouse_rest_y     = mouse_y;
    return;
  }
  if (now - m_mouse_rest_since >= k_focus_rest_sec)
  {
    BringWindowToFront();
    m_mouse_rest_since = -1.0;
    LOG_TRACE(ui, "ui: focus follows the mouse: \"{}\" to the front", m_title);
  }
}

void xp_window_cai::buildInterface()
{
  m_typing = ImGui::GetIO().WantTextInput;   // build 93: the last frame's (see typing_cai)
  // step 0: follow the text size setting; the size is pushed for this frame (popped at the end)
  follow_text_size_cai();
  // build 80 fix1: entering VR: the panel's default size there too
  if (IsInVR() != m_was_in_vr)
  {
    m_was_in_vr = IsInVR();
    if (m_was_in_vr)
      reset_geometry_cai();
  }
  if (m_theme_revision != theme::theme_revision_cai())   // build 80: the theme changed
  {
    m_theme_revision = theme::theme_revision_cai();
    theme::apply_theme_colors_cai();
  }
  theme::push_text_size_cai(m_text_size);
  if (m_panel.self_decorated_cai())   // 88 fix2: no X-Plane title bar: the top band drags the window
    SetWindowDragArea(0, 0, INT_MAX, header_height_cai());
  set_tooltip_style_cai(m_settings.tooltip_style);   // build 54
  set_tooltip_time_cai(m_settings.tooltip_time);     // build 77
  set_ui_clock_cai([]() -> double { return static_cast<double>(XPLMGetElapsedTime()); });   // build 78: X-Plane's clock
  follow_mouse_focus_cai();                                                                  // build 78
  set_ui_in_vr_cai(IsInVR());                                                                // build 79: the map's VR dead zone
  // build 82: the mouse past this window's edge (a map pan keeps going until the button is up);
  // inside the sim only: popped out and VR windows get no global position we can use
  set_ui_mouse_outside_cai([this]() -> std::optional<ImVec2> {
    if (!IsInsideSim())
      return std::nullopt;
    int mouse_x = 0;
    int mouse_y = 0;
    XPLMGetMouseLocationGlobal(&mouse_x, &mouse_y);
    int left = 0, top = 0, right = 0, bottom = 0;
    GetCurrentWindowGeometry(left, top, right, bottom);
    return ImVec2(static_cast<float>(mouse_x - left), static_cast<float>(top - mouse_y));
  });

  // step 1: keep the title in step with the panel
  const std::string title = m_panel.title_cai();
  if (title != m_title)
  {
    m_title = title;
    SetWindowTitle(m_title);
  }

  // step 2: the minimize / restore button, top right (not in VR or popped out: their
  //         size belongs to the OS / headset)
  const bool can_minimize = IsInsideSim();
  ImVec2     fold_button_at(0.0f, 0.0f);   // 112 fix3
  if (can_minimize)
  {
    const float side = ImGui::GetFontSize() + 8.0f;
    const float x    = ImGui::GetWindowContentRegionMax().x - side;
    if (m_minimized)
    {
      ImGui::AlignTextToFramePadding();
      ui_text_ellipsis_cai(m_title, x - ImGui::GetCursorPosX() - 8.0f);
      ImGui::SameLine();
    }
    ImGui::SetCursorPosX(x);
    // 112 fix3: open, the button is drawn after the content (the deck paints its own background
    // over the whole window, which hid the "^"); folded, there is no content: drawn now
    fold_button_at = ImGui::GetCursorScreenPos();
    if (m_minimized)
      ui_fold_button_cai();
    else
      ImGui::SetCursorPos(ImGui::GetStyle().WindowPadding);   // 112 fix4: back to the top-left (fix3 left the cursor at the button's x: the panel drew at the right edge)
  }

  // step 3: the content; the panel keeps the minimize button's corner free (FIXES D62)
  set_top_right_reserve_cai(can_minimize && !m_minimized ? ImGui::GetFontSize() + 8.0f + ImGui::GetStyle().ItemSpacing.x : 0.0f);
  if (!m_minimized || !can_minimize)
  {
    m_panel.ui_draw_cai();
    ui_panel_notes_cai(m_panel);   // build 79
  }
  set_top_right_reserve_cai(0.0f);
  if (can_minimize && !m_minimized)   // 112 fix3: on top of the content
  {
    const ImVec2 after = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos(fold_button_at);
    ui_fold_button_cai();
    ImGui::SetCursorScreenPos(after);
    ImGui::Dummy(ImVec2(0.0f, 0.0f));   // an item after moving the cursor back (ImGui asks for one)
  }

  // build 88: a panel that fits its content (the deck): the height follows it, the top stays
  if (const float wanted = m_panel.wanted_content_height_cai(); wanted > 0.0f && !m_minimized && IsInsideSim() && !IsInVR())
  {
    int left = 0, top = 0, right = 0, bottom = 0;
    GetWindowGeometry(left, top, right, bottom);
    const int height = std::max(header_height_cai(), static_cast<int>(wanted + 0.5f));
    if (std::abs((top - bottom) - height) > k_fit_slack_px && !ImGui::IsMouseDown(ImGuiMouseButton_Left))
      SetWindowGeometry(left, top, right, top - height);
  }

  // build 44: no active-window frame here (fix1 of 45): X-Plane draws its own window
  // decoration. The test app's windows keep it.

  theme::pop_text_size_cai();
  set_ui_mouse_outside_cai(nullptr);   // build 82: the source above belongs to this frame of this window only
  remember_geometry_cai();
}

// 112 fix3: the fold "^" / open "v" button (drawn last while open: on top of the content)
void xp_window_cai::ui_fold_button_cai()
{
  // 112: fold up to the header / open down again (the window icons looked like "open the
  // Mission-X window")
  if (ui_icon_button_cai("##minimize", m_minimized ? ICON_FA_CHEVRON_DOWN : ICON_FA_CHEVRON_UP))
    toggle_minimized_cai();
  if (ImGui::IsItemHovered())
    ui_tooltip_cai(m_minimized ? "Open the window again" : "Fold up to the header line (the world below can be clicked)");
}

// Shrinks the window to its header, or restores it.
void xp_window_cai::toggle_minimized_cai()
{
  int left = 0, top = 0, right = 0, bottom = 0;
  GetWindowGeometry(left, top, right, bottom);

  if (!m_minimized)
  {
    m_restore_height = top - bottom;
    SetWindowGeometry(left, top, right, top - header_height_cai());
  }
  else
  {
    const int h = m_restore_height > header_height_cai()
                    ? m_restore_height
                    : static_cast<int>(m_panel.default_size_cai().y * theme::layout_scale_cai(m_text_size));
    SetWindowGeometry(left, top, right, top - h);
  }
  m_minimized = !m_minimized;
  remember_geometry_cai();
}

// Follows the text size setting. See xp_window.hpp.
void xp_window_cai::follow_text_size_cai()
{
  if (m_settings.text_size == m_text_size)
    return;

  // step 1: the ratio between the new and the old text size
  const float ratio = theme::layout_scale_cai(m_settings.text_size) / theme::layout_scale_cai(m_text_size);
  m_text_size      = m_settings.text_size;

  // step 2: new limits, and the window grows / shrinks by the same ratio (top-left stays)
  const float scale = theme::layout_scale_cai(m_text_size);
  SetWindowResizingLimits(static_cast<int>(m_panel.min_size_cai().x * scale), header_height_cai(),
                          static_cast<int>(k_max_window_width), static_cast<int>(k_max_window_height));
  if (!IsInsideSim())
    return;
  int left = 0, top = 0, right = 0, bottom = 0;
  GetWindowGeometry(left, top, right, bottom);
  const int w = std::min(static_cast<int>((right - left) * ratio), static_cast<int>(k_max_window_width));
  if (m_minimized)
  {
    m_restore_height = std::min(static_cast<int>(m_restore_height * ratio), static_cast<int>(k_max_window_height));
    SetWindowGeometry(left, top, left + w, top - header_height_cai());
  }
  else
  {
    const int h = std::min(static_cast<int>((top - bottom) * ratio), static_cast<int>(k_max_window_height));
    SetWindowGeometry(left, top, left + w, top - h);
  }
}

// Keeps the current geometry in the settings (saved to the file by the plugin).
void xp_window_cai::remember_geometry_cai()
{
  if (!IsInsideSim())
    return;   // popped out / VR: other coordinates; keep the last in-sim geometry
  int left = 0, top = 0, right = 0, bottom = 0;
  GetWindowGeometry(left, top, right, bottom);

  auto& g     = m_settings.window_cai(m_panel.id_cai());
  g.left      = left;
  g.top       = top;
  g.width     = right - left;
  g.height    = m_minimized ? m_restore_height : top - bottom;
  g.minimized = m_minimized;
  g.open      = GetVisible();
}

} // namespace mx::ui
