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
#include <misc/cpp/imgui_stdlib.h>

#include "core/db/xp_db_service.hpp"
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
  if (ui_icon_button_cai("##show_labels", ICON_FA_TAG, theme::k_button, s.map_show_labels))
    s.map_show_labels = !s.map_show_labels;
  if (ImGui::IsItemHovered())
    ui_tooltip_cai(s.map_show_labels ? "Hide the labels (mission markers and airports)" : "Show the labels (mission markers and airports)");
  ImGui::SameLine();
  // build 38: the airports, and a menu for the small ones
  if (ui_icon_button_cai("##show_airports", ICON_FA_PLANE_DEPARTURE, theme::k_button, s.map_show_airports))
    s.map_show_airports = !s.map_show_airports;
  if (ImGui::IsItemHovered())
    ui_tooltip_cai(s.map_show_airports ? "Hide the airports" : "Show the airports (more appear as you zoom in)");
  ImGui::SameLine(0.0f, 1.0f);
  if (ui_button_cai(ICON_FA_CARET_DOWN "##airport_kinds"))
    ImGui::OpenPopup("##airport_kinds_menu");
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Which airports");
  if (ImGui::BeginPopup("##airport_kinds_menu"))
  {
    ImGui::BeginDisabled(!s.map_show_airports);
    ImGui::Checkbox("Grass, dirt and gravel strips", &s.map_show_strips);
    ImGui::Checkbox("Heliports, seaplane bases, oil rigs", &s.map_show_heliports);
    ImGui::EndDisabled();
    ImGui::Separator();
    ImGui::TextColored(theme::k_text_dim, "Blue: has an ILS.  Magenta: no ILS.");
    ImGui::TextColored(theme::k_text_dim, "Smaller airports appear as you zoom in.");
    ImGui::EndPopup();
  }
  ImGui::SameLine();
  ui_airport_search_cai();
}

void map_panel_cai::draw_airports_cai(ImDrawList* dl, bool hovered)
{
  if (m_session == nullptr || m_session->database == nullptr)
    return;
  const auto& s = m_session->settings_cai();
  m_airports.set_source_cai(m_session->database->db_file_cai(), m_session->database->busy_cai());
  if (!s.map_show_airports)
    return;
  airport_layer_options opt;
  opt.show_strips    = s.map_show_strips;
  opt.show_heliports = s.map_show_heliports;
  opt.show_labels    = s.map_show_labels;
  m_airports.draw_cai(m_view, dl, hovered, opt);
}

void map_panel_cai::go_to_airport_cai(const mx::db::airport_row& row)
{
  m_view.center_on_cai(row.lat, row.lon, std::max(m_view.state_cai().ppd, k_airport_focus_ppd));
  m_airports.mark_cai(row);
  if (m_session != nullptr)
  {
    m_session->settings_cai().map_follow_plane = false;   // or the map jumps back to the plane
    m_session->settings_cai().map_show_airports = true;
  }
  m_show_found = false;
}

// build 38: ICAO or name. Enter = the first result; the list shows up to 8.
void map_panel_cai::ui_airport_search_cai()
{
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9.0f);
  const bool enter = ImGui::InputTextWithHint("##airport_search", ICON_FA_SEARCH " ICAO or name", &m_search, ImGuiInputTextFlags_EnterReturnsTrue);
  const bool active = ImGui::IsItemActive();
  const ImVec2 below(ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y + 2.0f);
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Find an airport by ICAO or name, and go to it");
  if (m_search != m_searched)
  {
    m_searched   = m_search;
    m_found      = m_search.size() >= 2 ? m_airports.search_cai(m_search) : std::vector<mx::db::airport_row>{};
    m_show_found = !m_search.empty();
  }
  if (active)
    m_show_found = !m_search.empty();
  if (enter && !m_found.empty())
  {
    go_to_airport_cai(m_found.front());
    return;
  }
  if (!m_show_found || ImGui::IsKeyPressed(ImGuiKey_Escape))
  {
    m_show_found = false;
    return;
  }

  // the results, under the box (a window of its own so it can be clicked)
  ImGui::SetNextWindowPos(below);
  ImGui::SetNextWindowSizeConstraints(ImVec2(ImGui::GetFontSize() * 14.0f, 0.0f), ImVec2(ImGui::GetFontSize() * 30.0f, FLT_MAX));
  const ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                 ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing;
  if (ImGui::Begin("##airport_results", nullptr, flags))
  {
    if (m_search.size() < 2)
      ImGui::TextColored(theme::k_text_dim, "Type 2 letters or more");
    else if (m_found.empty())
      ImGui::TextColored(theme::k_warn_text, "No airport found");
    for (const auto& a : m_found)
    {
      const std::string text = airport_layer_cai::tooltip_text_cai(a) + "##" + std::to_string(a.id);
      if (ImGui::Selectable(text.c_str()))
        go_to_airport_cai(a);
    }
    // a click elsewhere closes the list
    if (!active && !ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
      m_show_found = false;
  }
  ImGui::End();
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
