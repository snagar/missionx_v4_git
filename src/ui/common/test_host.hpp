#pragma once
// =====================================================================================
// ui/common/test_host.hpp
// Developer: Snagar.Dev
//
// Role:
//   The test app's window host: shows a panel in a normal ImGui window inside the GLFW
//   window. ImGui's own collapse arrow is the minimize-to-header. Position, size and
//   the collapsed state are kept in the settings, like in X-Plane.
//
// Functions:
//   ui_host_panel_cai() - shows one panel for this frame (call every frame).
// Each panel gets the text size pushed around its window (theme::push_text_size_cai).
// =====================================================================================

#include <algorithm>
#include <string>

#include <imgui.h>

#include "core/settings/settings.hpp"
#include "ui/common/panel.hpp"
#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"   // build 44 fix1: ui_active_window_frame_cai

namespace mx::ui
{

// Shows "panel" for this frame in an ImGui window; "geometry" is read the first time and
// updated every frame. Returns false when the window was closed.
// "text_size": the settings' text size; default and minimum sizes grow with it.
// build 54: the window to bring in front on its next frame ("" = none)
inline std::string& pending_focus_id_cai()
{
  static std::string s_id;
  return s_id;
}

// build 80 fix1: the window to put back to its default size and place on its next frame
inline std::string& pending_reset_id_cai()
{
  static std::string s_id;
  return s_id;
}

inline bool ui_host_panel_cai(panel_cai& panel, mx::settings::window_geometry& geometry, int text_size)
{
  // step 1: where and how big (the remembered geometry, or the panel's default for this screen)
  const float  scale  = theme::layout_scale_cai(text_size);
  const ImVec2 screen = ImGui::GetMainViewport()->Size;
  const ImVec2 def    = panel.default_pixels_cai(screen, scale);
  const ImVec2 min_size(panel.min_size_cai().x * scale, panel.min_size_cai().y * scale);
  const bool   reset  = pending_reset_id_cai() == panel.id_cai() || geometry.width <= 0;
  ImVec2       place(static_cast<float>(geometry.left), static_cast<float>(geometry.top));
  if (reset)
  {
    place = panel.first_place_cai() == panel_cai::first_place::top_right ? ImVec2(screen.x - def.x - 20.0f, 40.0f)
                                                                         : ImVec2((screen.x - def.x) * 0.5f, (screen.y - def.y) * 0.5f);
    if (pending_reset_id_cai() == panel.id_cai())
      pending_reset_id_cai().clear();
  }
  const ImGuiCond when = reset ? ImGuiCond_Always : ImGuiCond_FirstUseEver;
  ImGui::SetNextWindowPos(ImVec2(std::max(0.0f, place.x), std::max(0.0f, place.y)), when);
  ImGui::SetNextWindowSize(reset ? def : ImVec2(static_cast<float>(geometry.width), static_cast<float>(geometry.height)), when);
  // build 88: a panel that fits its content (the deck): its height is fixed to that (+ the title)
  if (const float wanted = panel.wanted_content_height_cai(); wanted > 0.0f && !geometry.minimized)
  {
    theme::push_text_size_cai(text_size);
    const float height = wanted + ImGui::GetFrameHeight();
    theme::pop_text_size_cai();
    ImGui::SetNextWindowSizeConstraints(ImVec2(min_size.x, height), ImVec2(panel.max_size_cai().x * scale, height));
  }
  else
    ImGui::SetNextWindowSizeConstraints(min_size, ImVec2(panel.max_size_cai().x * scale, panel.max_size_cai().y * scale));
  if (const float alpha = panel.window_bg_alpha_cai(); alpha < 1.0f)
    ImGui::SetNextWindowBgAlpha(alpha);
  ImGui::SetNextWindowCollapsed(geometry.minimized, ImGuiCond_FirstUseEver);

  // step 2: the window ("###id" keeps it the same window when the title changes)
  bool              open  = true;
  const std::string title = panel.title_cai() + "###" + panel.id_cai();
  if (pending_focus_id_cai() == panel.id_cai())   // build 54: brought in front
  {
    ImGui::SetNextWindowFocus();
    ImGui::SetNextWindowCollapsed(false);
    pending_focus_id_cai().clear();
  }
  theme::push_text_size_cai(text_size);   // before Begin: the title bar follows too
  const bool        shown = ImGui::Begin(title.c_str(), &open, ImGuiWindowFlags_NoSavedSettings);
  if (shown)
  {
    panel.ui_draw_cai();
    ui_panel_notes_cai(panel);   // build 79
  }
  // build 44: the active (focused) window gets an orange frame
  ui_active_window_frame_cai(shown && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows));

  // step 3: remember where it is now
  const ImVec2 pos  = ImGui::GetWindowPos();
  const ImVec2 size = ImGui::GetWindowSize();
  geometry.left      = static_cast<int>(pos.x);
  geometry.top       = static_cast<int>(pos.y);
  geometry.minimized = ImGui::IsWindowCollapsed();
  if (!geometry.minimized)
  {
    geometry.width  = static_cast<int>(size.x);
    geometry.height = static_cast<int>(size.y);
  }
  geometry.open = open;
  ImGui::End();
  theme::pop_text_size_cai();
  return open;
}

} // namespace mx::ui
