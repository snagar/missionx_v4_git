// =====================================================================================
// ui/common/object_preview.cpp
// Developer: Snagar.Dev
//
// Role:
//   The 3D object preview pane (see object_preview.hpp).
// =====================================================================================

#include "ui/common/object_preview.hpp"

#include <algorithm>
#include <cmath>

#include <IconsFontAwesome5.h>
#include <fmt/format.h>

#include "core/log/log.hpp"
#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"

namespace mx::ui
{
namespace mo = mx::objects;

void object_preview_cai::send_cai(std::optional<std::pair<int, int>> pick, bool low)
{
  if (m_width <= 0 || m_height <= 0 || (m_file.empty() && m_real.empty()))
    return;
  mo::preview_request r;
  r.file        = m_file;
  r.real        = m_real;
  r.mission_dir = m_mission_dir;
  r.view        = m_view;
  r.width       = low ? std::max(16, static_cast<int>(m_width * k_preview_drag_scale)) : m_width;
  r.height      = low ? std::max(16, static_cast<int>(m_height * k_preview_drag_scale)) : m_height;
  r.pick_px     = pick;
  m_waiting     = m_service.request_cai(m_client, std::move(r));
  if (pick)
    m_pick_generation = m_waiting;
  m_sent_at     = ImGui::GetTime();
}

void object_preview_cai::ui_draw_cai(const char* id, const std::string& file, const std::filesystem::path& real,
                                     const std::filesystem::path& mission_dir, ImVec2 size)
{
  ImGui::PushID(id);
  ImGui::BeginChild("##preview", size, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

  // step 1: nothing selected
  if (file.empty() && real.empty())
  {
    m_file.clear();
    m_real.clear();
    m_real_given.clear();
    m_has_picture = false;
    ui_wrapped_text_cai("Select a 3D object, a scenery instance or a marker to see it here.", &theme::k_text_dim);
    ImGui::EndChild();
    ImGui::PopID();
    return;
  }

  // step 2: a new object: a fresh view; the main-thread lookup (X-Plane's library)
  bool changed = false;
  // compare with what the caller gave ("real" may be ""), not with the path the lookup
  // found: comparing with that saw a "new object" every frame (fix2)
  if (file != m_file || real != m_real_given || mission_dir != m_mission_dir)
  {
    m_file        = file;
    m_mission_dir = mission_dir;
    m_real_given  = real;
    m_real        = real;
    if (m_real.empty() && resolve_main && !file.empty())
      m_real = resolve_main(file);
    m_view        = {};
    m_has_picture = false;
    changed       = true;
  }

  // step 3: the layout: buttons row, the picture, the info line
  const float row_h   = ImGui::GetFrameHeightWithSpacing();
  const float info_h  = ImGui::GetTextLineHeightWithSpacing() * 2.0f;
  const ImVec2 avail  = ImGui::GetContentRegionAvail();
  const int    pic_w  = std::max(32, static_cast<int>(avail.x));
  const int    pic_h  = std::max(32, static_cast<int>(avail.y - row_h - info_h));
  if (std::abs(pic_w - m_width) > 2 || std::abs(pic_h - m_height) > 2)
  {
    m_width  = pic_w;
    m_height = pic_h;
    changed  = true;
  }
  if (changed)
  {
    send_cai();
    if (m_has_picture == false)
      m_floor = m_waiting;   // results older than this are for the object shown before
  }

  // step 4: a finished picture
  auto taken = m_service.take_result_cai(m_client);
  if (taken && taken->generation < m_floor)
    LOG_TRACE(objects, "pane {}: answer #{} dropped: for the object shown before", m_client, taken->generation);
  if (auto& r = taken; r && r->generation >= m_floor)
  {
    const bool latest = r->generation == m_waiting;   // older: the view moved on since (dragging)
    LOG_TRACE(objects, "pane {}: answer #{} ({}){}", m_client, r->generation, r->ok ? "picture" : r->error, latest ? "" : ", not the latest: view kept");
    if (latest)
      m_waiting = 0;
    if (r->ok)
    {
      const double t0 = ImGui::GetTime();
      m_texture.upload_cai(r->image.rgba, r->image.width, r->image.height);
      m_shown_low = r->image.width < m_width;
      LOG_TRACE(objects, "pane {}: picture #{} {}x{} uploaded in {:.2f} ms", m_client, r->generation, r->image.width, r->image.height,
                (ImGui::GetTime() - t0) * 1000.0);
      if (r->generation == m_pick_generation)
        m_view = r->view;   // a double-click: the zoomed-in view (other answers keep the view the user moved to)
      m_has_picture = true;
    }
    else
      m_has_picture = false;
    r->image.rgba.clear();
    r->image.rgba.shrink_to_fit();
    m_last = std::move(*r);
  }

  // step 5: the picture, and the mouse on it
  const ImVec2 p0 = ImGui::GetCursorScreenPos();
  ImGui::InvisibleButton("##pic", ImVec2(static_cast<float>(pic_w), static_cast<float>(pic_h)));
  const bool  hovered = ImGui::IsItemHovered();
  ImDrawList* draw    = ImGui::GetWindowDrawList();
  const ImVec2 p1(p0.x + pic_w, p0.y + pic_h);
  if (m_has_picture && m_texture.valid_cai())
    draw->AddImage(ImTextureRef(m_texture.id_cai()), p0, p1);   // a low-resolution picture is scaled up
  else
    draw->AddRectFilled(p0, p1, IM_COL32(40, 45, 53, 255));
  if (!m_has_picture)
  {
    // loading: what the worker is doing and for how long; past the timeout, say so
    const bool   failed  = m_waiting == 0 && !m_last.ok && m_last.generation != 0;
    const double waited  = ImGui::GetTime() - m_sent_at;
    std::string  stage   = m_service.stage_cai(m_client);
    if (stage.empty())
      stage = "waiting for the worker";
    std::string text;
    if (failed)
      text = m_last.error;
    else if (waited > mo::k_preview_timeout_sec)
      text = fmt::format("No answer after {:.0f} s (last step: {}).\nTurn on Log level \"trace\" (3D objects) in Settings and try again.", waited, stage);
    else
      text = fmt::format("loading: {} ({:.0f} s)", stage, waited);
    draw->AddText(ImVec2(p0.x + 10, p0.y + 10), failed ? IM_COL32(255, 190, 90, 255) : IM_COL32(220, 220, 220, 255), text.c_str());
  }
  else if (m_waiting != 0)
    draw->AddText(ImVec2(p0.x + 8, p0.y + 6), IM_COL32(220, 220, 220, 200), "...");

  // trace on for 3D objects: a red chip (trace slows the preview, fix2)
  if (mx::log::trace_on_cai(mx::log::trace_cat::objects))
  {
    const char*  chip = "TRACE";
    const ImVec2 ts   = ImGui::CalcTextSize(chip);
    const ImVec2 c0(p1.x - ts.x - 14.0f, p0.y + 6.0f);
    const ImVec2 c1(p1.x - 6.0f, p0.y + 8.0f + ts.y);
    draw->AddRectFilled(c0, c1, IM_COL32(200, 30, 30, 235), 4.0f);
    draw->AddText(ImVec2(c0.x + 4.0f, c0.y + 1.0f), IM_COL32(255, 255, 255, 255), chip);
    if (ImGui::IsMouseHoveringRect(c0, c1))
      ui_tooltip_cai("Trace logging is on for 3D objects: it writes a lot and slows the preview.\n"
                     "Set the log level back to info in Settings when you are done.");
  }

  if (m_has_picture)
  {
    bool again = false;
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 1.0f))
    {
      const ImVec2 d = ImGui::GetIO().MouseDelta;
      m_view.yaw_deg -= d.x * k_preview_drag_deg_per_px;
      m_view.pitch_deg = std::clamp(m_view.pitch_deg + d.y * k_preview_drag_deg_per_px, -85.0, 85.0);
      again            = d.x != 0.0f || d.y != 0.0f;
    }
    if (hovered && ImGui::GetIO().MouseWheel != 0.0f)
    {
      m_view.zoom = std::clamp(m_view.zoom * std::pow(k_preview_zoom_step, ImGui::GetIO().MouseWheel), mo::k_preview_zoom_min, mo::k_preview_zoom_max);
      again       = true;
    }
    // drag and wheel: rate-limited, at low resolution (D65); full size once the mouse rests
    const double now = ImGui::GetTime();
    if (again)
    {
      m_moved_at     = now;
      m_move_pending = true;
      again          = false;
    }
    if (m_move_pending && now - m_sent_at >= 1.0 / k_preview_drag_fps)
    {
      send_cai(std::nullopt, true);
      m_move_pending = false;
    }
    else if (!m_move_pending && m_shown_low && m_waiting == 0 && now - m_moved_at >= k_preview_settle_sec)
      send_cai();   // the full-size picture
    if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
    {
      const ImVec2 m = ImGui::GetIO().MousePos;
      send_cai(std::make_pair(static_cast<int>(m.x - p0.x), static_cast<int>(m.y - p0.y)));
      again = false;
    }
    if (again)
      send_cai();
  }

