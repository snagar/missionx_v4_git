// =====================================================================================
// ui/designer/map_panel.cpp
// Developer: Snagar.Dev
//
// Role:
//   The Designer's Map window (see map_panel.hpp).
// =====================================================================================

#include "ui/designer/map_panel.hpp"
#include "core/flightplan/route_parser.hpp"
#include "ui/flight/flight_panel.hpp"

#include "core/generate/leg_builder.hpp"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <optional>

#include <fmt/format.h>

#include <imgui.h>
#include <imgui_internal.h>   // build 70 fix2: CursorMaxPos: floating cards do not grow the window

#include <IconsFontAwesome5.h>
#include <misc/cpp/imgui_stdlib.h>

#include "core/db/xp_db_service.hpp"
#include "core/designer/edit_ops.hpp"
#include "core/mission/defaults.hpp"
#include "core/log/log.hpp"
#include "ui/common/colors.hpp"
#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"
#include "core/db/sqlite_db.hpp"
#include "core/util/status_board.hpp"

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

// build 87: the cue shapes as map overlay items (the Designer's mission and a flight's targets)
std::vector<map_overlay_item> overlay_from_cues_cai(const std::vector<mx::map::cue_shape>& shapes, double start_heading_deg,
                                                   std::optional<std::pair<double, double>>* focus)
{
  namespace mm = mx::map;
  std::vector<map_overlay_item> items;
  std::optional<std::pair<double, double>> no_focus;
  if (focus == nullptr)
    focus = &no_focus;
  const auto                    to_pts = [](const mm::cue_shape& s) {
    std::vector<std::pair<double, double>> p;
    for (const auto& g : s.points)
      p.emplace_back(g.lat, g.lon);
    return p;
  };
  for (const auto& s : shapes)
  {
    map_overlay_item it;
    it.color = cue_im_color_cai(s);
    switch (s.kind)
    {
      case mm::cue_kind::route:
      case mm::cue_kind::task_line:
      case mm::cue_kind::search_area:   // build 98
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
          st.color = s.dim ? color::u32_cai(color::mx_task_star_dim) : color::u32_cai(color::mx_task_star);
          const auto c = mm::cue_label_at_cai(s);
          st.points.emplace_back(c.lat, c.lon);
          items.push_back(std::move(st));
        }
        continue;
      }
      case mm::cue_kind::target:   // the leg's mandatory target: a big star
        it.kind  = map_overlay_kind::star_big;
        it.color = s.dim ? color::u32_cai(color::mx_target_star_dim) : color::u32_cai(color::mx_target_star);
        it.label = s.label;
        it.points = to_pts(s);
        if (!s.dim && !s.points.empty())
          *focus = std::make_pair(s.points[0].lat, s.points[0].lon);
        break;
      case mm::cue_kind::start:
        it.kind   = map_overlay_kind::plane;
        it.color  = color::u32_cai(color::mx_start_plane);
        it.points = to_pts(s);
        it.heading_deg = static_cast<float>(start_heading_deg);
        break;
      case mm::cue_kind::marker:
      case mm::cue_kind::instance:
        it.kind   = s.points.size() > 1 ? map_overlay_kind::ring : map_overlay_kind::dot;
        it.points = to_pts(s);
        break;
    }
    items.push_back(std::move(it));
  }
  return items;
}

} // namespace

void map_panel_cai::show_leg_cai(const std::string& leg_id)
{
  m_focus_leg = leg_id;
  if (designing_cai())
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
  if (m_flight_mode)
  {
    update_flight_overlay_cai();   // build 87: the running mission's targets
    return;
  }
  if (!designing_cai())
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

  std::optional<std::pair<double, double>> focus;
  std::vector<map_overlay_item> items = overlay_from_cues_cai(m_cues.shapes_cai(), m_session->doc_cai().mission_cai().start.heading_deg.value_or(0.0), &focus);
  // stars last: drawn on top of the lines
  std::stable_partition(items.begin(), items.end(), [](const map_overlay_item& i) {
    return i.kind == map_overlay_kind::line || i.kind == map_overlay_kind::ring || i.kind == map_overlay_kind::dot;
  });
  m_view.set_overlay_cai(std::move(items));

  // a leg's Map icon: centre once its (bright) target is known
  if (!m_focus_leg.empty() && in.selected_leg == m_focus_leg && focus)
  {
    update_insets_cai();
    m_view.center_on_cai(focus->first, focus->second, std::max(m_view.state_cai().ppd, k_map_focus_ppd));
    m_focus_leg.clear();
  }
}

// build 87: the running mission's targets on the Mission-X map (Settings > Mission map, opt-in;
// the map button and missionx_v4/toggle_map_targets hide / show them): the active leg's cues
// (target, areas), the 2 nm ring, the other legs that may be seen (done ones grey), the route.
// Legs not revealed yet stay hidden. The targets are kept for clicks (move the plane there).
void map_panel_cai::update_flight_overlay_cai()
{
  namespace mm = mx::map;
  m_flight_targets.clear();
  auto*       flight = m_session != nullptr ? m_session->flight_cai() : nullptr;
  const auto* runner = flight != nullptr ? flight->runner_cai() : nullptr;
  if (runner == nullptr || !m_session->settings_cai().map_flight_targets || !m_session->settings_cai().map_targets_visible)
  {
    m_view.set_overlay_cai({});
    return;
  }
  mm::cue_options options;
  options.mode = mm::cue_mode::pilot;
  options.show = m_session->settings_cai().map_cue_pilot;
  if (m_sim != nullptr && m_sim->is_ready_cai())
  {
    const auto plane = m_sim->plane_cai();
    options.plane    = mx::engine::geo_point{ plane.lat, plane.lon };
  }
  const auto& mission = runner->mission_cai();
  std::vector<map_overlay_item> items =
    runner->is_finished_cai() ? std::vector<map_overlay_item>{} : overlay_from_cues_cai(mm::build_cues_cai(*runner, options), mission.start.heading_deg.value_or(0.0), nullptr);

  // the route through the legs that may be seen, their stars, the 2 nm ring of the active one
  map_overlay_item route;
  route.kind  = map_overlay_kind::line;
  route.color = IM_COL32(120, 160, 220, 200);
  route.points.emplace_back(mission.start.lat, mission.start.lon);
  std::optional<mx::engine::geo_point> before = mx::engine::geo_point{ mission.start.lat, mission.start.lon };
  const auto* active = runner->active_leg_cai();
  int         number = 0;
  for (const auto& leg_state : runner->legs_cai())
  {
    ++number;
    if (!leg_state.revealed)
      continue;
    const auto at = runner->shown_target_cai(leg_state.id);   // build 95: the search marker when the spot is not known
    if (!at)
      continue;
    const mx::mission::leg* definition = nullptr;
    for (const auto& item : mission.flight_plan.legs)
      if (item.id == leg_state.id)
        definition = &item;
    const std::string title = definition != nullptr && definition->title ? *definition->title : leg_state.id;
    route.points.emplace_back(at->lat, at->lon);
    const bool is_active = active != nullptr && active->id == leg_state.id;
    const bool done      = leg_state.state == mx::engine::leg_state::success || leg_state.state == mx::engine::leg_state::fail ||
                      leg_state.state == mx::engine::leg_state::skipped;
    if (is_active)
    {
      map_overlay_item ring;
      ring.kind  = map_overlay_kind::ring;
      ring.color = IM_COL32(120, 160, 220, 160);
      for (const auto& point : mm::circle_points_cai(*at, k_flight_target_ring_nm * mx::engine::k_m_per_nm))
        ring.points.emplace_back(point.lat, point.lon);
      items.push_back(std::move(ring));
    }
    if (!is_active || runner->is_finished_cai())
    {
      map_overlay_item star;
      star.kind  = map_overlay_kind::star_small;
      star.color = done ? IM_COL32(150, 150, 150, 255) : color::u32_cai(color::mx_target_star);
      star.label = fmt::format("{} {}", number, title);
      star.points.emplace_back(at->lat, at->lon);
      items.push_back(std::move(star));
    }
    m_flight_targets.push_back({ fmt::format("leg {}: {}", number, title), at->lat, at->lon, before });
    before = *at;
  }
  if (route.points.size() > 1)
    items.insert(items.begin(), std::move(route));
  std::stable_partition(items.begin(), items.end(), [](const map_overlay_item& item) {
    return item.kind == map_overlay_kind::line || item.kind == map_overlay_kind::ring || item.kind == map_overlay_kind::dot;
  });
  m_view.set_overlay_cai(std::move(items));
}

// build 87: one click: centre on the plane, and zoom in to k_zoom_to_plane_level when the map is
// further out (closer: the zoom stays)
// 102 fix16: see map_panel.hpp
void map_panel_cai::reset_for_new_run_cai()
{
  const bool had = m_details.has_value() || m_procs.plate_open_cai();
  m_details.reset();
  m_card_tucked       = false;
  m_card_pop_pending  = false;
  m_procs.hide_all_cai();
  if (had)
    LOG_INFO("map: a new run: the airport card and the plate closed");
}

mx::nav::procedures_service_cai* map_panel_cai::procedures_service_cai()
{
  if (m_session == nullptr || m_session->database == nullptr)
    return nullptr;
  m_procs.set_source_cai(m_session->database->xplane_root_cai(), m_session->settings_cai().nav_data_source);
  return m_procs.service_cai();
}

void map_panel_cai::zoom_to_plane_cai()
{
  if (m_sim == nullptr || !m_sim->is_ready_cai())
    return;
  const auto  plane = m_sim->plane_cai();
  const auto  zoom  = m_view.zoom_level_cai();
  const float ppd   = zoom < k_zoom_to_plane_level ? m_view.state_cai().ppd * static_cast<float>(std::pow(2.0, k_zoom_to_plane_level - zoom))
                                                   : m_view.state_cai().ppd;
  m_view.center_on_cai(plane.lat, plane.lon, ppd);
}

// build 87: a target clicked (or a long press anywhere): the move card
void map_panel_cai::open_move_menu_cai(const std::string& label, double lat, double lon, std::optional<mx::engine::geo_point> before)
{
  mx::engine::move_request request;
  request.lat       = lat;
  request.lon       = lon;
  request.label     = label;
  request.came_from = before;
  m_move_menu       = request;
  m_move_armed      = -1;
  m_open_move_menu  = true;
}

void map_panel_cai::ui_move_menu_cai()
{
  if (m_open_move_menu)
  {
    ImGui::OpenPopup("##move_plane_menu");
    m_open_move_menu = false;
  }
  if (!m_move_menu || !ImGui::BeginPopup("##move_plane_menu"))
    return;
  auto&       request = *m_move_menu;
  const auto& s       = m_session->settings_cai();
  ImGui::TextDisabled("Move the plane to %s", request.label.c_str());
  ImGui::Separator();
  const std::string type      = m_sim != nullptr ? m_sim->plane_type_guess_cai() : std::string{};
  request.helicopter          = type == "helos";
  request.approach_agl_ft     = request.helicopter ? s.move_approach_agl_ft_helo : s.move_approach_agl_ft_plane;
  constexpr mx::engine::move_kind k_kinds[] = { mx::engine::move_kind::on_ground, mx::engine::move_kind::above, mx::engine::move_kind::before };
  for (const auto kind : k_kinds)
  {
    const int         index = static_cast<int>(kind);
    const bool        armed = m_move_armed == index && ui_clock_now_cai() - m_move_armed_at < k_move_arm_sec;
    const std::string text  = kind == mx::engine::move_kind::on_ground ? std::string(mx::engine::move_kind_text_cai(kind))
                                                                      : fmt::format("{} ({:.0f} ft above the ground, paused)",
                                                                                    mx::engine::move_kind_text_cai(kind), request.approach_agl_ft);
    if (ImGui::Selectable(armed ? fmt::format(ICON_FA_PLANE " {}: click again", text).c_str() : fmt::format(ICON_FA_PLANE " {}", text).c_str(), armed,
                          ImGuiSelectableFlags_NoAutoClosePopups))
    {
      if (!armed)
      {
        m_move_armed    = index;
        m_move_armed_at = ui_clock_now_cai();
      }
      else if (m_mover != nullptr)
      {
        request.kind   = kind;
        m_pending_move = request;   // 88 fix2: runs in the next frame loop, not in this draw
        LOG_INFO("plane move: chosen ({}), runs in the next frame", mx::engine::move_kind_text_cai(kind));
        m_move_menu.reset();
        ImGui::CloseCurrentPopup();
      }
    }
  }
  if (m_mover == nullptr)
    ImGui::TextDisabled("Moving the plane is not available here.");
  ImGui::Separator();
  if (ImGui::Selectable(ICON_FA_COPY " Copy the position"))
    copy_cai(world_map_view_cai::coord_text_cai(request.lat, request.lon));
  ImGui::EndPopup();
}

