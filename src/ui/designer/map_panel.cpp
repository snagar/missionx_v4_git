// =====================================================================================
// ui/designer/map_panel.cpp
// Developer: Snagar.Dev
//
// Role:
//   The Designer's Map window (see map_panel.hpp).
// =====================================================================================

#include "ui/designer/map_panel.hpp"

#include <algorithm>
#include <optional>

#include <imgui.h>

#include <IconsFontAwesome5.h>

#include "core/log/log.hpp"
#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"

namespace mx::ui
{

namespace
{

ImU32 cue_im_color_cai(const mx::map::cue_shape& s)
{
  const auto c = mx::map::cue_color_cai(s, false);
  return IM_COL32(static_cast<int>(c[0] * 255.0f), static_cast<int>(c[1] * 255.0f), static_cast<int>(c[2] * 255.0f),
                  static_cast<int>(c[3] * 255.0f));
}

} // namespace

void map_panel_cai::show_leg_cai(const std::string& leg_id)
{
  m_focus_leg = leg_id;
  if (m_session != nullptr && m_session->has_mission_cai())
  {
    mx::designer::item_ref r;
    r.kind = mx::designer::item_kind::leg;
    r.leg  = leg_id;
    r.id   = leg_id;
    m_session->doc_cai().select_cai(r);
  }
}

void map_panel_cai::update_overlay_cai()
{
  namespace mm = mx::map;
  m_clock += static_cast<double>(ImGui::GetIO().DeltaTime);
  if (m_session == nullptr || !m_session->has_mission_cai())
  {
    m_view.set_overlay_cai({});
    return;
  }
  // the 2D map cues of the edited mission: everything on, Designer mode
  m_cue_settings.map_cues_designer = true;
  m_cue_settings.map_cue_designer  = mx::settings::k_default_map_cue_designer;
  mm::cue_inputs in;
  in.now_sec        = m_clock;
  in.designer_shown = true;
  in.edited         = &m_session->doc_cai().mission_cai();
  in.selected_leg   = m_session->doc_cai().selected_cai().leg;
  in.sim            = m_sim;
  m_cues.update_cai(in);

  std::vector<map_overlay_item> items;
  const auto                    to_pts = [](const mm::cue_shape& s) {
    std::vector<std::pair<double, double>> p;
    for (const auto& g : s.points)
      p.emplace_back(g.lat, g.lon);
    return p;
  };
  std::optional<std::pair<double, double>> focus;
  for (const auto& s : m_cues.shapes_cai())
  {
    map_overlay_item it;
    it.color = cue_im_color_cai(s);
    switch (s.kind)
    {
      case mm::cue_kind::route:
      case mm::cue_kind::task_line:
        it.kind   = map_overlay_kind::line;
        it.points = to_pts(s);
        break;
      case mm::cue_kind::task_area:
      case mm::cue_kind::hover_ring:
      case mm::cue_kind::land_ring:
      case mm::cue_kind::trigger_area:
      {
        it.kind   = s.closed ? map_overlay_kind::ring : map_overlay_kind::line;
        it.points = to_pts(s);
        items.push_back(it);
        if (s.kind == mm::cue_kind::task_area)   // each task: a small star at its centre
        {
          map_overlay_item st;
          st.kind  = map_overlay_kind::star_small;
          st.color = s.dim ? IM_COL32(150, 170, 200, 255) : IM_COL32(120, 200, 255, 255);
          const auto c = mm::cue_label_at_cai(s);
          st.points.emplace_back(c.lat, c.lon);
          items.push_back(std::move(st));
        }
        continue;
      }
      case mm::cue_kind::target:   // the leg's mandatory target: a big star
        it.kind  = map_overlay_kind::star_big;
        it.color = s.dim ? IM_COL32(230, 200, 120, 255) : IM_COL32(255, 170, 0, 255);
        it.label = s.label;
        it.points = to_pts(s);
        if (!s.dim && !s.points.empty())
          focus = std::make_pair(s.points[0].lat, s.points[0].lon);
        break;
      case mm::cue_kind::start:
        it.kind   = map_overlay_kind::plane;
        it.color  = IM_COL32(40, 120, 230, 255);
        it.points = to_pts(s);
        it.heading_deg = static_cast<float>(m_session->doc_cai().mission_cai().start.heading_deg.value_or(0.0));
        break;
      case mm::cue_kind::marker:
      case mm::cue_kind::instance:
        it.kind   = s.points.size() > 1 ? map_overlay_kind::ring : map_overlay_kind::dot;
        it.points = to_pts(s);
        break;
    }
    items.push_back(std::move(it));
  }
  // stars last: drawn on top of the lines
  std::stable_partition(items.begin(), items.end(), [](const map_overlay_item& i) {
    return i.kind == map_overlay_kind::line || i.kind == map_overlay_kind::ring || i.kind == map_overlay_kind::dot;
  });
  m_view.set_overlay_cai(std::move(items));

  // a leg's Map icon: centre once its (bright) target is known
  if (!m_focus_leg.empty() && in.selected_leg == m_focus_leg && focus)
  {
    m_view.center_on_cai(focus->first, focus->second, std::max(m_view.state_cai().ppd, k_map_focus_ppd));
    m_focus_leg.clear();
  }
}

// build 36: the plane on the map: read every frame (the map is drawn every frame anyway),
// shown when the setting is on; "follow" keeps the map centred on it.
void map_panel_cai::update_plane_cai()
{
  if (m_session == nullptr || m_sim == nullptr || !m_sim->is_ready_cai() || !m_session->settings_cai().map_show_plane)
  {
    m_view.set_plane_cai(std::nullopt);
    return;
  }
  const auto                       p = m_sim->plane_cai();
  world_map_view_cai::plane_marker pm;
  pm.lat         = p.lat;
  pm.lon         = p.lon;
  pm.heading_deg = static_cast<float>(p.heading_deg);
  pm.span_m      = static_cast<float>(m_sim->wing_span_m_cai());
  m_view.set_plane_cai(pm);
  if (m_session->settings_cai().map_follow_plane)
    m_view.center_on_cai(p.lat, p.lon);
}

void map_panel_cai::ui_plane_tools_cai()
{
  if (m_session == nullptr)
    return;
  auto& s = m_session->settings_cai();
  if (ui_icon_button_cai("##show_plane", ICON_FA_PLANE, theme::k_button, s.map_show_plane))
    s.map_show_plane = !s.map_show_plane;
  if (ImGui::IsItemHovered())
    ui_tooltip_cai(s.map_show_plane ? "Hide the plane" : "Show the plane (to scale when zoomed in close)");
  ImGui::SameLine();
  if (ui_icon_button_cai("##follow_plane", ICON_FA_CROSSHAIRS, theme::k_button, s.map_follow_plane, s.map_show_plane))
    s.map_follow_plane = !s.map_follow_plane;
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(s.map_follow_plane ? "Stop following the plane" : "Follow the plane: keep it in the centre");
  ImGui::SameLine();
  // build 37: the mission markers and their labels
  if (ui_icon_button_cai("##show_markers", ICON_FA_MAP_MARKER_ALT, theme::k_button, s.map_show_markers))
    s.map_show_markers = !s.map_show_markers;
  if (ImGui::IsItemHovered())
    ui_tooltip_cai(s.map_show_markers ? "Hide the mission markers (target, tasks, start)" : "Show the mission markers (target, tasks, start)");
  ImGui::SameLine();
  if (ui_icon_button_cai("##show_labels", ICON_FA_TAG, theme::k_button, s.map_show_labels, s.map_show_markers))
    s.map_show_labels = !s.map_show_labels;
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(s.map_show_labels ? "Hide the labels" : "Show the labels");
}

void map_panel_cai::ui_draw_cai()
{
  update_overlay_cai();
  update_plane_cai();
  if (m_session != nullptr)
  {
    m_view.show_overlay = m_session->settings_cai().map_show_markers;
    m_view.show_labels  = m_session->settings_cai().map_show_labels;
  }
  m_view.ui_draw_cai("designer_map");
}

} // namespace mx::ui
