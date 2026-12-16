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

#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"

namespace mx::ui
{
namespace mo = mx::objects;

void object_preview_cai::send_cai(std::optional<std::pair<int, int>> pick)
{
  if (m_width <= 0 || m_height <= 0 || (m_file.empty() && m_real.empty()))
    return;
  mo::preview_request r;
  r.file        = m_file;
  r.real        = m_real;
  r.mission_dir = m_mission_dir;
  r.view        = m_view;
  r.width       = m_width;
  r.height      = m_height;
  r.pick_px     = pick;
  m_waiting     = m_service.request_cai(m_client, std::move(r));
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
    m_has_picture = false;
    ui_wrapped_text_cai("Select a 3D object, a scenery instance or a marker to see it here.", &theme::k_text_dim);
    ImGui::EndChild();
    ImGui::PopID();
    return;
  }

  // step 2: a new object: a fresh view; the main-thread lookup (X-Plane's library)
  bool changed = false;
  if (file != m_file || real != m_real || mission_dir != m_mission_dir)
  {
    m_file        = file;
    m_mission_dir = mission_dir;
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
  if (auto r = m_service.take_result_cai(m_client); r && r->generation >= m_floor)
  {
    const bool latest = r->generation == m_waiting;   // older: the view moved on since (dragging)
    if (latest)
      m_waiting = 0;
    if (r->ok)
    {
      m_texture.upload_cai(r->image.rgba, r->image.width, r->image.height);
      if (latest)
        m_view = r->view;   // after a double-click: the zoomed-in view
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
    draw->AddImage(ImTextureRef(m_texture.id_cai()), p0, ImVec2(p0.x + m_texture.width_cai(), p0.y + m_texture.height_cai()));
  else
    draw->AddRectFilled(p0, p1, IM_COL32(40, 45, 53, 255));
  if (!m_has_picture)
  {
    const bool        failed = m_waiting == 0 && !m_last.ok && m_last.generation != 0;
    const std::string text   = failed ? m_last.error : std::string("loading...");
    draw->AddText(ImVec2(p0.x + 10, p0.y + 10), failed ? IM_COL32(255, 190, 90, 255) : IM_COL32(220, 220, 220, 255), text.c_str());
  }
  else if (m_waiting != 0)
    draw->AddText(ImVec2(p0.x + 8, p0.y + 6), IM_COL32(220, 220, 220, 200), "...");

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
  if (ui_button_cai(ICON_FA_CARET_LEFT "##l", btn, m_has_picture))
  {
    m_view.yaw_deg += k_preview_turn_step_deg;
    again = true;
  }
  ImGui::SameLine();
  if (ui_button_cai(ICON_FA_CARET_RIGHT "##r", btn, m_has_picture))
  {
    m_view.yaw_deg -= k_preview_turn_step_deg;
    again = true;
  }
  ImGui::SameLine();
  if (ui_button_cai(ICON_FA_PLUS "##in", btn, m_has_picture))
  {
    m_view.zoom = std::min(m_view.zoom * k_preview_zoom_step, mo::k_preview_zoom_max);
    again       = true;
  }
  ImGui::SameLine();
  if (ui_button_cai(ICON_FA_MINUS "##out", btn, m_has_picture))
  {
    m_view.zoom = std::max(m_view.zoom / k_preview_zoom_step, mo::k_preview_zoom_min);
    again       = true;
  }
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