// 88 fix2: the move chosen on the map, run from the frame loop
void map_panel_cai::run_pending_move_cai()
{
  if (!m_pending_move || m_mover == nullptr)
    return;
  const mx::engine::move_request request = *m_pending_move;
  m_pending_move.reset();
  mx::engine::move_plan done;
  const bool            ok = mx::engine::execute_move_cai(*m_mover, request, done);
  // a move during a mission goes to its events too (the stats database later)
  if (auto* flight = m_session->flight_cai(); ok && flight != nullptr && flight->runner_cai() != nullptr && !flight->runner_cai()->is_finished_cai())
    flight->runner_cai()->note_event_cai(done.text);
  mx::util::status_board_instance_cai().post_cai(ok ? mx::util::status_kind::info : mx::util::status_kind::warning,
                                                  ok ? "Plane " + done.text : std::string("The plane could not be moved there (the scenery is not loaded)"));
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

// build 92: "End this leg here" on the airport card: in a flight of a generated mission, with a
// leg running, while the plane is on the ground at this airport (two clicks)
// 98 fix2: the nav chip in the map's top-left corner during a flight. The Map page: open or folded
// (remembered); the Flight page: only while its bar is folded (a click opens the bar again)
void map_panel_cai::ui_nav_chip_cai()
{
  if (!m_flight_mode || m_session == nullptr || m_session->flight_cai() == nullptr || m_session->flight_cai()->runner_cai() == nullptr)
    return;
  auto&      s      = m_session->settings_cai();
  if (m_on_flight_page && !s.nav_bar_folded)
    return;
  const bool folded = m_on_flight_page || s.nav_chip_folded;
  const float margin = ImGui::GetFontSize() * k_nav_chip_margin_em;
  const ImVec2 at(m_view.origin_cai().x + m_view.inset_left_cai() + margin, m_view.origin_cai().y + margin);
  ImVec4 rect;
  const bool clicked = mx::ui::ui_nav_chip_cai(mx::ui::nav_readout_cai(*m_session->flight_cai()->runner_cai()), at, folded, rect);
  if (rect.z > rect.x)
    m_view.add_blocked_rect_cai(ImVec2(rect.x, rect.y), ImVec2(rect.z, rect.w));
  if (!clicked)
    return;
  if (m_on_flight_page)
    s.nav_bar_folded = false;
  else
    s.nav_chip_folded = !s.nav_chip_folded;
  LOG_TRACE(ui, "map: the nav chip {}", m_on_flight_page ? "opened the bar" : (s.nav_chip_folded ? "folded" : "opened"));
}


// 114 fix1: the tools go into the map's tool row; what does not fit goes behind "..."
// (priority: 0 always shown, 1 kept longest ... 3 first to go). 114 fix2: each declares its
// width and name; in the "..." menu it is a line with its icon and name.
void map_panel_cai::add_plane_tools_cai(tool_row_cai& row)
{
  if (m_session == nullptr)
    return;
  const auto& s = m_session->settings_cai();
  using row_t   = tool_row_cai;
  // build 91: colour roles: view toggles light green when on; actions are orange
  row.add_cai({ "show_plane", 2, "Show the plane", [] { return row_t::icon_button_width_cai(ICON_FA_PLANE); },
                [this](bool in_menu) {
                  auto& settings = m_session->settings_cai();
                  if (in_menu ? row_t::menu_item_cai(ICON_FA_PLANE, "Show the plane", settings.map_show_plane, true, true)
                              : ui_icon_button_cai("##show_plane", ICON_FA_PLANE, theme::k_saved, settings.map_show_plane))
                    settings.map_show_plane = !settings.map_show_plane;
                  if (!in_menu && ImGui::IsItemHovered())
                    ui_tooltip_cai(settings.map_show_plane ? "Hide the plane" : "Show the plane (to scale when zoomed in close)");
                },
                true });
  row.add_cai({ "follow_plane", 2, "Follow the plane", [] { return row_t::icon_button_width_cai(ICON_FA_CROSSHAIRS); },
                [this](bool in_menu) {
                  auto& settings = m_session->settings_cai();
                  if (in_menu ? row_t::menu_item_cai(ICON_FA_CROSSHAIRS, "Follow the plane", settings.map_follow_plane, settings.map_show_plane, true)
                              : ui_icon_button_cai("##follow_plane", ICON_FA_CROSSHAIRS, theme::k_saved, settings.map_follow_plane, settings.map_show_plane))
                    settings.map_follow_plane = !settings.map_follow_plane;
                  if (!in_menu && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                    ui_tooltip_cai(settings.map_follow_plane ? "Stop following the plane" : "Follow the plane: keep it in the centre");
                } });
  // build 87: centre on the plane (and zoom in to level 11 when further out)
  row.add_cai({ "zoom_plane", 1, "Zoom to the plane", [] { return row_t::text_button_width_cai(ICON_FA_SEARCH_LOCATION); },
                [this](bool in_menu) {
                  const bool ready = m_sim != nullptr && m_sim->is_ready_cai();
                  if (in_menu)
                  {
                    if (row_t::menu_item_cai(ICON_FA_SEARCH_LOCATION, "Zoom to the plane", false, ready))
                      zoom_to_plane_cai();
                    return;
                  }
                  ImGui::BeginDisabled(!ready);
                  if (ui_color_button_cai(ICON_FA_SEARCH_LOCATION "##zoom_plane", ImVec2(0.0f, 0.0f), theme::k_changed))   // an action
                    zoom_to_plane_cai();
                  ImGui::EndDisabled();
                  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                    ui_tooltip_cai("Zoom to the plane: centre on it (and zoom in when the map is further out)");
                } });
  // 108 fix6: the flight plan's whole route in view (only while the map shows a plan)
  if (m_plan_mode && m_plan_line.size() >= 2)
    row.add_cai({ "zoom_plan", 1, "Zoom to the flight plan", [] { return row_t::text_button_width_cai(ICON_FA_ROUTE); },
                  [this](bool in_menu) {
                    if (in_menu ? row_t::menu_item_cai(ICON_FA_ROUTE, "Zoom to the flight plan")
                                : ui_color_button_cai(ICON_FA_ROUTE "##zoom_plan", ImVec2(0.0f, 0.0f), theme::k_changed))
                    {
                      std::vector<std::pair<double, double>> points;
                      for (const auto& p : m_plan_line)
                        points.emplace_back(p.lat, p.lon);   // the route, the alternate and the other options
                      m_session->settings_cai().map_follow_plane = false;   // or the map jumps back to the plane
                      fit_points_cai(points);
                    }
                    if (!in_menu && ImGui::IsItemHovered())
                      ui_tooltip_cai("Zoom to the flight plan: its whole route in view");
                  } });
  // build 87: the mission's targets (Settings > Mission map); the command missionx_v4/toggle_map_targets too
  if (m_flight_mode && s.map_flight_targets)
    row.add_cai({ "flight_targets", 2, "The mission's targets", [] { return row_t::icon_button_width_cai(ICON_FA_MAP_MARKER_ALT); },
                  [this](bool in_menu) {
                    auto& settings = m_session->settings_cai();
                    if (in_menu ? row_t::menu_item_cai(ICON_FA_MAP_MARKER_ALT, "The mission's targets", settings.map_targets_visible, true, true)
                                : ui_icon_button_cai("##flight_targets", ICON_FA_MAP_MARKER_ALT, theme::k_saved, settings.map_targets_visible))
                      settings.map_targets_visible = !settings.map_targets_visible;
                    if (!in_menu && ImGui::IsItemHovered())
                      ui_tooltip_cai(settings.map_targets_visible ? "Hide the mission's targets" : "Show the mission's targets");
                  } });
  // build 45: focus on the node selected in the outline (fix1: Designer only)
  if (!m_flight_mode)
  {
    row.add_cai({ "focus_sel", 2, "Focus on the selected node", [] { return row_t::icon_button_width_cai(ICON_FA_BULLSEYE); },
                  [this](bool in_menu) {
                    const auto pos  = selected_position_cai();
                    const auto lmbda_go = [this, &pos] {
                      show_point_cai(pos->first, pos->second, m_session->doc_cai().selected_cai().id.empty() ? m_session->doc_cai().selected_cai().leg
                                                                                                             : m_session->doc_cai().selected_cai().id);
                    };
                    if (in_menu)
                    {
                      if (row_t::menu_item_cai(ICON_FA_BULLSEYE, "Focus on the selected node", false, pos.has_value()) && pos)
                        lmbda_go();
                      return;
                    }
                    ImGui::BeginDisabled(!pos);
                    if (ui_icon_button_cai("##focus_sel", ICON_FA_BULLSEYE, theme::k_changed) && pos)
                      lmbda_go();
                    ImGui::EndDisabled();
                    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                      ui_tooltip_cai(pos ? "Focus on the node selected in the outline" : "Select a node with a position in the outline (start, leg, task, marker, ...)");
                  },
                  true });   // 97 fix10: the Designer's group (focus, fit)
    // build 48: zoom to the whole flight plan, or to one leg (fix1: Designer only)
    row.add_cai({ "fit_plan", 2, "Zoom to the flight plan",
                  [] { return row_t::icon_button_width_cai(ICON_FA_EXPAND_ARROWS_ALT) + 1.0f + row_t::text_button_width_cai(ICON_FA_CARET_DOWN); },
                  [this](bool in_menu) { ui_fit_plan_tools_cai(in_menu); } });
  }
  // build 37: the labels (every layer's)
  row.add_cai({ "show_labels", 3, "Labels", [] { return row_t::icon_button_width_cai(ICON_FA_TAG); },
                [this](bool in_menu) {
                  auto& settings = m_session->settings_cai();
                  if (in_menu ? row_t::menu_item_cai(ICON_FA_TAG, "Labels", settings.map_show_labels, true, true)
                              : ui_icon_button_cai("##show_labels", ICON_FA_TAG, theme::k_saved, settings.map_show_labels))
                    settings.map_show_labels = !settings.map_show_labels;
                  if (!in_menu && ImGui::IsItemHovered())
                    ui_tooltip_cai(settings.map_show_labels ? "Hide the labels (every layer)" : "Show the labels (every layer)");
                },
                true });
  // 97 fix9: in the Mission-X window the header has Notes; only the map's own window keeps one
  if (!m_flight_mode)
    row.add_cai({ "notes", 3, "Notes", [] { return row_t::text_button_width_cai(ICON_FA_STICKY_NOTE); },
                  [this](bool in_menu) {
                    notes_cai().ui_toggle_button_cai(id_cai(), true);   // build 79
                    if (in_menu)
                    {
                      ImGui::SameLine();
                      ImGui::TextUnformatted("Notes");
                    }
                  } });
  // build 55 / 71: "Details": what the map shows
  row.add_cai({ "details", 1, "Details", [] { return row_t::text_button_width_cai(ICON_FA_LAYER_GROUP " Details " ICON_FA_CARET_DOWN); },
                [this](bool in_menu) { ui_details_button_cai(in_menu); } });
  if (!m_ramp_issues.empty())   // build 62
    row.add_cai({ "ramp_warn", 1, "Ramp warnings", [this] { return row_t::text_button_width_cai(ramp_warning_label_cai().c_str()); },
                  [this](bool /*in_menu*/) { ui_ramp_warnings_cai(); } });
  // build 53: the airport search is at the start of the tool row (add_leading_tools)
  // build 51: where the procedures come from
  if (!m_flight_mode)   // fix1: set in the map window / the Designer
    row.add_cai({ "nav_source", 3, "Procedures from",
                  [this] { return row_t::text_button_width_cai(m_procs.source_button_label_cai().c_str()); },
                  [this](bool /*in_menu*/) { m_procs.ui_source_button_cai(m_session->settings_cai().nav_data_source); }, true });
}

// build 48: zoom to the whole flight plan, or to one leg (the Designer); 114 fix2: as menu lines too
void map_panel_cai::ui_fit_plan_tools_cai(bool in_menu)
{
  const bool has_mission = designing_cai();
  bool       open_legs   = false;
  if (in_menu)
  {
    if (tool_row_cai::menu_item_cai(ICON_FA_EXPAND_ARROWS_ALT, "Zoom to the flight plan", false, has_mission))
      fit_points_cai(mx::designer::ops::flight_plan_points_cai(m_session->doc_cai().mission_cai()));
    open_legs = tool_row_cai::menu_item_cai(ICON_FA_CARET_DOWN, "Zoom to the start or a leg", false, has_mission, true);
  }
  else
  {
    ImGui::BeginDisabled(!has_mission);
    if (ui_icon_button_cai("##fit_plan", ICON_FA_EXPAND_ARROWS_ALT, theme::k_button))
      fit_points_cai(mx::designer::ops::flight_plan_points_cai(m_session->doc_cai().mission_cai()));
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
      ui_tooltip_cai(has_mission ? "Zoom to the flight plan: the start and every leg" : "Open a mission first.");
    ImGui::SameLine(0.0f, 1.0f);
    open_legs = ui_button_cai(ICON_FA_CARET_DOWN "##fit_leg");
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("Zoom to the start, or to one leg");
  }
  if (open_legs)
    ImGui::OpenPopup("##fit_leg_menu");
  if (has_mission && ImGui::BeginPopup("##fit_leg_menu"))
  {
    const auto& m = m_session->doc_cai().mission_cai();
    if (ImGui::MenuItem(ICON_FA_EXPAND_ARROWS_ALT "  The whole flight plan"))
      fit_points_cai(mx::designer::ops::flight_plan_points_cai(m));
    ImGui::Separator();
    const std::string start_text = std::string(ICON_FA_PLANE_DEPARTURE "  Start") + (m.start.icao ? "  " + *m.start.icao : std::string{});
    if (ImGui::MenuItem(start_text.c_str()))
      show_point_cai(m.start.lat, m.start.lon, "Start");
    for (const auto& l : m.flight_plan.legs)
    {
      // build 73 fix1: every leg has an icon too, like the Start
      const std::string text = std::string(ICON_FA_ROUTE "  ") + l.id + (l.target.icao ? "  " + *l.target.icao : (l.title ? "  " + *l.title : std::string{}));
      if (ImGui::MenuItem(text.c_str()))
        fit_points_cai(mx::designer::ops::flight_plan_points_cai(m, l.id));
    }
    ImGui::EndPopup();
  }
}

// build 71: "Details" (the plate's button has the same name): what the map shows
void map_panel_cai::ui_details_button_cai(bool in_menu)
{
  auto& s = m_session->settings_cai();
  if (in_menu ? tool_row_cai::menu_item_cai(ICON_FA_LAYER_GROUP, "Details: what the map shows", false, true, true)
              : ui_button_cai(ICON_FA_LAYER_GROUP " Details " ICON_FA_CARET_DOWN))
    ImGui::OpenPopup("##layers_menu");
  if (!in_menu && ImGui::IsItemHovered())
    ui_tooltip_cai("What the map shows: each part on / off, how solid, its order and its options; and the procedure details");
  ImGui::SetNextWindowSizeConstraints(ImVec2(ImGui::GetFontSize() * (k_layer_menu_width_em + 1.5f), 0.0f), ImVec2(ImGui::GetFontSize() * 44.0f, FLT_MAX));   // build 74: the table fits
  if (ImGui::BeginPopup("##layers_menu"))
  {
    // build 72 fix1: the status bar (mouse position, scale, zoom) on / off
    ImGui::Checkbox("Status bar (position, scale, zoom)", &s.map_show_status_bar);
    ImGui::Separator();
    m_layers.ui_menu_cai();
    // build 71: the same list as the plate's Details button, one line here
    ImGui::Separator();
    if (ImGui::BeginMenu(ICON_FA_LIST_UL "  Procedure details"))
    {
      m_procs.ui_tags_menu_cai();
      ImGui::EndMenu();
    }
    ImGui::EndPopup();
  }
}

void map_panel_cai::draw_airports_cai(ImDrawList* dl, bool hovered, airport_pass pass)
{
  if (m_session == nullptr || m_session->database == nullptr)
    return;
  const auto& s = m_session->settings_cai();
  m_airports.set_source_cai(m_session->database->db_file_cai(), m_session->database->busy_cai());
  m_navaids.set_source_cai(m_session->database->db_file_cai(), m_session->database->busy_cai());   // build 72
  // build 63: each pass is a layer with its own switch (airports / heliports and oil rigs)
  if (pass == airport_pass::main ? !s.map_show_airports : !s.map_show_heliports)
    return;
  airport_layer_options opt;
  opt.show_strips        = s.map_show_strips;
  opt.show_heliports     = s.map_show_heliports;
  opt.show_labels        = s.map_show_labels;
  opt.detail_shift       = s.map_airports_detail;
  opt.small_detail_shift = s.map_small_detail;
  opt.category           = mission_category_cai();   // build 41: ramps that suit it are blue
  m_airports.set_marks_cai(m_selected_ramp, target_mark_cai());   // build 42
  m_airports.draw_cai(m_view, dl, hovered, opt, pass);
}

// build 63: "show from" for a layer of places: a slider from "later" to "sooner"
// build 74: a list (it sits in the layer's row of the Details table)
static void ui_detail_slider_cai(const char* id, int& shift, const char* what)
{
  const char* names[] = { "much later", "later", "a bit later", "normal", "a bit sooner", "sooner", "much sooner" };
  const int   idx     = std::clamp(shift - k_detail_shift_min, 0, 6);
  if (ImGui::BeginCombo(id, names[idx]))
  {
    for (int choice = k_detail_shift_max; choice >= k_detail_shift_min; --choice)
      if (ImGui::Selectable(names[choice - k_detail_shift_min], choice == shift))
        shift = choice;
    ImGui::EndCombo();
  }
  if (ImGui::IsItemHovered())
    ui_tooltip_cai(what);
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

constexpr const char* k_search_width_text  = "KSFO San F";   // 108 fix8: the box fits about this much
constexpr const char* k_search_narrow_text = "KSFOW";        // 114 fix1: a narrow window: an ICAO

float map_panel_cai::search_shrink_cai() const
{
  return ImGui::CalcTextSize(k_search_width_text).x - ImGui::CalcTextSize(k_search_narrow_text).x;
}

float map_panel_cai::search_width_cai(bool narrow) const
{
  const auto& style = ImGui::GetStyle();
  return ImGui::CalcTextSize(narrow ? k_search_narrow_text : k_search_width_text).x + style.FramePadding.x * 2.0f + style.ItemInnerSpacing.x
         + tool_row_cai::text_button_width_cai(ICON_FA_SEARCH);
}

// build 38: ICAO or name. Enter = the first result; the list shows up to 8.
void map_panel_cai::ui_airport_search_cai(bool narrow)
{
  // 108 fix8: about 10 characters wide; the search icon after the box (inside it, it covered the cursor)
  ImGui::SetNextItemWidth(ImGui::CalcTextSize(narrow ? k_search_narrow_text : k_search_width_text).x + ImGui::GetStyle().FramePadding.x * 2.0f);
  if (m_focus_search)   // 108 fix9: the icon was clicked with an empty box
  {
    ImGui::SetKeyboardFocusHere();
    m_focus_search = false;
  }
  bool enter = ImGui::InputTextWithHint("##airport_search", narrow ? "ICAO" : "ICAO/name", &m_search, ImGuiInputTextFlags_EnterReturnsTrue);
  const bool active = ImGui::IsItemActive();
  const ImVec2 below(ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y + 2.0f);
  const bool hovered = ImGui::IsItemHovered();
  // 108 fix9: the icon is a small button: with text it searches (as Enter), empty it puts the
  // cursor in the box
  ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
  ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
  ImGui::PushStyleColor(ImGuiCol_Text, theme::k_text_dim);
  const bool icon_clicked = ImGui::Button(ICON_FA_SEARCH "##airport_search_go");
  ImGui::PopStyleColor(2);
  if (icon_clicked)
  {
    if (m_search.empty())
      m_focus_search = true;
    else
      enter = true;
  }
  if (ImGui::IsItemHovered())
    ui_tooltip_cai(m_search.empty() ? "Find an airport by ICAO or name, and go to it" : fmt::format("Find: {}", m_search).c_str());
  else if (hovered)
    ui_tooltip_cai("Find an airport by ICAO or name, and go to it");
  if (m_search != m_searched)
  {
    m_searched   = m_search;
    m_found      = m_search.size() >= 2 ? m_airports.search_cai(m_search) : std::vector<mx::db::airport_row>{};
    m_show_found = !m_search.empty();
  }
  if (active)
    m_show_found = !m_search.empty();
  if (enter && m_search != m_searched)   // 108 fix9: the icon in the same frame as typing
  {
    m_searched = m_search;
    m_found    = m_search.size() >= 2 ? m_airports.search_cai(m_search) : std::vector<mx::db::airport_row>{};
  }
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

// build 54: the map area the airport panel (right) and the plate window (left) cover
void map_panel_cai::update_insets_cai()
{
  const float  fs    = ImGui::GetFontSize();
  const ImVec2 sz    = m_view.size_cai();
  const float  right = m_details ? std::min(fs * 20.0f, sz.x * 0.55f) + 12.0f : 0.0f;
  m_view.set_insets_cai(m_procs.window_inset_cai(m_view), right);
}

// build 54: a new plane type (Mission info, Settings > Force plane type, another plane in
// X-Plane): the airport panel sorts its ramps again and drops a random pick that no longer
// suits; the map follows every frame anyway
void map_panel_cai::follow_plane_type_cai()
{
  const auto ptype = plane_type_cai();
  if (m_type_seen && ptype.category == m_type_seen->category)
    return;
  const bool first = !m_type_seen;
  m_type_seen      = ptype;
  if (first)
    return;
  LOG_INFO("map: plane type now {} ({})", mx::db::plane_category_text_cai(ptype.category), ptype.source);
  if (m_details)
  {
    m_starts_type = ptype;
    m_starts      = mx::map::start_choices_cai(m_details->ramps, m_details->runways, ptype.category);
  }
  if (m_random_ramp && !mx::map::ramp_fits_cai(*m_random_ramp, ptype.category))
    m_random_ramp.reset();
}

// build 55: the layers, bottom to top: airports, procedures, mission markers, plane
void map_panel_cai::setup_layers_cai()
{
  if (m_layers_ready || m_session == nullptr)
    return;
  m_layers_ready = true;
  auto& s        = m_session->settings_cai();
  m_layers.bind_cai(&s.map_layer_opacity, &s.map_layer_order);

  m_layer_airports.draw    = [this](world_map_view_cai&, ImDrawList* dl, bool hovered) { draw_airports_cai(dl, hovered, airport_pass::main); };
  m_layer_airports.row_option = [this] {
    ui_detail_slider_cai("##ap_detail", m_session->settings_cai().map_airports_detail, "When smaller airports appear as you zoom in: sooner (more of them) or later (fewer).");
  };
  m_layer_airports.options = [this] {
    auto& st = m_session->settings_cai();
    ImGui::Checkbox("Grass, dirt and gravel strips", &st.map_show_strips);
    ImGui::TextColored(theme::k_text_dim, "Blue: has an ILS. Magenta: no ILS.");
  };
  // build 63: heliports, seaplane bases and oil rigs: a layer of their own
  m_layer_small.draw    = [this](world_map_view_cai&, ImDrawList* dl, bool hovered) { draw_airports_cai(dl, hovered, airport_pass::small); };
  m_layer_small.row_option = [this] {
    ui_detail_slider_cai("##small_detail", m_session->settings_cai().map_small_detail,
                         "When heliports, seaplane bases and oil rigs appear as you zoom in: sooner or later. Normal: close zoom only.");
  };
  // build 72: radio navaids
  m_layer_navaids.draw = [this](world_map_view_cai& view, ImDrawList* dl, bool) {
    m_navaids.draw_cai(view, dl, m_session->settings_cai().map_navaids_detail, [this](const std::string& ident) { return m_procs.names_fix_cai(ident); });
  };
  m_layer_navaids.click = [this](world_map_view_cai& view, ImVec2 at) {
    const auto fix = m_navaids.hit_cai(view, at);
    if (!fix)
      return false;
    if (m_plan_mode && plan_add_word)   // 103: the Flight plan page: add it to the route
    {
      m_plan_fix      = fix;
      m_plan_open_fix = true;
      return true;
    }
    m_procs.show_fix_note_cai(*fix);
    return true;
  };
  m_layer_navaids.row_option = [this] {
    ui_detail_slider_cai("##nav_detail", m_session->settings_cai().map_navaids_detail,
                         "When navaids (and the ILS lines) appear as you zoom in: sooner or later. VORs come first, then NDB and DME, then idents, then names and frequencies.");
  };
  m_layer_navaids.options = [] { ImGui::TextWrapped("Blue hexagon: VOR (square: with DME). Plum dots: NDB. Click one: its note. Names need the labels button on."); };
  // 116 fix5: the airways (the nav data in memory); while IFR routes are shown, their level too
  m_layer_airways.draw = [this](world_map_view_cai& view, ImDrawList* dl, bool hovered) {
    auto&      settings = m_session->settings_cai();
    auto*      service  = m_procs.service_cai();
    const auto index    = service != nullptr ? service->index_cai() : nullptr;
    const int  levels   = settings.map_show_airways ? settings.map_airways_levels : 0;
    m_airways.draw_cai(view, dl, index.get(), levels, m_route_airways, hovered);
  };
  // 116 fix8: a click on an airway's name (or line) highlights it; again: off
  m_layer_airways.click = [this](world_map_view_cai&, ImVec2 at) { return m_airways.click_cai(at); };
  // 116 fix6: Low / High on the layer's row: the legend and the switches
  m_layer_airways.row_option = [this] {
    auto& settings = m_session->settings_cai();
    auto  lmbda    = [&settings](const char* label, int bit, ImU32 ink, const char* tip) {
      // 116 fix7: filled in the line's colour (on) or grey (off): the legend and the switch
      const bool   on   = (settings.map_airways_levels & bit) != 0;
      const ImVec4 fill = on ? ImGui::ColorConvertU32ToFloat4(ink | IM_COL32(0, 0, 0, 255)) : ImVec4(0.55f, 0.55f, 0.55f, 1.0f);
      ImGui::PushStyleColor(ImGuiCol_Button, fill);
      ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(fill.x * 0.85f, fill.y * 0.85f, fill.z * 0.85f, 1.0f));
      ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(fill.x * 0.7f, fill.y * 0.7f, fill.z * 0.7f, 1.0f));
      ImGui::PushStyleColor(ImGuiCol_Text, on ? ImVec4(1.0f, 1.0f, 1.0f, 1.0f) : ImVec4(0.9f, 0.9f, 0.9f, 1.0f));
      if (ImGui::SmallButton(label))
      {
        const int next = settings.map_airways_levels ^ bit;
        settings.map_airways_levels = next == 0 ? bit : next;   // never none (the layer's own switch hides them)
      }
      ImGui::PopStyleColor(4);
      if (ImGui::IsItemHovered())
        ui_tooltip_cai(tip);
    };
    lmbda("Low##awy_row_low", mx::nav::k_airway_level_low, airway_layer_cai::low_colour_cai(), "Low airways (V, T ...): green, dashed. Click: show / hide.");
    ImGui::SameLine();
    lmbda("High##awy_row_high", mx::nav::k_airway_level_high, airway_layer_cai::high_colour_cai(), "High airways (J, Q ...): amber, solid. Click: show / hide.");
    if (const auto count = m_airways.highlighted_cai().size(); count > 0)   // 116 fix8
    {
      ImGui::SameLine();
      ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(airway_layer_cai::highlight_colour_cai()), "%zu marked", count);
    }
  };
  m_layer_airways.options = [this] {
    auto& settings = m_session->settings_cai();
    ImGui::TextUnformatted("Show:");
    ImGui::SameLine();
    ImGui::RadioButton("Both##awy_both", &settings.map_airways_levels, 3);
    ImGui::SameLine();
    ImGui::RadioButton("Low##awy_low", &settings.map_airways_levels, 1);
    ImGui::SameLine();
    ImGui::RadioButton("High##awy_high", &settings.map_airways_levels, 2);
    ImGui::Checkbox("Show them while choosing IFR routes##awy_ifr", &settings.map_airways_for_ifr);
    // 116 fix8: the highlighted airways
    if (!m_airways.highlighted_cai().empty())
    {
      std::string names;
      for (const auto& name : m_airways.highlighted_cai())
        names += (names.empty() ? "" : ", ") + name;
      ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(airway_layer_cai::highlight_colour_cai()), "Highlighted: %s", names.c_str());
      if (ui_button_cai("Clear highlights##awy_clear"))
        m_airways.clear_highlights_cai();
    }
    else
      ImGui::TextColored(theme::k_text_dim, "%s", "Click an airway's name (or its line) to highlight it; click again to turn it off.");
    ImGui::TextWrapped("Green, dashed: low airways. Amber, solid: high airways. Thicker: the airways your route flies. Names from zoom 6, one-way arrows "
                       "from zoom 8. Point at a line for its details.");
  };
  // build 73: weather stations (external data: off by default; needs the internet METAR on)
  m_layer_weather.draw = [this](world_map_view_cai& view, ImDrawList* dl, bool hovered) {
    if (!m_session->settings_cai().metar_internet)
      return;
    m_weather_area.poll_cai();
    if (view.state_cai().ppd >= k_weather_ppd)
    {
      const auto box = view.view_box_cai();
      m_weather_area.request_cai(mx::weather::area_box{ box.min_lat, box.max_lat, box.min_lon, box.max_lon });
    }
    m_weather.draw_cai(view, dl, hovered, m_weather_area.stations_cai());
  };
  m_layer_weather.options = [this] {
    ImGui::PushStyleColor(ImGuiCol_Text, theme::k_warn_text);
    ImGui::TextWrapped("%s", k_weather_external_note);
    ImGui::PopStyleColor();
    if (!m_session->settings_cai().metar_internet)
    {
      ImGui::TextWrapped("The internet METAR is off (the globe button on an airport card).");
      return;
    }
    if (m_weather_area.busy_cai())
      ImGui::TextColored(theme::k_text_dim, "Reading ...");
    else if (const auto at = m_weather_area.read_at_cai())
      ImGui::TextColored(theme::k_text_dim, "%zu stations, read %lld min ago", m_weather_area.stations_cai().size(),
                         static_cast<long long>(std::chrono::duration_cast<std::chrono::minutes>(std::chrono::steady_clock::now() - *at).count()));
    else
      ImGui::TextColored(theme::k_text_dim, "Zoom in to read the stations (up to %.0f\xC2\xB0 across).", mx::weather::k_metar_area_max_deg);
    if (!m_weather_area.error_cai().empty())
      ImGui::TextColored(theme::k_warn_text, "%s", m_weather_area.error_cai().c_str());
    if (ui_button_cai(ICON_FA_SYNC " Read again"))
    {
      const auto box = m_view.view_box_cai();
      m_weather_area.request_cai(mx::weather::area_box{ box.min_lat, box.max_lat, box.min_lon, box.max_lon }, true);
    }
    ImGui::TextColored(theme::k_text_dim, "Green VFR, blue MVFR, red IFR, magenta LIFR. The line points where the wind comes from.");
  };
  // build 73: ILS / LOC course lines (the navaids' read; their "show from")
  m_layer_ils.draw = [this](world_map_view_cai& view, ImDrawList* dl, bool) {
    // build 74: with a plate open and "Only the plate's ILS line" on, only its localizer
    const auto only = m_procs.tag_on_cai(procedure_layer_cai::plate_tag::ils_plate) ? m_procs.plate_localizer_cai() : std::nullopt;
    m_navaids.draw_ils_cai(view, dl, m_session->settings_cai().map_navaids_detail, only);
  };
  m_layer_ils.options = [] { ImGui::TextColored(theme::k_text_dim, "From the antenna outbound, 15 nm, with a 3\xC2\xB0 feather. \"Show from\": the Navaids slider."); };
  m_layer_procs.draw    = [this](world_map_view_cai& view, ImDrawList* dl, bool hovered) { m_procs.draw_cai(view, dl, hovered); };
  m_layer_procs.click   = [this](world_map_view_cai& view, ImVec2 at) { return m_procs.click_cai(view, at); };
  m_layer_procs.options = [this] {
    ImGui::TextColored(theme::k_text_dim, "%zu shown. Pick them in an airport's panel (Procedures).", m_procs.shown_cai().size());
    if (!m_procs.shown_cai().empty() && ui_button_cai(ICON_FA_EYE_SLASH " Hide them all"))
      m_procs.hide_all_cai();
    bool several = !m_procs.single_cai();   // build 58
    if (ImGui::Checkbox("Show several procedures", &several))
      m_procs.set_single_cai(!several);
  };
  m_layer_mission.draw = [](world_map_view_cai& view, ImDrawList* dl, bool) { view.draw_mission_markers_cai(dl); };
  m_layer_plane.draw   = [](world_map_view_cai& view, ImDrawList* dl, bool) { view.draw_plane_marker_cai(dl); };

  m_layers.add_cai(&m_layer_weather, &s.map_show_weather);   // build 73: right above the base map (the agreed stack)
  m_layers.add_cai(&m_layer_airports, &s.map_show_airports);
  m_layers.add_cai(&m_layer_small, &s.map_show_heliports);   // build 63
  m_layers.add_cai(&m_layer_ils, &s.map_show_ils);           // build 73
  m_layers.add_cai(&m_layer_airways, &s.map_show_airways);   // 116 fix5: under the navaids
  m_layers.add_cai(&m_layer_navaids, &s.map_show_navaids);   // build 72: under the procedures
  m_layers.add_cai(&m_layer_procs, &s.map_show_procedures);
  m_layers.add_cai(&m_layer_mission, &s.map_show_markers);
  m_layers.add_cai(&m_layer_plane, &s.map_show_plane);
  m_view.layers = &m_layers;
}

