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
#include <memory>

#include <ImgFontAtlas.h>
#include <IconsFontAwesome5.h>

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
                                       xplm_WindowDecorationRoundRectangle),
              xplm_WindowDecorationRoundRectangle, xplm_WindowLayerFloatingWindows),
    m_panel(panel),
    m_settings(settings),
    m_text_size(settings.text_size)
{
  // step 1: the ImgWindow constructor leaves this window's ImGui context current
  ImGui::GetIO().IniFilename = nullptr;   // no imgui.ini in X-Plane's folder
  theme::apply_base_style_cai(m_text_size);
  install_clipboard_cai();

  // step 2: limits (scaled with the text size) and title
  const float  scale    = theme::layout_scale_cai(m_text_size);
  const ImVec2 min_size = panel.min_size_cai();
  SetWindowResizingLimits(static_cast<int>(min_size.x * scale), header_height_cai(), static_cast<int>(k_max_window_width),
                          static_cast<int>(k_max_window_height));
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
  if (g.minimized)
    toggle_minimized_cai();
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
  return static_cast<ImGuiWindowFlags_>(ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
}

// Draws the header and the panel.
void xp_window_cai::buildInterface()
{
  // step 0: follow the text size setting; the size is pushed for this frame (popped at the end)
  follow_text_size_cai();
  theme::push_text_size_cai(m_text_size);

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
    if (ui_icon_button_cai("##minimize", m_minimized ? ICON_FA_WINDOW_RESTORE : ICON_FA_WINDOW_MINIMIZE))
      toggle_minimized_cai();
    if (ImGui::IsItemHovered())
      ui_tooltip_cai(m_minimized ? "Restore the window" : "Minimize to the header (the world below can be clicked)");
    if (!m_minimized)
      ImGui::SetCursorPosY(ImGui::GetStyle().WindowPadding.y);   // the panel starts at the top, next to the button
  }

  // step 3: the content; the panel keeps the minimize button's corner free (FIXES D62)
  set_top_right_reserve_cai(can_minimize && !m_minimized ? ImGui::GetFontSize() + 8.0f + ImGui::GetStyle().ItemSpacing.x : 0.0f);
  if (!m_minimized || !can_minimize)
    m_panel.ui_draw_cai();
  set_top_right_reserve_cai(0.0f);

  // build 44: the window X-Plane has in front gets an orange frame (several windows open
  // looked alike). Not in VR / popped out: there the OS or headset shows the active window.
  ui_active_window_frame_cai(can_minimize && IsWindowInFront());

  theme::pop_text_size_cai();
  remember_geometry_cai();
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
