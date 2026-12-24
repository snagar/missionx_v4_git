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

inline bool ui_host_panel_cai(panel_cai& panel, mx::settings::window_geometry& geometry, int text_size)
{
  // step 1: where and how big (the remembered geometry, or the panel's default)
  const float  scale = theme::layout_scale_cai(text_size);
  const ImVec2 def(panel.default_size_cai().x * scale, panel.default_size_cai().y * scale);
  const ImVec2 min_size(panel.min_size_cai().x * scale, panel.min_size_cai().y * scale);
  ImGui::SetNextWindowPos(ImVec2(static_cast<float>(geometry.left), static_cast<float>(geometry.top)), ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowSize(geometry.width > 0 ? ImVec2(static_cast<float>(geometry.width), static_cast<float>(geometry.height)) : def,
                           ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowSizeConstraints(min_size, ImVec2(k_max_window_width, k_max_window_height));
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