// build 62 (N5): the Start and the leg targets that are a ramp (a small circle) which may not
// suit the plane type. Checked again when they or the plane type change.
void map_panel_cai::check_ramps_cai()
{
  if (!designing_cai())
  {
    m_ramp_issues.clear();
    if (m_session != nullptr)
      m_session->ramp_warnings.clear();
    return;
  }
  namespace mm  = mx::mission;
  using item_k  = mx::designer::item_kind;
  const auto& m = m_session->doc_cai().mission_cai();
  const auto  t = plane_type_cai();
  struct place
  {
    mx::designer::item_ref item;
    double                 lat{ 0.0 };
    double                 lon{ 0.0 };
    std::string            who;
  };
  std::vector<place> places;
  if (m.start.lat != 0.0 || m.start.lon != 0.0)
    places.push_back({ { item_k::start, "", "", 0 }, m.start.lat, m.start.lon, "The start" });
  for (const auto& l : m.flight_plan.legs)
  {
    // only a "park at a ramp" target: a circle no bigger than a ramp's
    const mm::task* target = nullptr;
    for (const auto& tk : l.tasks)
      if (l.target.has_task() && tk.id == l.target.task)
        target = &tk;
    const auto* loc    = target != nullptr ? std::get_if<mm::task_location>(&target->kind) : nullptr;
    const auto* circle = loc != nullptr ? std::get_if<mm::area_circle>(&loc->where.shape) : nullptr;
    if (circle == nullptr || circle->radius_m.value_or(1e9) > k_ramp_target_max_m)
      continue;
    if (const auto p = mx::designer::ops::item_position_cai(m, { item_k::leg, l.id, "", 0 }))
      places.push_back({ { item_k::leg, l.id, "", 0 }, p->first, p->second, l.id });
  }
  std::string key = std::to_string(static_cast<int>(t.category));
  for (const auto& p : places)
    key += fmt::format("|{}:{:.6f},{:.6f}", p.item.leg, p.lat, p.lon);
  if (key == m_ramp_key)
    return;
  m_ramp_key = key;
  m_ramp_issues.clear();
  for (const auto& p : places)
  {
    const auto r = m_airports.ramp_near_cai(p.lat, p.lon, k_ramp_match_m);
    if (!r || mx::map::ramp_fits_cai(*r, t.category))
      continue;
    ramp_issue is;
    is.item = p.item;
    is.ramp = *r;
    is.text = fmt::format("{} is at {}, which may not suit {} ({})", p.who, r->name.empty() ? std::string("a ramp") : r->name,
                          mx::db::plane_category_text_cai(t.category), t.source);
    m_ramp_issues.push_back(std::move(is));
  }
  m_session->ramp_warnings.clear();
  for (const auto& is : m_ramp_issues)
    m_session->ramp_warnings.emplace_back(is.item, is.text);
}

