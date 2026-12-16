#pragma once
// =====================================================================================
// ui/common/object_preview.hpp
// Developer: Snagar.Dev
//
// Role:
//   The 3D object preview pane (step 14b-1), used at the bottom of the Inspector and of
//   the 3D object browser. Shows the picture the preview worker drew, and its controls:
//     drag            turn the object (left / right, up / down)
//     mouse wheel     zoom
//     double-click    zoom in on the point clicked
//     ◀ ▶ + − Reset   the same with buttons (VR, no wheel)
//   Under the picture: the size (width × length × height), the triangles, notes (LODs,
//   animation, "textures: later").
//
// Nothing heavy here: a change of the file or the view sends a request to the worker
// (core/objects/preview_service); a finished picture is uploaded to a texture.
//
// Functions:
//   ui_draw_cai() - the pane in the space given. "file" "" = nothing selected.
//   resolve_main  - optional: finds a virtual path on the main thread (the plugin:
//                   X-Plane's library lookup).
// =====================================================================================

#include <filesystem>
#include <functional>
#include <string>

#include <imgui.h>

#include "core/objects/preview_service.hpp"
#include "ui/common/gl_texture.hpp"

namespace mx::ui
{

// Turn and zoom steps of the buttons and the wheel.
inline constexpr double k_preview_turn_step_deg = 15.0;
inline constexpr double k_preview_zoom_step     = 1.25;
// Degrees turned per pixel dragged.
inline constexpr double k_preview_drag_deg_per_px = 0.5;
// While dragging / zooming (D65): at most this many new pictures a second, at this scale
// of the pane (fewer and smaller textures: X-Plane makes a new texture for each); one
// full-size picture once the mouse rests this long.
inline constexpr double k_preview_drag_fps    = 30.0;
inline constexpr double k_preview_drag_scale  = 0.5;
inline constexpr double k_preview_settle_sec  = 0.15;
// A button held this long turns / zooms continuously (fix2): degrees a second, and the
// zoom factor a second.
inline constexpr double k_preview_hold_after_sec   = 0.25;
inline constexpr double k_preview_hold_deg_per_sec = 90.0;
inline constexpr double k_preview_hold_zoom_per_sec = 2.0;

// object_preview_cai
// Role: see the file comment.
class object_preview_cai
{
public:
  explicit object_preview_cai(mx::objects::preview_service_cai& service) : m_service(service), m_client(service.client_cai()) {}

  // "real": the file when the caller already knows it (the browser); "" = find it.
  void ui_draw_cai(const char* id, const std::string& file, const std::filesystem::path& real, const std::filesystem::path& mission_dir,
                   ImVec2 size);

  std::function<std::filesystem::path(const std::string&)> resolve_main;

private:
  void send_cai(std::optional<std::pair<int, int>> pick = std::nullopt, bool low = false);

  mx::objects::preview_service_cai& m_service;
  int                               m_client{ 0 };
  gl_texture_cai                    m_texture;

  // what is asked for now
  std::string                m_file;
  std::filesystem::path      m_real;         // the file to draw (given, or found by resolve_main)
  std::filesystem::path      m_real_given;   // what the caller gave: the "new object?" test
  std::filesystem::path      m_mission_dir;
  mx::objects::preview_view  m_view;
  int                        m_width{ 0 };
  int                        m_height{ 0 };
  std::uint64_t              m_waiting{ 0 };   // the generation not back yet (0 = none)
  std::uint64_t              m_floor{ 0 };     // results before this are for another object
  double                     m_sent_at{ 0.0 }; // ImGui time of the last request (the "loading" seconds)
  double                     m_moved_at{ -1.0e9 };   // the last drag / wheel step
  bool                       m_move_pending{ false }; // a drag / wheel step not sent yet (rate limit)
  bool                       m_shown_low{ false };    // the picture shown is a low-resolution one
  bool                       m_hold_used{ false };    // a button was held: its release is not also a click
  std::uint64_t              m_pick_generation{ 0 };  // the double-click request (its answer brings a new view)

  // what is shown
  bool                        m_has_picture{ false };
  mx::objects::preview_result m_last;   // its image is cleared after the upload
};

} // namespace mx::ui