  // step 6: the buttons (VR: no wheel, no drag needed)
  const ImVec2 btn(ImGui::GetFrameHeight() * 1.4f, 0.0f);
  bool         again = false;
  // a click: one step; held past k_preview_hold_after_sec: continuous, the same smooth
  // path as dragging (fix2)
  auto lmbda_hold = [&](const char* label, auto step, auto hold) {
    const bool clicked = ui_button_cai(label, btn, m_has_picture);
    if (ImGui::IsItemActive() && ImGui::GetIO().MouseDownDuration[0] >= k_preview_hold_after_sec)
    {
      hold(static_cast<double>(ImGui::GetIO().DeltaTime));
      m_moved_at     = ImGui::GetTime();
      m_move_pending = true;
      m_hold_used    = true;
    }
    if (clicked)
    {
      if (!m_hold_used)
      {
        step();
        again = true;
      }
      m_hold_used = false;
    }
  };
  lmbda_hold(
    ICON_FA_CARET_LEFT "##l", [&] { m_view.yaw_deg += k_preview_turn_step_deg; },
    [&](double dt) { m_view.yaw_deg += k_preview_hold_deg_per_sec * dt; });
  ImGui::SameLine();
  lmbda_hold(
    ICON_FA_CARET_RIGHT "##r", [&] { m_view.yaw_deg -= k_preview_turn_step_deg; },
    [&](double dt) { m_view.yaw_deg -= k_preview_hold_deg_per_sec * dt; });
  ImGui::SameLine();
  lmbda_hold(
    ICON_FA_PLUS "##in", [&] { m_view.zoom = std::min(m_view.zoom * k_preview_zoom_step, mo::k_preview_zoom_max); },
    [&](double dt) { m_view.zoom = std::min(m_view.zoom * std::pow(k_preview_hold_zoom_per_sec, dt), mo::k_preview_zoom_max); });
  ImGui::SameLine();
  lmbda_hold(
    ICON_FA_MINUS "##out", [&] { m_view.zoom = std::max(m_view.zoom / k_preview_zoom_step, mo::k_preview_zoom_min); },
    [&](double dt) { m_view.zoom = std::max(m_view.zoom / std::pow(k_preview_hold_zoom_per_sec, dt), mo::k_preview_zoom_min); });
  ImGui::SameLine();
  if (ui_button_cai("Reset", ImVec2(0, 0), m_has_picture))
  {
    m_view = {};
    again  = true;
  }
  if (again)
    send_cai();
  ImGui::SameLine();
  ImGui::TextColored(theme::k_text_dim, "drag: turn   wheel: zoom   double-click: closer");

  // step 7: what it is
  if (m_has_picture)
  {
    ImGui::Text("%.1f x %.1f x %.1f m  (width x length x height)   %zu triangles", m_last.size_m[0], m_last.size_m[2], m_last.size_m[1], m_last.triangles);
    std::string notes = "untextured (textures come later)";
    if (m_last.lod_count > 1)
      notes += fmt::format(", the nearest of {} LODs", m_last.lod_count);
    if (m_last.has_animation)
      notes += ", animated parts at rest";
    ImGui::TextColored(theme::k_text_dim, "%s", notes.c_str());
  }
  ImGui::EndChild();
  ImGui::PopID();
}

} // namespace mx::ui