// build 62: the ramp warnings on the tool row: each one, and "pick a suitable ramp" (asks first)
std::string map_panel_cai::ramp_warning_label_cai() const
{
  return fmt::format(ICON_FA_EXCLAMATION_TRIANGLE " {} ramp{}", m_ramp_issues.size(), m_ramp_issues.size() > 1 ? "s" : "");
}

void map_panel_cai::ui_ramp_warnings_cai()
{
  if (m_ramp_issues.empty())
    return;
  ImGui::PushStyleColor(ImGuiCol_Text, theme::k_warn_text);
  const bool open = ui_button_cai((ramp_warning_label_cai() + "##ramp_warn").c_str());
  ImGui::PopStyleColor();
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Ramps that may not suit the plane type (the start, leg targets). Click for the list and a fix.");
  if (open)
    ImGui::OpenPopup("##ramp_warn_menu");
  if (!ImGui::BeginPopup("##ramp_warn_menu"))
    return;
  for (std::size_t i = 0; i < m_ramp_issues.size(); ++i)
  {
    const auto& is = m_ramp_issues[i];
    ImGui::PushID(static_cast<int>(i));
    ImGui::TextWrapped("%s", is.text.c_str());
    if (ui_button_cai(ICON_FA_DICE " Pick a suitable ramp"))
      m_ramp_fix_index = static_cast<int>(i);
    ImGui::SameLine();
    if (ui_button_cai(ICON_FA_MAP_MARKED_ALT " Show"))
      show_point_cai(is.ramp.lat, is.ramp.lon, is.ramp.name);
    ImGui::Separator();
    ImGui::PopID();
  }
  // asks before replacing
  if (m_ramp_fix_index >= 0 && m_ramp_fix_index < static_cast<int>(m_ramp_issues.size()))
  {
    const auto is = m_ramp_issues[static_cast<std::size_t>(m_ramp_fix_index)];
    ImGui::TextColored(theme::k_warn_text, "Replace %s with a random ramp that suits the plane type?", is.ramp.name.c_str());
    if (ui_button_cai(ICON_FA_CHECK " Replace"))
    {
      m_ramp_fix_index = -1;
      fix_ramp_cai(is);
      ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (ui_button_cai("Cancel"))
      m_ramp_fix_index = -1;
  }
  ImGui::EndPopup();
}

// build 62: a random suitable ramp at the same airport, for the Start or the leg's target
void map_panel_cai::fix_ramp_cai(const ramp_issue& is)
{
  const auto ap = m_airports.airport_of_ramp_cai(is.ramp);
  if (!ap)
  {
    m_session->set_status_cai("The ramp's airport is not in the database", true);
    return;
  }
  const auto d = m_airports.details_cai(*ap);
  if (!d)
    return;
  const auto cat = mission_category_cai();
  if (is.item.kind == mx::designer::item_kind::start)
  {
    const auto choices = mx::map::start_choices_cai(d->ramps, d->runways, cat);
    for (const auto& c : choices)
      if (c.what != mx::map::start_choice::kind::runway && c.fits)
      {
        m_session->doc_cai().select_cai({ mx::designer::item_kind::start, "", "", 0 });
        set_start_at_cai(*ap, c);
        m_ramp_key.clear();
        return;
      }
    m_session->set_status_cai("No ramp at " + ap->icao + " suits the plane type", true);
    return;
  }
  const auto i = mx::map::pick_ramp_cai(d->ramps, cat, m_rng);
  if (!i || !mx::map::ramp_fits_cai(d->ramps[*i], cat))
  {
    m_session->set_status_cai("No ramp at " + ap->icao + " suits the plane type", true);
    return;
  }
  m_session->doc_cai().select_cai({ mx::designer::item_kind::leg, is.item.leg, "", 0 });
  set_target_park_cai(*ap, d->ramps[*i]);
  m_ramp_key.clear();
}

// build 81: the map in a flight (the Mission-X window's Map page): the same map, no Designer tools
void map_panel_cai::ui_flight_draw_cai()
{
  m_flight_mode = true;
  // 97 fix1: a new mission: centre on the plane, zoom in (as "Zoom to the plane") and follow it
  auto*       flight = m_session != nullptr ? m_session->flight_cai() : nullptr;
  const auto* runner = flight != nullptr ? flight->runner_cai() : nullptr;
  // 102 fix16: a new run (Fly, Generate, a checkpoint, a restart): a clean map: no airport card,
  // no plate or procedures (the layers and the plate settings stay)
  const std::uint64_t run_number = flight != nullptr ? flight->run_number_cai() : 0;
  if (runner != nullptr && run_number != m_reset_for_run)
  {
    m_reset_for_run = run_number;
    reset_for_new_run_cai();
  }
  // the view: once the sim is ready (the run number, not the runner's address, which can be reused)
  if (runner != nullptr && run_number != m_zoomed_run && m_sim != nullptr && m_sim->is_ready_cai())
  {
    m_zoomed_run = run_number;
    zoom_to_plane_cai();
    m_session->settings_cai().map_follow_plane = true;
    LOG_INFO("map: a mission started: centred on the plane and zoomed in");
  }
  m_zoomed_for = runner;
  ui_draw_cai();
  m_flight_mode = false;
}

void map_panel_cai::ui_plan_draw_cai(const std::vector<plan_line_point>& route, bool compact)
{
  m_plan_mode    = true;
  m_plan_compact = compact;
  m_plan_line    = route;
  ui_flight_draw_cai();
  m_plan_mode    = false;
  m_plan_compact = false;
}

void map_panel_cai::draw_plan_line_cai()
{
  if (m_plan_line.empty())
    return;
  ImDrawList*  dl      = ImGui::GetWindowDrawList();
  const ImVec2 min     = m_view.origin_cai();
  const ImVec2 max(min.x + m_view.size_cai().x, min.y + m_view.visible_height_cai());
  const ImU32  line    = ImGui::GetColorU32(ImVec4(0.85f, 0.25f, 0.55f, 0.95f));   // magenta, as a GPS route
  const ImU32  halo    = ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.8f));
  const ImU32  next    = ImGui::GetColorU32(theme::k_saved);
  const float  font    = ImGui::GetFontSize();
  dl->PushClipRect(min, max, true);
  // 116 fix5: while IFR routes are shown: their level's airways under the line (when the layer
  // itself is off and its option "while choosing IFR routes" is on)
  if (const auto& settings = m_session->settings_cai(); m_ifr_airways != 0 && settings.map_airways_for_ifr && !settings.map_show_airways)
  {
    auto*      service = m_procs.service_cai();
    const auto index   = service != nullptr ? service->index_cai() : nullptr;
    m_airways.draw_cai(m_view, dl, index.get(), m_ifr_airways, m_route_airways);
  }
  std::vector<ImVec2> at;
  for (const auto& p : m_plan_line)
    at.push_back(m_view.to_screen_cai(p.lat, p.lon));
  // 106: the other VFR options first (under the route): thin and faint
  const ImU32 faint = ImGui::GetColorU32(ImVec4(0.85f, 0.25f, 0.55f, 0.35f));
  for (std::size_t i = 1; i < at.size(); ++i)
    if (m_plan_line[i].line > 0 && m_plan_line[i].line == m_plan_line[i - 1].line)
      dl->AddLine(at[i - 1], at[i], faint, 2.0f);
  for (std::size_t i = 1; i < at.size(); ++i)
  {
    if (m_plan_line[i].line != 0 || m_plan_line[i - 1].line != 0)
      continue;
    dl->AddLine(at[i - 1], at[i], halo, 5.0f);
    dl->AddLine(at[i - 1], at[i], line, 3.0f);
  }
  for (std::size_t i = 0; i < at.size(); ++i)
  {
    if (m_plan_line[i].line != 0)
    {
      dl->AddCircleFilled(at[i], font * 0.18f, faint);
      continue;
    }
    const float r = m_plan_line[i].next ? font * 0.45f : font * 0.3f;
    dl->AddCircleFilled(at[i], r + 1.5f, halo);
    dl->AddCircleFilled(at[i], r, m_plan_line[i].next ? next : line);
    if (!m_plan_line[i].label.empty())
    {
      const ImVec2 text(at[i].x + r + 3.0f, at[i].y - font * 0.5f);
      const ImVec2 size = ImGui::CalcTextSize(m_plan_line[i].label.c_str());
      dl->AddRectFilled(ImVec2(text.x - 2.0f, text.y), ImVec2(text.x + size.x + 2.0f, text.y + size.y), ImGui::GetColorU32(ImVec4(1, 1, 1, 0.75f)), 2.0f);
      dl->AddText(text, ImGui::GetColorU32(theme::k_text), m_plan_line[i].label.c_str());
    }
  }
  dl->PopClipRect();
}

void map_panel_cai::ui_plan_menus_cai()
{
  // a right-click on the map: a point here
  const ImVec2 mouse = ImGui::GetIO().MousePos;
  const ImVec2 min   = m_view.origin_cai();
  const bool   in_map = mouse.x >= min.x && mouse.y >= min.y && mouse.x < min.x + m_view.size_cai().x && mouse.y < min.y + m_view.visible_height_cai();
  if (in_map && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && ImGui::IsMouseClicked(ImGuiMouseButton_Right) && plan_add_word)
  {
    m_plan_point      = m_view.to_lat_lon_cai(mouse);
    m_plan_open_point = true;
  }
  if (m_plan_open_point)
  {
    ImGui::OpenPopup("##plan_point_menu");
    m_plan_open_point = false;
  }
  if (m_plan_open_fix)
  {
    ImGui::OpenPopup("##plan_fix_menu");
    m_plan_open_fix = false;
  }
  if (ImGui::BeginPopup("##plan_point_menu"))
  {
    if (m_plan_point)
    {
      const std::string word = mx::flightplan::coordinate_word_cai(m_plan_point->first, m_plan_point->second);
      if (ImGui::MenuItem(fmt::format(ICON_FA_MAP_MARKER_ALT " Add a point here ({})", word).c_str()) && plan_add_word)
        plan_add_word(word);
    }
    ImGui::EndPopup();
  }
  if (ImGui::BeginPopup("##plan_fix_menu"))
  {
    if (m_plan_fix)
    {
      const std::string kind = m_plan_fix->type.empty() ? std::string(mx::nav::fix_kind_text_cai(m_plan_fix->kind)) : m_plan_fix->type;
      ImGui::TextColored(theme::k_text_dim, "%s %s%s", kind.c_str(), m_plan_fix->ident.c_str(), m_plan_fix->name.empty() ? "" : (" " + m_plan_fix->name).c_str());
      if (ImGui::MenuItem(fmt::format(ICON_FA_PLUS " Add {} to the route", m_plan_fix->ident).c_str()) && plan_add_word)
        plan_add_word(m_plan_fix->ident);
      if (ImGui::MenuItem(ICON_FA_INFO_CIRCLE " Its note"))
        m_procs.show_fix_note_cai(*m_plan_fix);
    }
    ImGui::EndPopup();
  }
}

void map_panel_cai::ui_flight_page_draw_cai()
{
  m_on_flight_page = true;   // 97 fix1: the nav chip folds into the Flight page's bar
  ui_flight_draw_cai();
  m_on_flight_page = false;
}

void map_panel_cai::ui_draw_cai()
{
  setup_layers_cai();
  check_ramps_cai();   // build 62
  update_insets_cai();
  follow_plane_type_cai();
  // build 51: the procedures' data folder (the X-Plane folder of the airport database)
  if (m_session != nullptr && m_session->database != nullptr)
  {
    m_procs.set_sim_cai(m_sim);
    m_procs.set_settings_cai(&m_session->settings_cai());   // build 53: plate mode / paper / opacity
    m_procs.set_source_cai(m_session->database->xplane_root_cai(), m_session->settings_cai().nav_data_source);
  }
  update_overlay_cai();
  update_plane_cai();
  if (m_session != nullptr)
  {
    m_view.show_overlay = m_session->settings_cai().map_show_markers;
    m_view.show_labels  = m_session->settings_cai().map_show_labels;
  }
  if (m_flight_mode)   // build 81: no Designer mission in a flight; build 87: the flight's targets (opt-in)
    m_view.show_overlay = m_session != nullptr && m_session->settings_cai().map_flight_targets && m_session->settings_cai().map_targets_visible;
  m_view.show_clock = !m_flight_mode;   // fix1: the Mission-X window's header shows the clock
  m_procs.set_card_min_zoom_cai(m_flight_mode ? k_plate_card_min_zoom_flight : k_plate_card_min_zoom);   // fix2
  m_procs.set_cards_docked_cai(false);   // 97 fix6: the Flight page's map as the Map page (pinned, cut at the map area)
  // build 40: Esc ends picking or closes the airport panel
  if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && ImGui::IsKeyPressed(ImGuiKey_Escape))
  {
    if (m_session != nullptr && m_session->map_pick_cai())
      m_session->cancel_map_pick_cai();
    else
      m_details.reset();
  }
  m_airports.set_selected_cai(m_details ? m_details->row.id : 0);
  // build 67: the map's stack, bottom first. Each later one is drawn over the earlier ones and
  // takes the mouse where they overlap (ImGui: child windows in the order they are begun):
  //   1. the map and its layers (Layers menu: base map, later weather, later IFR routes,
  //      airports, procedures, markers, plane): one draw list, under every card
  //   2. the procedure plate's cards and the fix note (procedure_layer_cai::ui_plate_cai)
  //   3. the status bar (build 71: mouse position, scale, zoom); the airport card ends above it
  //   4. the airport card (ui_airport_panel_cai): always on top, opaque
  //   (menus, popups and tooltips are above all of them)
  // A new floating piece gets its place in this list.
  // build 70 fix2: the map window never scrolls. Cards placed past its bottom made its content
  // taller, and the wheel (passed on by the cards) scrolled it: the map then drew only in part.
  if (ImGui::GetScrollY() != 0.0f)
    ImGui::SetScrollY(0.0f);
  if (ImGui::GetScrollX() != 0.0f)
    ImGui::SetScrollX(0.0f);
  m_view.ui_draw_cai("designer_map");                  // 1
  if (m_plan_mode)   // 103: the Flight plan page: its route over the layers
  {
    draw_plan_line_cai();
    ui_plan_menus_cai();
  }
  // 97 fix1: the cards stay in the map's area (not over the tool row or the status line)
  set_floating_area_cai(m_view.origin_cai(), ImVec2(m_view.origin_cai().x + m_view.size_cai().x, m_view.origin_cai().y + m_view.visible_height_cai()));
  const ImVec2 content_end = ImGui::GetCurrentWindow()->DC.CursorMaxPos;   // the map's own size
  m_airports.ui_hover_tooltip_cai();   // build 63: one tooltip after both airport layers
  ui_pick_banner_cai();
  ui_ramp_menu_cai();
  ui_move_menu_cai();   // build 87
  m_procs.ui_plate_cai(m_view);                        // 2
  if (m_session != nullptr)
    m_view.show_status_bar = m_session->settings_cai().map_show_status_bar;   // build 72 fix1
  // 97 fix2: the status line is itself a floating child below the area: drawn without the limit
  clear_floating_area_cai();
  m_view.ui_status_bar_cai();                          // 3
  set_floating_area_cai(m_view.origin_cai(), ImVec2(m_view.origin_cai().x + m_view.size_cai().x, m_view.origin_cai().y + m_view.visible_height_cai()));
  ui_nav_chip_cai();                                   // 98 fix2: the nav chip (flight only)
  // 104: beside the flight plan the card is smaller (75% text, icons and spacing), so it is narrower too
  if (m_plan_compact)
  {
    const ImGuiStyle& style = ImGui::GetStyle();
    ImGui::PushFont(nullptr, std::round(style.FontSizeBase * k_plan_card_scale));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(style.FramePadding.x * k_plan_card_scale, style.FramePadding.y * k_plan_card_scale));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(style.ItemSpacing.x * k_plan_card_scale, style.ItemSpacing.y * k_plan_card_scale));
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, style.ScrollbarSize * k_plan_card_scale);
  }
  ui_airport_panel_cai();                              // 4: last
  if (m_plan_compact)
  {
    ImGui::PopStyleVar(3);
    ImGui::PopFont();
  }
  clear_floating_area_cai();
  ImGui::GetCurrentWindow()->DC.CursorMaxPos = content_end;   // build 70 fix2: floating cards do not make it scroll
}

// ---- build 40: clicks, "Pick on map", the airport panel ------------------------------

namespace
{

const char* surface_text_cai(int surface)
{
  switch (surface)
  {
    case 1: return "asphalt";
    case 2: return "concrete";
    case 3: return "grass";
    case 4: return "dirt";
    case 5: return "gravel";
    case 12: return "dry lakebed";
    case 13: return "water";
    case 14: return "snow / ice";
    case 15: return "transparent";
    default: return "other";
  }
}

const char* freq_kind_text_cai(int code)
{
  switch (code)
  {
    case 1050: return "ATIS";
    case 1051: return "Unicom";
    case 1052: return "Clearance";
    case 1053: return "Ground";
    case 1054: return "Tower";
    case 1055: return "Approach";
    case 1056: return "Departure";
    default: return "Other";
  }
}

std::string thousands_cai(int value)
{
  std::string digits = std::to_string(value < 0 ? -value : value);
  std::string out;
  for (std::size_t i = 0; i < digits.size(); ++i)
  {
    if (i > 0 && (digits.size() - i) % 3 == 0)
      out += ',';
    out += digits[i];
  }
  return value < 0 ? "-" + out : out;
}

} // namespace

void map_panel_cai::on_map_click_cai(double lat, double lon)
{  // build 87: a flight target clicked (moving the plane allowed): the move card
  if (m_flight_mode && m_session != nullptr && m_session->settings_cai().map_move_plane)
  {
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    for (const auto& target : m_flight_targets)
    {
      const ImVec2 at = m_view.to_screen_cai(target.lat, target.lon);
      if (std::hypot(at.x - mouse.x, at.y - mouse.y) <= k_flight_target_click_px)
      {
        open_move_menu_cai(target.label, target.lat, target.lon, target.before);
        return;
      }
    }
  }
  if (m_session != nullptr && m_session->map_pick_cai())
  {
    m_session->finish_map_pick_cai(lat, lon);
    m_session->set_status_cai(fmt::format("Picked {:.8f}, {:.8f}", lat, lon), false);
    return;
  }
  if (const auto& ramp = m_airports.hovered_ramp_cai())
  {
    // build 41: a ramp on the map: a small menu (start here, park here, copy)
    m_ramp_menu = *ramp;
    select_ramp_cai(ramp->name, ramp->lat, ramp->lon);
    m_ramp_menu_airport = m_airports.airport_by_id_cai(ramp->airport_id);
    m_open_ramp_menu    = true;   // opened at the window's level (the map pushes its own id)
    // fix1: the airport panel opens only from the menu's first line (more map stays visible)
    m_scroll_to_selected = true;
    return;
  }
  // 102 fix11: a click on empty map does nothing (before: it closed the airport card; now only
  // its X or Esc close it)
  if (const auto& hovered = m_airports.hovered_cai())
    open_airport_cai(*hovered);
  else if (const auto ap = airport_at_mark_cai(lat, lon))
    open_airport_cai(*ap, false);   // build 45: a mission marker at an airport (the star moved to a ramp)
}

// build 42: Mission info > plane type, else Settings > Force plane type, else the plane in
// X-Plane, else props first.
mx::map::plane_type_choice map_panel_cai::plane_type_cai() const
{
  std::string mission_type;
  std::string forced;
  if (m_session != nullptr)
  {
    forced = m_session->settings_cai().forced_plane_type;
    if (designing_cai())
      mission_type = m_session->doc_cai().mission_cai().info.plane_type.value_or("");
  }
  const std::string guess = m_sim != nullptr ? m_sim->plane_type_guess_cai() : std::string{};
  return mx::map::effective_plane_type_cai(mission_type, forced, guess);
}

std::optional<mx::db::plane_category> map_panel_cai::mission_category_cai() const
{
  return plane_type_cai().category;
}

// build 41: the menu of a ramp clicked on the map
void map_panel_cai::ui_ramp_menu_cai()
{
  if (m_open_ramp_menu)
  {
    ImGui::OpenPopup("##ramp_menu");
    m_open_ramp_menu = false;
  }
  if (!ImGui::BeginPopup("##ramp_menu"))
    return;
  if (m_ramp_menu)
  {
    const auto& r    = *m_ramp_menu;
    const auto  ap   = m_ramp_menu_airport;
    const std::string name = r.name.empty() ? std::string(r.is_helipad ? "Helipad" : "Ramp") : r.name;
    // build 45: the airport first; it opens its panel
    if (ap && ImGui::MenuItem((std::string(ICON_FA_INFO_CIRCLE " ") + ap->icao + " - " + ap->name + "  " ICON_FA_ANGLE_RIGHT).c_str()))
    {
      const auto keep = m_selected_ramp;
      open_airport_cai(*ap, false);
      m_selected_ramp      = keep;
      m_scroll_to_selected = true;
    }
    ImGui::Separator();
    ImGui::TextUnformatted(name.c_str());
    ImGui::TextColored(theme::k_text_dim, "%.8f, %.8f  %03.0f\xC2\xB0", r.lat, r.lon, r.heading_deg);
    ImGui::Separator();
    const bool can_edit = designing_cai() && ap.has_value();
    if (ap && is_start_airport_cai(*ap) && ImGui::MenuItem(ICON_FA_PLANE " Start here", nullptr, false, can_edit))
    {
      mx::map::start_choice c;
      c.label = name;
      c.lat = r.lat;
      c.lon = r.lon;
      c.heading_deg = r.heading_deg;
      set_start_at_cai(*ap, c);
    }
    // build 43: the action follows the node selected in the outline
    if (ImGui::MenuItem((std::string(ICON_FA_LOCATION_ARROW " ") + use_label_cai()).c_str(), nullptr, false, can_edit))
      use_point_cai(name, r.lat, r.lon, r.heading_deg, *ap);
    if (ImGui::MenuItem(ICON_FA_COPY " Copy position"))
      copy_cai(fmt::format("{:.8f}, {:.8f}", r.lat, r.lon));
  }
  ImGui::EndPopup();
}

void map_panel_cai::open_airport_cai(const mx::db::airport_row& row, bool zoom)
{
  // 90 fix2: a click on the airport whose card stepped aside brings the card back (before,
  // only its tab or another airport did)
  if (m_card_tucked && m_details && m_details->row.id == row.id)
    m_card_pop_pending = true;   // popped in the next update, after any zoom below
  m_details = m_airports.details_cai(row);
  m_starts.clear();
  if (!m_details)
    return;
  {
    // build 66: the plate's briefing shows the airport's frequencies
    std::vector<procedure_layer_cai::freq_info> freqs;
    for (const auto& f : m_details->freqs)
      freqs.push_back({ f.code, freq_kind_text_cai(f.code), f.freq_khz / 1000.0, f.name });
    m_procs.set_frequencies_cai(row.icao, std::move(freqs));
  }
  read_metar_cai();                   // build 42
  m_starts_type = plane_type_cai();   // build 42
  m_starts      = mx::map::start_choices_cai(m_details->ramps, m_details->runways, m_starts_type.category);
  m_selected_ramp.reset();
  m_random_ramp.reset();   // fix4: the pick belongs to the airport it came from
  update_insets_cai();     // build 54: the panel is open now: centre beside it
  // zoom in so the runways show (never out)
  if (zoom && m_view.state_cai().ppd < k_runway_ppd * 2.0f)
    m_view.center_on_cai(row.lat, row.lon, k_runway_ppd * 2.0f);
  if (m_session != nullptr)
    m_session->settings_cai().map_follow_plane = false;
}

// build 42: the selected leg's target position (a fixed point only), for the flag on the map
std::optional<airport_layer_cai::mark> map_panel_cai::target_mark_cai() const
{
  if (!designing_cai())
    return std::nullopt;
  const auto&       doc    = m_session->doc_cai();
  const std::string leg_id = doc.selected_cai().leg;
  for (const auto& l : doc.mission_cai().flight_plan.legs)
  {
    if (l.id != leg_id || !l.target.has_task())
      continue;
    for (const auto& t : l.tasks)
    {
      if (t.id != l.target.task)
        continue;
      const std::string name = l.target.name.value_or(l.target.icao.value_or(leg_id));
      if (const auto* lh = std::get_if<mx::mission::task_land_hover>(&t.kind); lh != nullptr && lh->at.at)
        return airport_layer_cai::mark{ name, lh->at.at->lat, lh->at.at->lon };
      if (const auto* loc = std::get_if<mx::mission::task_location>(&t.kind))
      {
        if (const auto* c = std::get_if<mx::mission::area_circle>(&loc->where.shape); c != nullptr && c->center && c->center->at)
          return airport_layer_cai::mark{ name, c->center->at->lat, c->center->at->lon };
        if (const auto* poly = std::get_if<mx::mission::area_polygon>(&loc->where.shape); poly != nullptr && !poly->points.empty())
        {
          double la = 0.0;
          double lo = 0.0;
          for (const auto& pt : poly->points)
          {
            la += pt.lat;
            lo += pt.lon;
          }
          const double n = static_cast<double>(poly->points.size());
          return airport_layer_cai::mark{ name, la / n, lo / n };
        }
      }
    }
  }
  return std::nullopt;
}

// build 42: the METAR X-Plane's live weather has for the airport. The internet lookup
// (aviationweather.gov, through one shared HTTP function) comes later.
void map_panel_cai::read_metar_cai()
{
  m_metar.clear();
  m_metar_source.clear();
  m_metar_at = ImGui::GetTime();
  // build 69: the internet one too (its own thread; kept 10 minutes; the refresh button forces it)
  if (m_details && m_session != nullptr && m_session->settings_cai().metar_internet)
    m_metar_net.request_cai(m_details->row.icao, m_metar_force);
  m_metar_force = false;
  if (!m_details || m_sim == nullptr || !m_sim->is_ready_cai())
    return;
  m_metar = m_sim->metar_cai(m_details->row.icao);
  while (!m_metar.empty() && (m_metar.back() == ' ' || m_metar.back() == '\n' || m_metar.back() == '\r'))
    m_metar.pop_back();
  if (!m_metar.empty())
    m_metar_source = "X-Plane live weather";
  m_metar_at = ImGui::GetTime();
}

// build 43 fix1: true when this airport is the mission's start airport (its ICAO, or the
// start position within k_start_airport_radius_m of the airport). Only then do the ramps get
// a "Start here" button; other airports first need "Set as start" at the top.
bool map_panel_cai::is_start_airport_cai(const mx::db::airport_row& airport) const
{
  if (!designing_cai())
    return false;
  const auto& st = m_session->doc_cai().mission_cai().start;
  if (st.icao && !st.icao->empty())
  {
    std::string a = *st.icao;
    std::string b = airport.icao;
    for (auto& ch : a)
      ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    for (auto& ch : b)
      ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return a == b;
  }
  return mx::db::sql_distance_cai(st.lat, st.lon, airport.lat, airport.lon, 6371000.0) <= k_start_airport_radius_m;
}

// build 43: what "use this position" does, for the node selected in the outline
std::string map_panel_cai::use_label_cai() const
{
  if (!designing_cai())
    return "Open a mission first";
  const auto& sel = m_session->doc_cai().selected_cai();
  using mx::designer::item_kind;
  switch (sel.kind)
  {
    case item_kind::start: return "Start here";
    case item_kind::leg: return sel.leg + ": park here (its target)";
    case item_kind::task: return "Move task " + sel.id + " here";
    case item_kind::marker: return "Move marker " + std::to_string(sel.index + 1) + " of " + sel.leg + " here";
    case item_kind::instance: return "Move instance " + sel.id + " here";
    case item_kind::trigger: return "Move trigger " + sel.id + " here";
    default: return "Add a new leg here";
  }
}

void map_panel_cai::use_point_cai(const std::string& label, double lat, double lon, double heading_deg, const mx::db::airport_row& airport)
{
  if (!designing_cai())
    return;
  auto&       doc   = m_session->doc_cai();
  const auto  sel   = doc.selected_cai();
  const auto  what  = use_label_cai();
  const auto  where = fmt::format("{} ({:.8f}, {:.8f})", label, lat, lon);
  using mx::designer::item_kind;
  const bool movable = sel.kind == item_kind::start || sel.kind == item_kind::leg || sel.kind == item_kind::task || sel.kind == item_kind::marker ||
                       sel.kind == item_kind::instance || sel.kind == item_kind::trigger;
  // the airport goes with the start and a leg's target; tasks, markers ... keep only the position
  const bool        with_airport = sel.kind == item_kind::start || sel.kind == item_kind::leg;
  const std::string icao         = with_airport ? airport.icao : std::string{};
  const std::string ap_name      = with_airport ? airport.name : std::string{};
  if (movable)
  {
    auto              copy    = doc.mission_cai();
    const std::string problem = mx::designer::ops::move_item_to_cai(copy, sel, lat, lon, heading_deg, icao, ap_name);
    if (!problem.empty())
    {
      m_session->set_status_cai("Not moved: " + problem, true);
      return;
    }
    doc.apply_cai(what, [&](mx::mission::mission& x) {
      mx::designer::ops::move_item_to_cai(x, sel, lat, lon, heading_deg, icao, ap_name);
      if (sel.kind == item_kind::leg || sel.kind == item_kind::task)
        m_session->after_target_change_cai(x, sel.leg);
    });
    m_session->set_status_cai(what + ": " + where, false);
    return;
  }
  // nothing to move: a new leg whose target parks here
  std::string new_leg;
  doc.apply_cai("add leg at " + airport.icao, [&](mx::mission::mission& x) {
    new_leg = mx::designer::ops::add_leg_at_cai(x, lat, lon, airport.icao, airport.name, mx::map::k_default_park_radius_m);
    m_session->after_target_change_cai(x, new_leg);
  });
  doc.select_cai({ item_kind::leg, new_leg, "", 0 });
  m_session->set_status_cai("New " + new_leg + ": park at " + where, false);
}

// build 45: the position of the node selected in the outline (std::nullopt = none)
std::optional<std::pair<double, double>> map_panel_cai::selected_position_cai() const
{
  if (!designing_cai())
    return std::nullopt;
  const auto& doc = m_session->doc_cai();
  return mx::designer::ops::item_position_cai(doc.mission_cai(), doc.selected_cai());
}

// build 45: a click near the selected leg's target mark (or any mission star) at an airport:
// that airport, so its panel opens. Uses the airports in view.
std::optional<mx::db::airport_row> map_panel_cai::airport_at_mark_cai(double lat, double lon)
{
  const auto mark = target_mark_cai();
  if (!mark)
    return std::nullopt;
  const ImVec2 at    = m_view.to_screen_cai(mark->lat, mark->lon);
  const ImVec2 click = m_view.to_screen_cai(lat, lon);
  const float  dx    = at.x - click.x;
  const float  dy    = at.y - click.y;
  if (dx * dx + dy * dy > 14.0f * 14.0f)
    return std::nullopt;
  std::optional<mx::db::airport_row> best;
  double                             best_m = k_mark_airport_radius_m;
  for (const auto& a : m_airports.rows_cai())
  {
    const double m = mx::db::sql_distance_cai(mark->lat, mark->lon, a.lat, a.lon, 6371000.0);
    if (m < best_m)
    {
      best_m = m;
      best   = a;
    }
  }
  return best;
}

void map_panel_cai::show_point_cai(double lat, double lon, const std::string& label)
{
  update_insets_cai();   // build 54
  m_view.center_on_cai(lat, lon, std::max(m_view.state_cai().ppd, k_map_focus_ppd * 10.0f));
  m_selected_ramp = airport_layer_cai::mark{ label, lat, lon };
  if (m_session != nullptr)
    m_session->settings_cai().map_follow_plane = false;
}

// build 48: the view that shows all the points (a margin around them); one point: as "focus".
void map_panel_cai::fit_points_cai(const std::vector<std::pair<double, double>>& points)
{
  if (points.empty())
    return;
  double min_lat = 90.0, max_lat = -90.0, min_lon = 180.0, max_lon = -180.0;
  for (const auto& [lat, lon] : points)
  {
    min_lat = std::min(min_lat, lat);
    max_lat = std::max(max_lat, lat);
    min_lon = std::min(min_lon, lon);
    max_lon = std::max(max_lon, lon);
  }
  const double c_lat   = (min_lat + max_lat) * 0.5;
  const double c_lon   = (min_lon + max_lon) * 0.5;
  const double cos_lat = std::max(0.1, std::cos(std::min(std::abs(c_lat), 80.0) * 3.14159265358979323846 / 180.0));
  update_insets_cai();   // build 54: fit into the part the panels do not cover
  const ImVec2 sz      = m_view.size_cai();
  const double vis_w   = static_cast<double>(m_view.visible_width_cai());
  const double use     = 1.0 - 2.0 * k_fit_margin;
  const double ppd_y   = max_lat > min_lat ? static_cast<double>(sz.y) * use / (max_lat - min_lat) : static_cast<double>(k_fit_max_ppd);
  const double ppd_x   = max_lon > min_lon ? vis_w * use / ((max_lon - min_lon) * cos_lat) : static_cast<double>(k_fit_max_ppd);
  const float  ppd     = std::clamp(static_cast<float>(std::min(ppd_x, ppd_y)), k_map_min_ppd, k_fit_max_ppd);
  m_view.center_on_cai(c_lat, c_lon, ppd);
  if (m_session != nullptr)
    m_session->settings_cai().map_follow_plane = false;
}

void map_panel_cai::select_ramp_cai(const std::string& name, double lat, double lon)
{
  m_selected_ramp = airport_layer_cai::mark{ name, lat, lon };
}

void map_panel_cai::ui_pick_banner_cai()
{
  if (m_session == nullptr || !m_session->map_pick_cai())
    return;
  const ImVec2      o    = m_view.origin_cai();
  const ImVec2      sz   = m_view.size_cai();
  const std::string text = m_session->map_pick_cai()->prompt + "  (Esc to cancel)";
  const ImVec2      ts   = ImGui::CalcTextSize(text.c_str());
  const ImVec2      at(o.x + (sz.x - ts.x) * 0.5f, o.y + 8.0f);
  ImDrawList*       dl = ImGui::GetWindowDrawList();
  dl->AddRectFilled(ImVec2(at.x - 10.0f, at.y - 4.0f), ImVec2(at.x + ts.x + 10.0f, at.y + ts.y + 4.0f), color::u32_cai(color::mx_copied_yellow, 0.92f), 6.0f);
  dl->AddText(at, color::u32_cai(color::mx_dimblack), text.c_str());
  // crosshairs under the mouse
  const ImVec2 m = ImGui::GetIO().MousePos;
  if (m.x >= o.x && m.y >= o.y && m.x <= o.x + sz.x && m.y <= o.y + sz.y)
  {
    dl->AddLine(ImVec2(m.x - 14.0f, m.y), ImVec2(m.x + 14.0f, m.y), color::u32_cai(color::mx_plane), 2.0f);
    dl->AddLine(ImVec2(m.x, m.y - 14.0f), ImVec2(m.x, m.y + 14.0f), color::u32_cai(color::mx_plane), 2.0f);
  }
}

void map_panel_cai::set_start_at_cai(const mx::db::airport_row& row, const mx::map::start_choice& choice)
{
  if (!designing_cai())
    return;
  m_session->doc_cai().apply_cai("start at " + row.icao, [&](mx::mission::mission& x) {
    x.start.lat         = std::round(choice.lat * 1e8) / 1e8;
    x.start.lon         = std::round(choice.lon * 1e8) / 1e8;
    x.start.heading_deg = mx::mission::round_heading_cai(choice.heading_deg);
    x.start.elev_ft.reset();   // on the ground
    x.start.icao        = row.icao;
    x.start.name        = row.name;
  });
  m_session->set_status_cai(fmt::format("Start: {}, {} ({:.8f}, {:.8f})", row.icao, choice.label, choice.lat, choice.lon), false);
}

void map_panel_cai::set_start_cai(const mx::map::start_choice& choice)
{
  if (m_details)
    set_start_at_cai(m_details->row, choice);
}

// build 41: one place for both airport targets: tries on a copy first (a refused change
// keeps no undo step), then applies and says exactly what was set.
void map_panel_cai::apply_target_cai(const mx::db::airport_row& row, const mx::designer::ops::target_area& area, const std::string& what)
{
  if (!designing_cai())
    return;
  auto&             doc     = m_session->doc_cai();
  const std::string leg     = doc.selected_cai().leg;
  auto              copy    = doc.mission_cai();
  const std::string problem = mx::designer::ops::set_leg_target_area_cai(copy, leg, area, row.icao, row.name);
  if (!problem.empty())
  {
    m_session->set_status_cai("Not set: " + problem, true);
    return;
  }
  doc.apply_cai("target at " + row.icao, [&](mx::mission::mission& x) {
    mx::designer::ops::set_leg_target_area_cai(x, leg, area, row.icao, row.name);
    m_session->after_target_change_cai(x, leg);
  });
  m_session->set_status_cai("Target of " + leg + ": " + row.icao + ", " + what, false);
}

void map_panel_cai::set_target_land_cai()
{
  if (!m_details)
    return;
  const auto t = land_target_cai(m_details->row, m_airports.boundary_cai(m_details->row.id), m_details->runways, m_details->ramps);   // build 47
  apply_target_cai(m_details->row, t.area, t.what);
}

// build 47: a new leg (after the selected leg, else at the end) that lands at this airport.
// build 48: land only (a waypoint is a task: add_waypoint_here_cai()).
void map_panel_cai::add_leg_here_cai()
{
  if (!designing_cai() || !m_details)
    return;
  auto&                doc = m_session->doc_cai();
  const auto&          row = m_details->row;
  const airport_target t   = land_target_cai(row, m_airports.boundary_cai(row.id), m_details->runways, m_details->ramps);
  const std::string after = doc.selected_cai().leg;
  std::string       new_leg;
  doc.apply_cai("new leg at " + row.icao, [&](mx::mission::mission& x) {
    new_leg = mx::designer::ops::add_leg_at_cai(x, row.lat, row.lon, row.icao, row.name);
    mx::designer::ops::set_leg_target_area_cai(x, new_leg, t.area, row.icao, row.name);
    // after the selected leg: move it up from the end
    if (!after.empty())
    {
      int pos_after = -1;
      int pos_new   = -1;
      for (std::size_t i = 0; i < x.flight_plan.legs.size(); ++i)
      {
        if (x.flight_plan.legs[i].id == after)
          pos_after = static_cast<int>(i);
        if (x.flight_plan.legs[i].id == new_leg)
          pos_new = static_cast<int>(i);
      }
      for (int k = pos_new; pos_after >= 0 && k > pos_after + 1; --k)
        mx::designer::ops::move_leg_cai(x, new_leg, -1);
    }
    m_session->after_target_change_cai(x, new_leg);
  });
  doc.select_cai({ mx::designer::item_kind::leg, new_leg, "", 0 });
  m_session->set_status_cai("New " + new_leg + ": " + t.what, false);
}

// build 48: "Add waypoint": a task in the selected leg, not mandatory, any height.
void map_panel_cai::add_waypoint_here_cai()
{
  if (!designing_cai() || !m_details)
    return;
  auto&             doc = m_session->doc_cai();
  const auto&       row = m_details->row;
  const std::string leg = doc.selected_cai().leg;
  if (leg.empty())
    return;
  std::string task;
  doc.apply_cai("add waypoint at " + row.icao, [&](mx::mission::mission& x) {
    task = mx::designer::ops::add_waypoint_task_cai(x, leg, row.lat, row.lon, k_default_waypoint_radius_nm * 1852.0);
  });
  if (task.empty())
    return;
  doc.select_cai({ mx::designer::item_kind::task, leg, task, 0 });
  m_session->set_status_cai(fmt::format("{}: waypoint {} within {:.0f} nm of {} (not mandatory)", leg, task, k_default_waypoint_radius_nm, row.icao), false);
}

// build 77: a task at this airport in the selected leg (land in its area, reach a point over it,
// park at the selected ramp); selected in the Inspector afterwards
void map_panel_cai::add_task_here_cai(task_here kind)
{
  if (!designing_cai() || !m_details)
    return;
  auto&             doc = m_session->doc_cai();
  const auto&       row = m_details->row;
  const std::string leg = doc.selected_cai().leg;
  if (leg.empty())
    return;
  std::string lowercase_icao = row.icao;   // ids are lower case (N1)
  for (char& letter : lowercase_icao)
    letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
  mx::designer::ops::target_area area;
  std::string                    prefix;
  bool                           on_ground = true;
  std::string                    what;
  switch (kind)
  {
    case task_here::land:
      area   = land_target_cai(row, m_airports.boundary_cai(row.id), m_details->runways, m_details->ramps).area;
      prefix = "land_" + lowercase_icao;
      what   = "land at " + row.icao;
      break;
    case task_here::reach:
      area.center_lat = row.lat;
      area.center_lon = row.lon;
      area.radius_m   = k_reach_task_radius_nm * 1852.0;
      on_ground       = false;
      prefix          = "reach_" + lowercase_icao;
      what            = fmt::format("reach a point over {} (any height)", row.icao);
      break;
    case task_here::park:
      if (!m_selected_ramp)
        return;
      area.center_lat = m_selected_ramp->lat;
      area.center_lon = m_selected_ramp->lon;
      area.radius_m   = k_park_task_radius_m;
      prefix          = "park_" + lowercase_icao;
      what            = "park at " + m_selected_ramp->name;
      break;
  }
  std::string task;
  doc.apply_cai("add task: " + what, [&](mx::mission::mission& x) { task = mx::designer::ops::add_area_task_cai(x, leg, area, on_ground, prefix); });
  if (task.empty())
    return;
  doc.select_cai({ mx::designer::item_kind::task, leg, task, 0 });
  m_session->set_status_cai(fmt::format("{}: task {}: {}", leg, task, what), false);
  LOG_INFO("designer: {}: task {}: {}", leg, task, what);
}

void map_panel_cai::set_target_park_cai(const mx::db::airport_row& row, std::optional<mx::db::ramp_row> ramp)
{
  mx::designer::ops::target_area area;
  area.radius_m = mx::map::k_default_park_radius_m;
  std::string what;
  if (!ramp && m_details && m_details->row.id == row.id)
  {
    // a random ramp: the plane's size first, then bigger / smaller (as in v3)
    if (const auto i = mx::map::pick_ramp_cai(m_details->ramps, mission_category_cai(), m_rng))
      ramp = m_details->ramps[*i];
  }
  if (ramp)
  {
    area.center_lat = ramp->lat;
    area.center_lon = ramp->lon;
    what = fmt::format("park at {} ({:.8f}, {:.8f}), within {:.0f} m", ramp->name.empty() ? "a ramp" : ramp->name, ramp->lat, ramp->lon, area.radius_m);
  }
  else if (m_details && m_details->row.id == row.id && !m_details->runways.empty())
  {
    // no ramp suits: the centre of the longest runway
    const auto& w   = m_details->runways.front();
    area.center_lat = (w.lat1 + w.lat2) * 0.5;
    area.center_lon = (w.lon1 + w.lon2) * 0.5;
    area.radius_m   = mx::map::k_default_runway_park_radius_m;
    what = fmt::format("no ramp suits: stop at the centre of runway {}/{} ({:.8f}, {:.8f}), within {:.0f} m", w.end1, w.end2, area.center_lat,
                       area.center_lon, area.radius_m);
  }
  else
  {
    area.center_lat = row.lat;
    area.center_lon = row.lon;
    area.radius_m   = k_default_airport_land_radius_m;
    what = fmt::format("no ramp or runway: within {:.0f} m of {:.8f}, {:.8f}", area.radius_m, row.lat, row.lon);
  }
  apply_target_cai(row, area, what);
}

// build 81 fix1 / 102 fix11: the airport card steps aside, and pops back.
//   tucks:   only during a mission: the map was panned by hand more than k_card_tuck_pan_px (or
//            zoomed about a step) since the card came out; never while the mouse is inside it.
//            The plugin's own moves (a plate's fit, centre on, following the plane) do not count,
//            and there is no timer (card_steps_aside_cai)
//   pops:    the mouse rests k_card_pop_sec on its tab, or a click on the tab (VR)
// Returns true when tucked (the tab was drawn instead of the card).
bool map_panel_cai::update_card_tuck_cai(ImVec2 origin, ImVec2 size)
{
  const double now      = ImGui::GetTime();
  const ImVec2 mouse    = ImGui::GetIO().MousePos;
  const bool   mouse_in = !m_card_tucked && mouse.x >= m_card_rect.first.x && mouse.x <= m_card_rect.second.x && mouse.y >= m_card_rect.first.y &&
                          mouse.y <= m_card_rect.second.y;
  const auto&  state    = m_view.state_cai();
  const void*  plate    = m_procs.plate_identity_cai();
  // 102 fix11: a move by the plugin (no hand move this frame) moves the anchor along with it
  if (m_view.hand_moves_cai() == m_card_hand_moves)
    m_card_anchor = state;
  m_card_hand_moves = m_view.hand_moves_cai();
  auto*        flight_now     = m_session != nullptr ? m_session->flight_cai() : nullptr;
  const auto*  runner_now     = flight_now != nullptr ? flight_now->runner_cai() : nullptr;
  const bool   mission_active = runner_now != nullptr && runner_now->state_cai() == mx::engine::run_state::running;
  if (m_card_pop_pending)   // 90 fix2: its airport was clicked again
  {
    m_card_pop_pending = false;
    pop_card_cai();
  }
  if (m_details && m_details->row.id != m_card_airport)   // another airport: its card comes out
  {
    m_card_airport = m_details->row.id;
    pop_card_cai();
    m_card_plate = plate;
  }
  if (!m_card_tucked)
  {
    const double moved_px = std::hypot((state.center_lon - m_card_anchor.center_lon) * m_view.px_per_lon_deg_cai(),
                                       (state.center_lat - m_card_anchor.center_lat) * static_cast<double>(state.ppd));
    const double zoom     = static_cast<double>(state.ppd) / std::max(1.0, static_cast<double>(m_card_anchor.ppd));
    if (card_steps_aside_cai(mission_active, mouse_in, moved_px, zoom))
    {
      m_card_tucked = true;
      LOG_TRACE(ui, "map: the airport card steps aside (the map was moved by hand)");
    }
  }
  m_card_plate = plate;
  if (!m_card_tucked)
    return false;

  // the tab at the right edge: an arrow and the ICAO, one letter a line
  const float  font = ImGui::GetFontSize();
  const ImVec2 tab(font * 2.2f, font * 7.0f);
  const ImVec2 at(origin.x + size.x - tab.x - 2.0f, origin.y + font * 0.5f);
  ImGui::PushStyleColor(ImGuiCol_ChildBg, theme::k_button);
  ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
  bool pop = false;
  if (ui_begin_floating_child_cai("##airport_tab", at, tab, ImGuiChildFlags_None, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar))
  {
    pop                = ImGui::InvisibleButton("##airport_tab_button", tab);
    const bool hovered = ImGui::IsItemHovered();
    if (hovered)
    {
      if (m_card_tab_hover_at < 0.0)
        m_card_tab_hover_at = now;
      pop = pop || now - m_card_tab_hover_at > k_card_pop_sec;
    }
    else
      m_card_tab_hover_at = -1.0;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImU32 ink  = ImGui::GetColorU32(theme::k_text_on_color);
    draw->AddText(ImVec2(at.x + font * 0.6f, at.y + font * 0.3f), ink, ICON_FA_CHEVRON_LEFT);
    const std::string icao = m_details ? m_details->row.icao : std::string{};
    float             y    = at.y + font * 1.6f;
    for (std::size_t index = 0; index < icao.size() && index < 4; ++index)
    {
      const char letter[2] = { icao[index], 0 };
      draw->AddText(ImVec2(at.x + font * 0.7f, y), ink, letter);
      y += font * 1.1f;
    }
  }
  ImGui::EndChild();
  m_view.add_blocked_rect_cai(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
  ImGui::PopStyleVar();
  ImGui::PopStyleColor();
  if (pop)
    pop_card_cai();
  return !pop;
}

void map_panel_cai::pop_card_cai()
{
  m_card_tucked        = false;
  m_card_anchor        = m_view.state_cai();
  m_card_hand_moves    = m_view.hand_moves_cai();
  m_card_tab_hover_at  = -1.0;
}

void map_panel_cai::ui_airport_panel_cai()
{
  if (!m_details)
    return;
  const auto&  d  = *m_details;
  const ImVec2 o  = m_view.origin_cai();
  const ImVec2 sz = m_view.size_cai();
  // fix1: about a third of the map (between 14 and 20 em), so a plate card fits beside it
  const float  font = ImGui::GetFontSize();
  const float  w    = std::min(sz.x * 0.55f, std::clamp(sz.x * k_card_map_part, font * k_card_min_em, font * k_card_max_em));
  if (update_card_tuck_cai(o, sz))
    return;   // tucked: only its tab shows
  // build 67: opaque: nothing under it shows through. 102 fix17: a dark theme (Night): the theme's
  // card colour, so its light text reads (before: always near white, the text unreadable)
  const auto& card_palette = theme::palette_cai();
  ImGui::PushStyleColor(ImGuiCol_ChildBg, card_palette.dark ? card_palette.card_bg : ImVec4(0.97f, 0.97f, 0.99f, 1.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
  // build 67 fix1: floating (drawn whole on its own layer, over the plate cards); the header
  // row (copy, ICAO - name, close) stays at the top, the rest scrolls under it
  if (ui_begin_floating_child_cai("##airport_panel", ImVec2(o.x + sz.x - w - 6.0f, o.y + 6.0f), ImVec2(w, m_view.visible_height_cai() - 12.0f), ImGuiChildFlags_Borders,   // build 71: above the status bar
                                  ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))   // build 58 fix2: a drag here never moves the Map window
  {
    const auto& a = d.row;
    // header: ICAO - name, close
    // build 47: the copy button before the ICAO
    if (ui_icon_button_cai("##copy_icao", ICON_FA_COPY, theme::k_button))
      copy_cai(a.icao);
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("Copy the ICAO");
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ui_text_ellipsis_cai(a.icao + (a.name.empty() ? "" : " - " + a.name), ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight() * 1.5f);
    ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::GetFrameHeight());
    if (ui_icon_button_cai("##close_ap", ICON_FA_TIMES, theme::k_button))
      m_details.reset();
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("Close the airport card (Esc)");
    if (!m_details)
    {
      ImGui::EndChild();
      ImGui::PopStyleVar();
      ImGui::PopStyleColor();
      return;
    }
    ImGui::Separator();
    // build 67 fix1: the rest scrolls under the header
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
    ImGui::BeginChild("##airport_body", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None, ImGuiWindowFlags_NoMove);
    ImGui::PopStyleColor();
    // 103: the Flight plan page: this airport as From, To, Alternate or a waypoint
    // (103 fix3: first, right after the name, not under the weather)
    if (m_plan_mode && plan_pick_airport)
    {
      const std::string icao = a.icao;
      if (ui_button_cai(ICON_FA_PLANE_DEPARTURE " Departure"))
        plan_pick_airport(plan_role::from, icao);
      ImGui::SameLine();
      if (ui_button_cai(ICON_FA_PLANE_ARRIVAL " Arrival"))
        plan_pick_airport(plan_role::to, icao);
      ImGui::SameLine();
      if (ui_button_cai("Alternate"))
        plan_pick_airport(plan_role::alternate, icao);
      ImGui::SameLine();
      if (ImGui::GetContentRegionAvail().x < ImGui::CalcTextSize(ICON_FA_PLUS " Route").x + ImGui::GetStyle().FramePadding.x * 2.0f)
        ImGui::NewLine();
      if (ui_button_cai(ICON_FA_PLUS " Route"))
        plan_pick_airport(plan_role::waypoint, icao);
      if (ImGui::IsItemHovered())
        ui_tooltip_cai("Add this airport to the route");
      ImGui::Separator();
    }
    const char* type = a.is_oilrig ? "oil rig" : (a.ap_type == 17 ? "heliport" : (a.ap_type == 16 ? "seaplane base" : "airport"));
    // build 48: "USA United States" -> "United States" (the region code is left out)
    std::string country = a.country;
    if (const auto sp = country.find(' '); sp != std::string::npos && sp >= 2 && sp <= 3
        && std::all_of(country.begin(), country.begin() + static_cast<std::ptrdiff_t>(sp), [](char ch) { return ch >= 'A' && ch <= 'Z'; }))
      country = country.substr(sp + 1);
    ui_wrapped_text_cai(fmt::format("{}{}{} \xC2\xB7 {} ft \xC2\xB7 {}", country, country.empty() ? "" : " \xC2\xB7 ", type, a.elev_ft,
                                    a.is_custom ? "custom scenery" : "global scenery"));
    // build 41: the airport's datum
    // build 48: small icons like the title's copy button (not big blue buttons)
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(theme::k_text_dim, "%.8f, %.8f", a.lat, a.lon);
    ImGui::SameLine();
    if (ui_icon_button_cai("##copy_datum", ICON_FA_COPY, theme::k_button))
      copy_cai(fmt::format("{:.8f}, {:.8f}", a.lat, a.lon));
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("Copy the airport's position");
    // build 42: METAR, with its source
    {
      // build 73 fix1: the METARs in a box of their own
      ImGui::PushStyleColor(ImGuiCol_ChildBg, theme::palette_cai().dark ? theme::palette_cai().panel_bg : ImVec4(1.0f, 1.0f, 1.0f, 0.6f));   // 102 fix17
      ImGui::BeginChild("##metar_box", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding,
                        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar);
      ImGui::PopStyleColor();
      if (ui_icon_button_cai("##metar", ICON_FA_SYNC, theme::k_button))
      {
        m_metar_force = true;   // build 69: the internet one too, not from the 10 minute cache
        read_metar_cai();
      }
      if (ImGui::IsItemHovered())
        ui_tooltip_cai("Read the METAR again");
      ImGui::SameLine();
      // build 69: the internet on / off
      bool* net = m_session != nullptr ? &m_session->settings_cai().metar_internet : nullptr;
      if (net != nullptr)
      {
        if (ui_icon_button_cai("##metar_net", ICON_FA_GLOBE, *net ? theme::k_button : theme::k_button_off))
        {
          *net = !*net;
          if (*net)
            read_metar_cai();
        }
        if (ImGui::IsItemHovered())
          ui_tooltip_cai(*net ? "Internet METAR (aviationweather.gov): on. Click: off" : "Internet METAR (aviationweather.gov): off. Click: on");
        ImGui::SameLine();
      }
      ImGui::TextUnformatted("METAR");
      // build 72 fix1: every METAR line wraps to the card (a long one ran off it)
      auto lmbda_dim_wrapped = [](const std::string& text) {
        ImGui::PushStyleColor(ImGuiCol_Text, theme::k_text_dim);
        ImGui::TextWrapped("%s", text.c_str());
        ImGui::PopStyleColor();
      };
      if (m_metar.empty())
        lmbda_dim_wrapped("X-Plane: none (live weather has none here, or it is off)");
      else
      {
        const int age_min = static_cast<int>((ImGui::GetTime() - m_metar_at) / 60.0);
        lmbda_dim_wrapped(fmt::format("{}, read {} min ago:", m_metar_source, age_min));
        ui_wrapped_text_cai(m_metar);
      }
      // build 69: from the internet
      if (net != nullptr && *net)
        if (const auto net_metar = m_metar_net.get_cai(a.icao))
        {
          if (net_metar->busy)
            lmbda_dim_wrapped(fmt::format("Reading the METAR from {} ...", mx::weather::k_metar_source_net));
          else
          {
            const int age_min = static_cast<int>(std::chrono::duration_cast<std::chrono::minutes>(std::chrono::steady_clock::now() - net_metar->at).count());
            if (!net_metar->error.empty())
              {
              ImGui::PushStyleColor(ImGuiCol_Text, theme::k_warn_text);
              ImGui::TextWrapped("%s: %s", mx::weather::k_metar_source_net, net_metar->error.c_str());
              ImGui::PopStyleColor();
            }
            if (net_metar->text.empty() && net_metar->error.empty())
            {
              lmbda_dim_wrapped(fmt::format("{}: no METAR for {}", mx::weather::k_metar_source_net, a.icao));
              // build 97: the nearest station that has one (the map's weather stations, else read around)
              auto nearest = mx::weather::nearest_station_cai(m_weather_area.stations_cai(), a.lat, a.lon, a.icao);
              if (!nearest)
              {
                m_nearest_area.poll_cai();
                nearest = mx::weather::nearest_station_cai(m_nearest_area.stations_cai(), a.lat, a.lon, a.icao);
                if (!nearest && !m_nearest_area.busy_cai())
                  m_nearest_area.request_cai({ a.lat - k_nearest_metar_box_deg, a.lat + k_nearest_metar_box_deg, a.lon - k_nearest_metar_box_deg,
                                               a.lon + k_nearest_metar_box_deg });
              }
              if (nearest)
              {
                lmbda_dim_wrapped(fmt::format("Nearest METAR: {}, {:.0f} nm:", nearest->station.icao, nearest->distance_nm));
                ui_wrapped_text_cai(nearest->station.raw);
              }
              else if (m_nearest_area.busy_cai())
                lmbda_dim_wrapped("Looking for the nearest station ...");
            }
            else if (!net_metar->text.empty())
            {
              lmbda_dim_wrapped(fmt::format("{}, read {} min ago:", mx::weather::k_metar_source_net, age_min));
              ui_wrapped_text_cai(net_metar->text);
            }
          }
        }
      ImGui::EndChild();   // build 73 fix1: ##metar_box
    }
    if (m_sim != nullptr && m_sim->is_ready_cai())
    {
      const auto p = m_sim->plane_cai();
      ImGui::TextColored(theme::k_text_dim, "%.1f nm, %03.0f\xC2\xB0 from the plane", mx::db::sql_distance_cai(p.lat, p.lon, a.lat, a.lon, 3440.065),
                         mx::db::sql_bearing_cai(p.lat, p.lon, a.lat, a.lon));
      // 97 fix9: no "End this leg here" on the airport card (the deck has End now)
    }

    // the Designer buttons (build 48): they follow the node selected in the outline
    //   Start selected          -> Set as start
    //   a leg (or inside one)   -> Set as target ▾ (of that leg), Add waypoint (to that leg)
    //   always                  -> New leg ▾
    const bool can_edit = designing_cai();
    using mx::designer::item_kind;
    const auto        sel        = can_edit ? m_session->doc_cai().selected_cai() : mx::designer::item_ref{};
    const bool        start_sel  = can_edit && sel.kind == item_kind::start;
    const std::string leg        = can_edit && !start_sel ? sel.leg : std::string{};
    ImGui::Spacing();
    // build 49: the next button goes on the same line when it fits (N2)
    // "row_end": the right edge (screen x) of the last button, taken right after it (a popup
    // drawn in between changes the "last item")
    auto lmbda_same_line_if_fits = [](const char* next_label, float row_end) {
      const ImGuiStyle& st   = ImGui::GetStyle();
      const float       need = ImGui::CalcTextSize(next_label, nullptr, true).x + st.FramePadding.x * 2.0f + st.ItemSpacing.x;
      if (row_end - ImGui::GetWindowPos().x + need <= ImGui::GetContentRegionMax().x)
        ImGui::SameLine();
    };
    float row_end = 0.0f;
    const char* k_new_leg_label = ICON_FA_PLUS " New leg " ICON_FA_CARET_DOWN;
    bool        has_buttons     = false;
    if (start_sel)
    {
      ImGui::BeginDisabled(m_starts.empty());
      if (ui_button_cai(ICON_FA_PLANE_DEPARTURE " Set as start"))
        set_start_cai(m_starts.front());
      ImGui::EndDisabled();
      if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ui_tooltip_cai(m_starts.empty() ? "This airport has no ramps and no runways."
                                        : ("\"You begin here.\" The suggested position: " + m_starts.front().label
                                           + ". Pick another one under Start positions.").c_str());
      ImGui::SameLine();
      ui_help_marker_cai("Replaces the current start (position, heading, ICAO and name).");
      row_end     = ImGui::GetItemRectMax().x;
      has_buttons = true;
    }
    if (!leg.empty())
    {
      if (ui_button_cai(fmt::format(ICON_FA_FLAG_CHECKERED " Set as target of {} " ICON_FA_CARET_DOWN, leg).c_str()))
        ImGui::OpenPopup("##target_menu");
      row_end = ImGui::GetItemRectMax().x;
      if (ImGui::IsItemHovered())
        ui_tooltip_cai(("\"" + leg + " ends here\": make this airport its target (land, or park at a ramp).").c_str());
      // build 77: "Add task to <leg>": the Designer adds a task (the pilot will see a waypoint)
      const std::string task_label = fmt::format(ICON_FA_MAP_PIN " Add task to {} " ICON_FA_CARET_DOWN, leg);
      lmbda_same_line_if_fits(task_label.c_str(), row_end);
      if (ui_button_cai(task_label.c_str()))
        ImGui::OpenPopup("##add_task_menu");
      row_end = ImGui::GetItemRectMax().x;
      if (ImGui::IsItemHovered())
        ui_tooltip_cai(fmt::format("A task in {} at this airport. The leg's target does not change.", leg).c_str());
      if (ImGui::BeginPopup("##add_task_menu"))
      {
        if (ImGui::MenuItem(fmt::format("Fly past (a waypoint within {:.0f} nm, any height, not mandatory)", k_default_waypoint_radius_nm).c_str()))
          add_waypoint_here_cai();
        if (ImGui::MenuItem(fmt::format("Land at {}", m_details->row.icao).c_str()))
          add_task_here_cai(task_here::land);
        if (ImGui::MenuItem(fmt::format("Reach this point (over {}, any height, within {:.1f} nm)", m_details->row.icao, k_reach_task_radius_nm).c_str()))
          add_task_here_cai(task_here::reach);
        if (m_selected_ramp)
          if (ImGui::MenuItem(fmt::format("Park at {} (on the ground, within {:.0f} m)", m_selected_ramp->name, k_park_task_radius_m).c_str()))
            add_task_here_cai(task_here::park);
        ImGui::EndPopup();
      }
      has_buttons = true;
    }
    // build 41: the two airport targets, each says what it means for the pilot
    if (ImGui::BeginPopup("##target_menu"))
    {
      ImGui::TextColored(theme::k_text_dim, "Target of %s at %s:", leg.c_str(), a.icao.c_str());
      if (ImGui::MenuItem(ICON_FA_PLANE_ARRIVAL " Land at the airport"))
        set_target_land_cai();
      ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetFontSize() * 22.0f);
      ImGui::TextColored(theme::k_text_dim, "Done when the plane is on the ground anywhere inside the airport (its boundary, or its runways + %.0f m).",
                         mx::map::k_default_runway_grace_m);
      ImGui::PopTextWrapPos();
      ImGui::Separator();
      if (ImGui::MenuItem(ICON_FA_DICE " Park at a ramp (random, suits the plane)"))
        set_target_park_cai(a, std::nullopt);
      ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetFontSize() * 22.0f);
      ImGui::TextColored(theme::k_text_dim,
                         "Done when the plane is on the ground within %.0f m of one ramp, picked now for the plane type (Mission info > plane type). "
                         "Pick another with the menu again, or choose one in the list below or on the map.",
                         mx::map::k_default_park_radius_m);
      ImGui::PopTextWrapPos();
      ImGui::EndPopup();
    }
    if (has_buttons)
      lmbda_same_line_if_fits(k_new_leg_label, row_end);
    if (!m_plan_mode)   // 103: not on the Flight plan page (its own buttons are above)
    {
      ImGui::BeginDisabled(!can_edit);
      if (ui_button_cai(k_new_leg_label))
        ImGui::OpenPopup("##new_leg_menu");
      ImGui::EndDisabled();
      if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ui_tooltip_cai(can_edit ? "\"Then fly on to here\": a new leg at this airport (after the selected leg, or at the end)" : "Open a mission first.");
    }
    if (can_edit && !start_sel && leg.empty())
    {
      ImGui::PushStyleColor(ImGuiCol_Text, theme::k_text_dim);
      ImGui::TextWrapped("Select the Start or a leg in the outline for more.");
      ImGui::PopStyleColor();
    }
    ImGui::SetNextWindowSizeConstraints(ImVec2(ImGui::GetFontSize() * 18.0f, 0.0f), ImVec2(ImGui::GetFontSize() * 26.0f, FLT_MAX));
    if (ImGui::BeginPopup("##new_leg_menu"))
    {
      auto lmbda_note = [](const char* text) {
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetFontSize() * 24.0f);
        ImGui::TextColored(theme::k_text_dim, "%s", text);
        ImGui::PopTextWrapPos();
      };
      if (ImGui::MenuItem(ICON_FA_PLANE_ARRIVAL " Land here"))
        add_leg_here_cai();
      lmbda_note("Land anywhere inside the airport (a heliport: on its helipad). Random ramp can change it to a ramp afterwards.");
      ImGui::Separator();
      ImGui::MenuItem(ICON_FA_SCROLL " Script based (no place)", nullptr, false, false);
      lmbda_note("A leg that is not tied to a place: its scripts decide when it ends. Comes in a later build.");
      ImGui::EndPopup();
    }

    // runways, with their ILS
    if (!d.runways.empty())
    {
      ui_separator_help_cai("Runways", nullptr);
      for (const auto& rw : d.runways)
      {
        ImGui::BulletText("%s/%s  %s \xC3\x97 %.0f m  %s", rw.end1.c_str(), rw.end2.c_str(), thousands_cai(rw.length_m).c_str(), rw.width_m,
                          rw.code == 101 ? "water" : surface_text_cai(rw.surface));
        for (const auto& i : d.ils)
          if (i.runway == rw.end1 || i.runway == rw.end2)
            ImGui::TextColored(theme::k_text_dim, "      %s %s  %.2f  %03.0f\xC2\xB0  %s", i.type.c_str(), i.runway.c_str(), i.freq / 100.0, i.course_deg,
                               i.ident.c_str());
      }
    }

    // frequencies
    if (!d.freqs.empty())
    {
      ui_separator_help_cai("Frequencies", nullptr);
      for (const auto& f : d.freqs)
        ImGui::Text("%-10s %.3f  %s", freq_kind_text_cai(f.code), f.freq_khz / 1000.0, f.name.c_str());
    }

    // build 51: approaches, SIDs, STARs; a checked one is drawn on the map
    ui_separator_help_cai("Procedures", "Check a procedure to draw it on the map (all its transitions). Hover a line for its leg; the data "
                                        "source is on the map's tool row. For flight simulation only, not for real-world navigation.");
    m_procs.ui_airport_section_cai(a.icao, a.lat, a.lon);

    // start positions: every ramp and runway end; the suggestion is only a suggestion
    if (!m_starts.empty())
    {
      int helipads = 0;
      for (const auto& r : d.ramps)
        helipads += r.is_helipad ? 1 : 0;
      // build 42: the list is for start and stops alike; the plane type says what "suits" means
      const auto ptype = plane_type_cai();
      if (ptype.category != m_starts_type.category)
      {
        m_starts_type = ptype;   // the type changed (Mission info, settings, another plane): sort again
        m_starts      = mx::map::start_choices_cai(d.ramps, d.runways, ptype.category);
      }
      // build 54: the counts on their own line (the title stays short: no scrollbar over it)
      ui_separator_help_cai("Ramps and runway ends",
                            "Any position can be used, for the start or as a target. A check mark: it suits the plane type.\n"
                            "A ! means it may not suit it; it is your choice.");
      ImGui::TextColored(theme::k_text_dim, "%d ramps, %d helipads", static_cast<int>(d.ramps.size()) - helipads, helipads);
      ImGui::TextColored(theme::k_text_dim, "Plane type: %s (%s)", mx::db::plane_category_text_cai(ptype.category), ptype.source.c_str());
      // fix4: a split button. "Random ramp" picks and marks a ramp at once; the arrow opens
      // the menu for it (Start here / Copy position).
      ImGui::BeginDisabled(d.ramps.empty());
      if (ui_button_cai(ICON_FA_DICE " Random ramp##pick_random"))
      {
        if (const auto pick = mx::map::pick_ramp_cai(d.ramps, ptype.category, m_rng))
        {
          m_random_ramp = d.ramps[*pick];
          select_ramp_cai(m_random_ramp->name, m_random_ramp->lat, m_random_ramp->lon);
          m_view.center_on_cai(m_random_ramp->lat, m_random_ramp->lon, std::max(m_view.state_cai().ppd, k_ramp_ppd * 2.0f));
          // build 43: used at once for the node selected in the outline (Undo reverts it)
          if (can_edit)
            use_point_cai(m_random_ramp->name.empty() ? "Ramp" : m_random_ramp->name, m_random_ramp->lat, m_random_ramp->lon,
                          m_random_ramp->heading_deg, a);
        }
        else
        {
          m_random_ramp.reset();
          m_session->set_status_cai("No ramp suits a " + std::string(mx::db::plane_category_text_cai(ptype.category)) + " plane here.", true);
        }
      }
      if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ui_tooltip_cai(("Pick a random ramp that suits the plane type (its size first, then bigger ramps for a small plane, "
                        "smaller for a big one) and use it at once: " + use_label_cai() + ".\nThe arrow: copy it (and start here, at the start airport).").c_str());
      ImGui::SameLine(0.0f, 2.0f);
      ImGui::BeginDisabled(!m_random_ramp);
      if (ui_button_cai(ICON_FA_CARET_DOWN "##random_menu"))
        ImGui::OpenPopup("##random_ramp");
      ImGui::EndDisabled();
      if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ui_tooltip_cai(m_random_ramp ? "Use the picked ramp" : "Pick a random ramp first");
      ImGui::EndDisabled();
      if (ImGui::BeginPopup("##random_ramp"))
      {
        if (m_random_ramp)
        {
          const auto& r = *m_random_ramp;
          ImGui::TextUnformatted(r.name.empty() ? "Ramp" : r.name.c_str());
          ImGui::TextColored(theme::k_text_dim, "%.8f, %.8f  %03.0f\xC2\xB0", r.lat, r.lon, r.heading_deg);
          ImGui::Separator();
          if (is_start_airport_cai(a) && ImGui::MenuItem(ICON_FA_PLANE " Start here", nullptr, false, can_edit))
          {
            mx::map::start_choice c;
            c.label       = r.name.empty() ? "Ramp" : r.name;
            c.lat         = r.lat;
            c.lon         = r.lon;
            c.heading_deg = r.heading_deg;
            set_start_cai(c);
          }
          if (ImGui::MenuItem(ICON_FA_COPY " Copy position"))
            copy_cai(fmt::format("{:.8f}, {:.8f}", r.lat, r.lon));
        }
        ImGui::EndPopup();
      }
      const bool is_start_airport = is_start_airport_cai(a);   // fix1: only the start airport's ramps can be the start
      if (!is_start_airport && can_edit)
      {
        ImGui::PushStyleColor(ImGuiCol_Text, theme::k_text_dim);
        ImGui::TextWrapped("Not the start airport: select the Start in the outline, then \"Set as start\" at the top makes it one.");   // fix2: wraps
        ImGui::PopStyleColor();
      }
      for (std::size_t i = 0; i < m_starts.size(); ++i)
      {
        const auto& c = m_starts[i];
        ImGui::PushID(static_cast<int>(i));
        if (is_start_airport)
        {
          ImGui::BeginDisabled(!can_edit);
          if (ui_icon_button_cai("##use", ICON_FA_PLANE, theme::k_button))
            set_start_cai(c);
          ImGui::EndDisabled();
          if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ui_tooltip_cai(can_edit ? "Start here (the mission's start position)" : "Open a mission first.");
          ImGui::SameLine();
        }
        // build 43: use it for the node selected in the outline (the label says what that does)
        ImGui::BeginDisabled(!can_edit);
        if (ui_icon_button_cai("##use_sel", ICON_FA_LOCATION_ARROW, theme::k_button))
          use_point_cai(c.label, c.lat, c.lon, c.heading_deg, a);
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
          ui_tooltip_cai(can_edit ? use_label_cai().c_str() : "Open a mission first.");
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        const char* mark = c.what == mx::map::start_choice::kind::runway ? ICON_FA_ROAD : (c.fits ? ICON_FA_CHECK : ICON_FA_EXCLAMATION);
        ImGui::TextColored(c.fits ? theme::k_saved_text : theme::k_warn_text, "%s", mark);
        ImGui::SameLine();
        // build 41: the row itself shows the position on the map
        const std::string row_text = fmt::format("{}{}  {:03.0f}\xC2\xB0##row", c.label, c.suggested ? " (suggested)" : "", c.heading_deg);
        const bool        is_sel   = m_selected_ramp && m_selected_ramp->lat == c.lat && m_selected_ramp->lon == c.lon;
        if (is_sel && m_scroll_to_selected)
        {
          ImGui::SetScrollHereY(0.3f);   // build 45: a ramp clicked on the map shows in the list
          m_scroll_to_selected = false;
        }
        if (ImGui::Selectable(row_text.c_str(), is_sel))
        {
          select_ramp_cai(c.label, c.lat, c.lon);   // build 42: marked on the map
          m_view.center_on_cai(c.lat, c.lon, std::max(m_view.state_cai().ppd, k_ramp_ppd * 2.0f));
        }
        if (ImGui::IsItemHovered())
          ui_tooltip_cai(fmt::format("{:.8f}, {:.8f}\nClick: show it on the map", c.lat, c.lon).c_str());
        ImGui::PopID();
      }
    }
    // fix1: "back to top", floating at the bottom-right once scrolled down more than a screen
    // 105: in the card's corner, every size from the card's font (the smaller card too); the list
    // ends with room for it, so it never covers the last row
    const float side = ImGui::GetFrameHeight() * 1.3f;
    const float gap  = ImGui::GetFontSize() * 0.25f;
    ImGui::Dummy(ImVec2(1.0f, side + gap));
    if (ImGui::GetScrollY() > ImGui::GetWindowHeight())
    {
      const ImVec2 wp   = ImGui::GetWindowPos();
      const ImVec2 ws   = ImGui::GetWindowSize();
      // build 76: in a small window of its own over the list: in X-Plane the row under it took the
      // click (the first item under the mouse wins); a child window on top always gets it
      const ImVec2 at(wp.x + ws.x - side - ImGui::GetStyle().ScrollbarSize - gap, wp.y + ws.y - side - gap);
      bool         to_top = false;
      ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
      ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
      if (ui_begin_floating_child_cai("##to_top_box", at, ImVec2(side, side), ImGuiChildFlags_None,
                                      ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
      {
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, side * 0.5f);
        to_top = ImGui::Button(ICON_FA_ARROW_UP "##to_top", ImVec2(side, side));
        ImGui::PopStyleVar();
        if (ImGui::IsItemHovered())
          ui_tooltip_cai("Back to the top");
      }
      ImGui::EndChild();
      ImGui::PopStyleColor();
      ImGui::PopStyleVar();
      if (to_top)
        ImGui::SetScrollY(0.0f);   // the list's own scroll (this window again)
    }
    ImGui::EndChild();   // build 67 fix1: ##airport_body
  }
  ImGui::EndChild();
  m_view.add_blocked_rect_cai(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());   // build 58 fix1
  m_card_rect = { ImGui::GetItemRectMin(), ImGui::GetItemRectMax() };            // fix1: the mouse inside keeps it out
  ImGui::PopStyleVar();
  ImGui::PopStyleColor();
}

} // namespace mx::ui
