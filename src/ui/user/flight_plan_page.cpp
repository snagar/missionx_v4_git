// =====================================================================================
// src/ui/user/flight_plan_page.cpp
// Developer: Snagar.Dev
//
// Role: see flight_plan_page.hpp (build 103).
// =====================================================================================

#include "ui/user/flight_plan_page.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <ctime>

#include <IconsFontAwesome5.h>
#include <fmt/format.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include "core/flightplan/fms_export.hpp"
#include "core/flightplan/runway_wind.hpp"
#include "core/log/log.hpp"
#include "core/settings/settings.hpp"
#include "core/util/status_board.hpp"
#include "core/util/utf8_path.hpp"
#include "ui/common/clipboard.hpp"
#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"

namespace mx::ui
{

namespace fp = mx::flightplan;

namespace
{

constexpr int    k_transition_ft      = 18000;   // FL from here (a simple rule for the display)
constexpr int    k_feet_per_level     = 100;
constexpr int    k_icao_chars         = 7;
constexpr float  k_map_share          = 0.58f;   // the map's share of the width when it is on
constexpr double k_map_plane_span_deg = 0.4;
constexpr int    k_stage_count        = 3;       // 104: takeoff, cruise, descent
constexpr float  k_map_min_em         = 12.0f;   // 104: the bigger map is never lower than this (x the font size)     // 103 fix3: the map opens on the plane, this far around it (about 50 nm across)
constexpr double k_export_arm_sec     = 4.0;
constexpr float  k_word_gap_em        = 0.35f;

std::string upper_cai(std::string text)
{
  std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
  return text;
}

std::string trim_cai(const std::string& text)
{
  const auto first = text.find_first_not_of(" \t\r\n");
  if (first == std::string::npos)
    return {};
  return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}

std::string cruise_text_cai(int feet)
{
  if (feet <= 0)
    return {};
  return feet >= k_transition_ft ? fmt::format("FL{:03d}", feet / k_feet_per_level) : fmt::format("{}", feet);
}

// "FL370", "370" with FL, "4500", "4,500 ft" -> feet; nullopt when it is not a number
std::optional<int> cruise_from_text_cai(std::string text)
{
  text = upper_cai(trim_cai(text));
  text.erase(std::remove_if(text.begin(), text.end(), [](char c) { return c == ',' || c == ' '; }), text.end());
  const bool level = text.rfind("FL", 0) == 0;
  if (level)
    text = text.substr(2);
  if (text.size() > 2 && text.substr(text.size() - 2) == "FT")
    text = text.substr(0, text.size() - 2);
  if (text.empty() || !std::all_of(text.begin(), text.end(), [](unsigned char c) { return std::isdigit(c) != 0; }) || text.size() > 5)
    return std::nullopt;
  const int value = std::stoi(text);
  return level ? value * k_feet_per_level : value;
}

std::string date_text_cai(std::int64_t unix_time)
{
  if (unix_time <= 0)
    return {};
  const std::time_t t = static_cast<std::time_t>(unix_time);
  std::tm           local{};
#if defined(_WIN32)
  localtime_s(&local, &t);
#else
  localtime_r(&t, &local);
#endif
  return fmt::format("{:04d}-{:02d}-{:02d} {:02d}:{:02d}", local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min);
}

const char* kind_label_cai(const std::string& kind)
{
  if (kind == fp::k_kind_direct)
    return "Direct";
  if (kind == fp::k_kind_vfr)
    return "VFR";
  if (kind == fp::k_kind_ifr)
    return "IFR";
  return "Your route";
}

} // namespace

flight_plan_page_cai::flight_plan_page_cai(mx::settings::settings_data& settings, flight_plan_services services)
  : m_settings(settings), m_services(std::move(services))
{
  // the last plan (current.json) comes back after a restart
  if (m_services.plans_folder)
  {
    std::string error;
    if (const auto plan = fp::load_plan_cai(fp::plan_file_cai(m_services.plans_folder(), fp::k_current_plan_name), error))
      set_plan_cai(*plan);
  }
  if (m_plan.cruise_ft > 0)
    m_cruise_text = cruise_text_cai(m_plan.cruise_ft);
}

double flight_plan_page_cai::now_cai() const
{
  return m_services.now_sec ? m_services.now_sec() : ImGui::GetTime();
}

bool flight_plan_page_cai::locked_cai() const
{
  return m_services.in_flight && m_services.in_flight();
}

void flight_plan_page_cai::set_plan_cai(const fp::flight_plan& plan)
{
  m_plan           = plan;
  m_from_text      = plan.from.icao;
  m_to_text        = plan.to.icao;
  m_alternate_text = plan.alternate.icao;
  m_cruise_text    = cruise_text_cai(plan.cruise_ft);
  m_own_route.clear();
  m_route_editing = false;
  parse_cai();
}

void flight_plan_page_cai::set_route_text_cai(const std::string& text)
{
  m_plan.route = text;
  m_plan.kind.clear();
  changed_cai();
}

void flight_plan_page_cai::changed_cai()
{
  m_dirty      = true;
  m_changed_at = now_cai();
  m_new_armed  = false;
  parse_cai();
}

void flight_plan_page_cai::save_current_cai()
{
  if (!m_services.plans_folder)
    return;
  std::string error;
  if (!fp::save_plan_cai(fp::plan_file_cai(m_services.plans_folder(), fp::k_current_plan_name), m_plan, error))
    LOG_WARN("flight plan: {}", error);
  m_changed_at = -1.0;
}

std::optional<plan_airport_info> flight_plan_page_cai::airport_cai(const std::string& icao)
{
  if (icao.empty() || !m_services.airport)
    return std::nullopt;
  const double now = now_cai();
  if (const auto found = m_airports.find(icao); found != m_airports.end())
    if (found->second.info || now - found->second.asked_at < k_airport_retry_sec)
      return found->second.info;
  auto info        = m_services.airport(icao);
  m_airports[icao] = { info, now };
  return info;
}

std::optional<fp::place_candidate> flight_plan_page_cai::end_place_cai(const fp::plan_airport& end)
{
  const auto info = airport_cai(end.icao);
  if (!info)
    return std::nullopt;
  return fp::place_candidate{ info->icao, fp::point_kind::airport, info->lat, info->lon, "", info->name };
}

void flight_plan_page_cai::parse_cai()
{
  const bool nav = m_services.nav_ready && m_services.nav_ready();
  // the words: airports from the database, fixes and navaids from the nav data (when read)
  fp::place_finder finder;
  finder.procedure = m_services.finder.procedure;
  finder.places    = [this, nav](const std::string& ident) {
    std::vector<fp::place_candidate> out;
    if (nav && m_services.finder.places)
      out = m_services.finder.places(ident);
    // an airport on the way: ICAO words only (3 or 4 letters and digits), not every fix
    if (ident.size() >= 3 && ident.size() <= 4)
      if (const auto airport = airport_cai(ident))
        out.push_back({ airport->icao, fp::point_kind::airport, airport->lat, airport->lon, "", airport->name });
    return out;
  };
  m_route = fp::parse_route_cai(m_plan.route, end_place_cai(m_plan.from), end_place_cai(m_plan.to), finder);
  if (!nav)   // a word not found may be a fix that is not read yet
    m_route.notes.erase(std::remove_if(m_route.notes.begin(), m_route.notes.end(), [](const fp::route_note& n) { return n.problem; }),
                        m_route.notes.end());
  m_parsed_with_nav = nav;
  if (m_route.cruise_ft && m_plan.cruise_ft == 0)
  {
    m_plan.cruise_ft = *m_route.cruise_ft;
    m_cruise_text    = cruise_text_cai(m_plan.cruise_ft);
  }
}

// 103 fix3: an empty runway is "Auto": the wind's runway when there is one
std::string flight_plan_page_cai::runway_text_cai(const fp::plan_airport& end)
{
  if (!end.runway.empty())
    return end.runway;
  const auto wind = wind_runway_cai(end.icao);
  return wind ? "auto " + *wind : std::string("auto");
}

fp::flight_plan flight_plan_page_cai::plan_with_runways_cai()
{
  fp::flight_plan plan = m_plan;
  for (auto* end : { &plan.from, &plan.to, &plan.alternate })
    if (end->runway.empty() && !end->icao.empty())
      if (const auto wind = wind_runway_cai(end->icao))
        end->runway = *wind;
  return plan;
}

std::optional<std::string> flight_plan_page_cai::wind_runway_cai(const std::string& icao)
{
  const auto info = airport_cai(icao);
  if (!info || !m_services.metar)
    return std::nullopt;
  const auto wind = fp::metar_wind_cai(m_services.metar(icao));
  if (!wind)
    return std::nullopt;
  return fp::wind_runway_cai(info->runways, *wind);
}

void flight_plan_page_cai::update_next_point_cai()
{
  m_next_point.reset();
  if (!locked_cai() || !m_services.plane_at || m_route.points.size() < 2)
    return;
  const auto at = m_services.plane_at();
  if (!at)
    return;
  // the nearest point; the one after it when the plane is already past it
  std::size_t nearest = 0;
  double      best    = 0.0;
  for (std::size_t i = 0; i < m_route.points.size(); ++i)
  {
    const double nm = fp::route_distance_nm_cai(at->first, at->second, m_route.points[i].lat, m_route.points[i].lon);
    if (i == 0 || nm < best)
    {
      nearest = i;
      best    = nm;
    }
  }
  std::size_t next = nearest;
  if (nearest + 1 < m_route.points.size())
  {
    const auto& p = m_route.points[nearest];
    const auto& q = m_route.points[nearest + 1];
    if (fp::route_distance_nm_cai(at->first, at->second, q.lat, q.lon) < fp::route_distance_nm_cai(p.lat, p.lon, q.lat, q.lon))
      next = nearest + 1;
  }
  m_next_point = next;
}

void flight_plan_page_cai::new_plan_cai()
{
  fp::flight_plan fresh;
  fresh.cruise_ft = 0;
  set_plan_cai(fresh);
  m_saved_name.clear();
  m_dirty      = false;
  m_changed_at = now_cai();
  m_new_armed  = false;
}

bool flight_plan_page_cai::load_cai(const std::string& name)
{
  std::string error;
  const auto  plan = fp::load_plan_cai(fp::plan_file_cai(m_services.plans_folder(), name), error);
  if (!plan)
  {
    mx::util::status_board_instance_cai().warn_cai(fmt::format("Flight plan {}: {}", name, error));
    return false;
  }
  set_plan_cai(*plan);
  m_saved_name = name;
  m_dirty      = false;
  m_changed_at = now_cai();   // current.json follows
  m_view       = view::plan;
  return true;
}

bool flight_plan_page_cai::save_as_cai(const std::string& name_in)
{
  const std::string name = trim_cai(name_in);
  if (!fp::plan_file_name_ok_cai(name) || !m_services.plans_folder)
    return false;
  std::string error;
  m_plan.made_with.clear();   // the version that saves it now
  if (m_plan.airac.empty() && m_services.airac)
    m_plan.airac = m_services.airac();
  if (!fp::save_plan_cai(fp::plan_file_cai(m_services.plans_folder(), name), m_plan, error))
  {
    mx::util::status_board_instance_cai().warn_cai(fmt::format("Flight plan: {}", error));
    return false;
  }
  m_saved_name   = name;
  m_dirty        = false;
  m_save_open    = false;
  m_save_replace = false;
  save_current_cai();
  mx::util::status_board_instance_cai().info_cai(fmt::format("Flight plan saved: {}", name));
  return true;
}

bool flight_plan_page_cai::export_fms_cai()
{
  if (!m_plan.has_ends_cai() || !m_services.fms_folder)
    return false;
  const auto  file = m_services.fms_folder() / mx::util::from_utf8_cai(fp::fms_file_name_cai(m_plan, m_saved_name));
  std::string error;
  if (!fp::write_fms_cai(file, fp::fms_text_cai(plan_with_runways_cai(), m_route, m_services.airac ? m_services.airac() : std::string{}), error))
  {
    mx::util::status_board_instance_cai().warn_cai(fmt::format("X-Plane flight plan: {}", error));
    return false;
  }
  mx::util::status_board_instance_cai().info_cai(fmt::format("X-Plane flight plan written: Output/FMS plans/{}", mx::util::to_utf8_cai(file.filename())));
  return true;
}

void flight_plan_page_cai::pick_airport_cai(plan_pick role, const std::string& icao_in)
{
  const std::string icao = upper_cai(icao_in);
  if (icao.empty())
    return;
  if (role == plan_pick::waypoint)
  {
    add_word_cai(icao);
    return;
  }
  // From is fixed once airborne in a mission
  if (role == plan_pick::from && locked_cai() && m_services.airborne && m_services.airborne())
  {
    mx::util::status_board_instance_cai().warn_cai("From cannot change: you are airborne");
    return;
  }
  auto& end  = role == plan_pick::from ? m_plan.from : (role == plan_pick::to ? m_plan.to : m_plan.alternate);
  auto& text = role == plan_pick::from ? m_from_text : (role == plan_pick::to ? m_to_text : m_alternate_text);
  if (end.icao != icao)
  {
    end.icao = icao;
    end.runway.clear();
  }
  text = icao;
  changed_cai();
}

void flight_plan_page_cai::add_word_cai(const std::string& word)
{
  std::string route = trim_cai(m_plan.route);
  route += (route.empty() ? "" : " ") + upper_cai(word);
  set_route_text_cai(route);
}

void flight_plan_page_cai::show_list_cai(bool on)
{
  if (on && m_services.plans_folder)
    m_list = fp::list_plans_cai(m_services.plans_folder());
  m_view = on ? view::list : view::plan;
}

// ---------------------------------------------------------------- drawing

// 104: the page's work for a frame (also when only its map is shown, on the Map page)
void flight_plan_page_cai::tick_cai()
{
  if (m_tick_frame == ImGui::GetFrameCount())
    return;
  m_tick_frame = ImGui::GetFrameCount();
  // the nav data or an airport's SIDs / STARs arrived: the words are read again
  const bool busy = m_services.nav_busy && m_services.nav_busy();
  if ((!m_parsed_with_nav && m_services.nav_ready && m_services.nav_ready()) || (m_nav_was_busy && !busy))
    parse_cai();
  m_nav_was_busy = busy;
  if (m_changed_at >= 0.0 && now_cai() - m_changed_at > k_plan_autosave_sec)
    save_current_cai();
  update_next_point_cai();
}

std::string flight_plan_page_cai::summary_cai() const
{
  if (!m_plan.has_ends_cai())
    return "No From and To yet";
  const int count = m_route.enroute_count_cai();
  return fmt::format("{} " ICON_FA_ARROW_RIGHT " {} \xC2\xB7 {} waypoint{}", m_plan.from.icao, m_plan.to.icao, count, count == 1 ? "" : "s");
}

std::vector<plan_map_point> flight_plan_page_cai::map_line_cai() const
{
  std::vector<plan_map_point> line;
  for (std::size_t i = 0; i < m_route.points.size(); ++i)
  {
    const auto& p = m_route.points[i];
    line.push_back({ p.lat, p.lon, p.kind == fp::point_kind::map_point ? std::string{} : p.ident, m_next_point && *m_next_point == i });
  }
  return line;
}

// the map (fills the space it is given); fit_when_opened: on the plane when it comes on screen
void flight_plan_page_cai::ui_map_cai(bool compact, bool fit_when_opened)
{
  if (!m_services.draw_map)
    return;
  const bool opened = m_map_frame < ImGui::GetFrameCount() - 1;   // 103 fix3: not on screen the frame before
  m_map_frame       = ImGui::GetFrameCount();
  m_services.draw_map(map_line_cai(), compact);
  if (opened && fit_when_opened)   // after the draw: the map knows its size now
    map_opened_cai();
}

void flight_plan_page_cai::ui_draw_map_only_cai()
{
  tick_cai();
  ui_map_cai(false, false);   // the Map page keeps its own view
}

void flight_plan_page_cai::ui_draw_cai()
{
  tick_cai();

  if (m_view == view::list)
  {
    ui_list_cai();
    return;
  }
  const bool map  = m_services.draw_map && m_settings.plan_map_mode != mx::settings::k_plan_map_off;
  const int  mode = map ? m_settings.plan_map_mode : mx::settings::k_plan_map_off;
  if (mode == mx::settings::k_plan_map_full)
  {
    // 105: full screen: no toolbar; From / To / Alternate on one line; the rail folds (the
    // Mission-X window asks full_screen_cai()); Esc leaves it
    ui_ends_line_cai();
    ImGui::BeginChild("##plan_lower", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None, ImGuiWindowFlags_None);
    ui_big_map_cai();
    ImGui::EndChild();
    return;
  }
  ui_toolbar_cai(mode);
  if (m_save_open)
    ui_save_row_cai();
  if (locked_cai())
  {
    ui_status_strip_cai(ICON_FA_PLANE " In flight: changes here update your plan, not the running mission.", theme::k_warn_yellow,
                        theme::k_text_on_warn);
  }
  ui_ends_cai();
  if (m_services.plane_name && mode != mx::settings::k_plan_map_wide)   // 105: wide: the map gets the line
  {
    const std::string plane = m_services.plane_name();
    ImGui::TextColored(theme::k_text_dim, ICON_FA_PLANE " Plane in X-Plane: %s", plane.empty() ? "not known" : plane.c_str());
  }
  ImGui::Spacing();

  // 103 fix3: the rows above stay; only the part below scrolls
  ImGui::BeginChild("##plan_lower", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None,
                    mode == mx::settings::k_plan_map_beside ? (ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse) : ImGuiWindowFlags_None);
  if (mode == mx::settings::k_plan_map_wide)
    ui_big_map_cai();
  else if (mode == mx::settings::k_plan_map_beside)
  {
    const float avail = ImGui::GetContentRegionAvail().x;
    ImGui::BeginChild("##plan_left", ImVec2(std::floor(avail * (1.0f - k_map_share)), 0.0f), ImGuiChildFlags_None);
    ui_route_cai(ImGui::GetContentRegionAvail().x);
    ui_stages_cai();
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##plan_map", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ui_map_cai(true, true);
    ImGui::EndChild();
  }
  else
  {
    ui_route_cai(ImGui::GetContentRegionAvail().x);
    ui_stages_cai();
  }
  ImGui::EndChild();   // ##plan_lower
}

// 104 / 105: the wide and full screen map: the whole width, as tall as the space allows with the
// route's title row under it; the route and then the stages follow (scroll down to them)
// (105 fix2: the route first, then the stage tabs)
void flight_plan_page_cai::ui_big_map_cai()
{
  const float row_h = ImGui::GetFrameHeightWithSpacing() * 1.5f;
  const float map_h = std::max(ImGui::GetFontSize() * k_map_min_em, ImGui::GetContentRegionAvail().y - row_h);
  ImGui::BeginChild("##plan_map", ImVec2(0.0f, map_h), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
  ui_map_cai(true, true);   // 105: the smaller airport card in every mode of this page
  ImGui::EndChild();
  ImGui::Spacing();
  ui_route_cai(ImGui::GetContentRegionAvail().x);
  ui_stages_cai();
}

void flight_plan_page_cai::set_map_mode_cai(int mode)
{
  mode = std::clamp(mode, mx::settings::k_plan_map_off, mx::settings::k_plan_map_full);
  if (mode == mx::settings::k_plan_map_full && m_settings.plan_map_mode != mx::settings::k_plan_map_full)
    m_mode_before_full = m_settings.plan_map_mode;
  m_settings.plan_map_mode = mode;
}

bool flight_plan_page_cai::full_screen_cai() const
{
  return m_services.draw_map && m_settings.plan_map_mode == mx::settings::k_plan_map_full;
}

bool flight_plan_page_cai::leave_full_screen_cai()
{
  if (!full_screen_cai())
    return false;
  m_settings.plan_map_mode = m_mode_before_full == mx::settings::k_plan_map_full ? mx::settings::k_plan_map_beside : m_mode_before_full;
  return true;
}

// 105: the map modes: Off, Beside, Wide, Full (icons; the words in the tooltips)
void flight_plan_page_cai::ui_map_modes_cai(int mode)
{
  struct mode_button
  {
    int         mode;
    const char* label;
    const char* tip;
  };
  static constexpr mode_button k_modes[] = {
    { mx::settings::k_plan_map_off, ICON_FA_EYE_SLASH "##plan_map_off", "Map: off" },
    { mx::settings::k_plan_map_beside, ICON_FA_COLUMNS "##plan_map_beside", "Map: beside the plan" },
    { mx::settings::k_plan_map_wide, ICON_FA_ARROWS_ALT_H "##plan_map_wide", "Map: wide (the whole width; the stages under it)" },
    { mx::settings::k_plan_map_full, ICON_FA_EXPAND_ARROWS_ALT "##plan_map_full", "Map: full screen (the toolbar hides, the rail folds; Esc leaves it)" },
  };
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(ICON_FA_MAP);
  if (ImGui::IsItemHovered() && m_services.nav_source)
    ui_tooltip_cai(m_services.nav_source().c_str());
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x * 0.3f, ImGui::GetStyle().ItemSpacing.y));
  for (const auto& button : k_modes)
  {
    ImGui::SameLine();
    const bool chosen = mode == button.mode;
    if (chosen ? ui_color_button_cai(button.label, ImVec2(0, 0), theme::k_button) : ui_color_button_cai(button.label, ImVec2(0, 0), theme::k_button_off,
                                                                                                         m_services.draw_map != nullptr))
      set_map_mode_cai(button.mode);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
      ui_tooltip_cai(m_services.draw_map ? button.tip : "The map: not here");
  }
  ImGui::PopStyleVar();
}

// 105: full screen: From / To / Alternate on one fixed line (ICAO and runway; the name on hover)
void flight_plan_page_cai::ui_ends_line_cai()
{
  const bool airborne = m_services.airborne && m_services.airborne();
  if (locked_cai())
  {
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(theme::k_warn_text, "%s", ICON_FA_PLANE);
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("In flight: changes here update your plan, not the running mission.");
    ImGui::SameLine();
  }
  ui_end_compact_cai("From", "##plan_from", m_plan.from, m_from_text, locked_cai() && airborne);
  ImGui::SameLine(0.0f, ImGui::GetStyle().ItemSpacing.x * 3.0f);
  ui_end_compact_cai("To", "##plan_to", m_plan.to, m_to_text, false);
  ImGui::SameLine(0.0f, ImGui::GetStyle().ItemSpacing.x * 3.0f);
  ui_end_compact_cai("Alt", "##plan_alternate", m_plan.alternate, m_alternate_text, false);
  const char* label = ICON_FA_COMPRESS_ARROWS_ALT " Exit full screen##plan_full_exit";
  const float width = ImGui::CalcTextSize(label, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2.0f;
  ImGui::SameLine();
  if (ImGui::GetContentRegionAvail().x >= width)
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - width);
  if (ui_button_cai(label))
    leave_full_screen_cai();
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Back to the plan (Esc)");
}

void flight_plan_page_cai::ui_end_compact_cai(const char* label, const char* id, fp::plan_airport& end, std::string& text, bool runway_locked)
{
  ImGui::AlignTextToFramePadding();
  ImGui::TextColored(theme::k_text_dim, "%s", label);
  ImGui::SameLine();
  ui_icao_input_cai(id, end, text);
  if (ImGui::IsItemHovered() && !end.icao.empty())
  {
    const auto info = airport_cai(end.icao);
    ui_tooltip_cai(info ? info->name.c_str() : "No such airport");
  }
  ImGui::SameLine();
  ui_runway_combo_cai(fmt::format("{}_rwy", id).c_str(), end, runway_locked);
}

void flight_plan_page_cai::map_opened_cai()
{
  if (!m_services.map_fit)
    return;
  std::vector<std::pair<double, double>> points;
  const auto plane = m_services.plane_at ? m_services.plane_at() : std::nullopt;
  if (plane)
  {
    // the plane in the middle, about 50 nm around it
    points = { { plane->first - k_map_plane_span_deg, plane->second - k_map_plane_span_deg },
               { plane->first + k_map_plane_span_deg, plane->second + k_map_plane_span_deg } };
  }
  else
    for (const auto& p : m_route.points)
      points.emplace_back(p.lat, p.lon);
  if (!points.empty())
    m_services.map_fit(points);
}

void flight_plan_page_cai::ui_toolbar_cai(int mode)
{
  const bool  locked  = locked_cai();
  const char* why     = "Not while flying a mission";
  // what plan this is
  const std::string title = m_saved_name.empty() ? std::string(m_plan.source == fp::k_source_simbrief ? "SimBrief plan" : "Your plan") : m_saved_name;
  ui_chip_cai(fmt::format("{}{}", title, m_dirty && !m_saved_name.empty() ? " *" : "").c_str(), theme::k_panel_bg_dark);
  if (m_dirty && !m_saved_name.empty() && ImGui::IsItemHovered())
    ui_tooltip_cai("Changed since it was saved");
  ImGui::SameLine();

  if (ui_button_cai(m_new_armed ? ICON_FA_FILE " New: discard the changes?" : ICON_FA_FILE " New", ImVec2(0, 0), !locked))
  {
    if (m_dirty && !m_saved_name.empty() && !m_new_armed)
      m_new_armed = true;
    else
      new_plan_cai();
  }
  if (locked && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(why);
  ImGui::SameLine();
  ui_button_cai(ICON_FA_CLOUD_DOWNLOAD_ALT " SimBrief", ImVec2(0, 0), false);
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai("Your SimBrief plan: in a later build");
  ImGui::SameLine();
  if (ui_button_cai(ICON_FA_FOLDER_OPEN " Load", ImVec2(0, 0), !locked && m_services.plans_folder != nullptr))
    show_list_cai(true);
  if (locked && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(why);
  ImGui::SameLine();
  if (ui_button_cai(ICON_FA_SAVE " Save", ImVec2(0, 0), !locked && m_services.plans_folder != nullptr))
  {
    m_save_open    = !m_save_open;
    m_save_text    = !m_saved_name.empty() ? m_saved_name : (m_plan.has_ends_cai() ? m_plan.from.icao + "-" + m_plan.to.icao : std::string{});
    m_save_replace = false;
  }
  if (locked && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(why);
  ImGui::SameLine();
  // Export: a second click replaces a file that is there
  const bool        can_export        = m_plan.has_ends_cai() && m_services.fms_folder != nullptr;
  const std::string fms_name          = fp::fms_file_name_cai(m_plan, m_saved_name);
  bool              exists            = false;
  if (can_export)
  {
    std::error_code error;
    exists = std::filesystem::exists(m_services.fms_folder() / mx::util::from_utf8_cai(fms_name), error);
  }
  const bool armed = exists && now_cai() - m_export_armed_at < k_export_arm_sec;
  if (ui_button_cai(armed ? ICON_FA_FILE_EXPORT " Replace it?" : ICON_FA_FILE_EXPORT " X-Plane FMS", ImVec2(0, 0), can_export))
  {
    if (exists && !armed)
      m_export_armed_at = now_cai();
    else
    {
      export_fms_cai();
      m_export_armed_at = -100.0;
    }
  }
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(can_export ? fmt::format("Write the plan for X-Plane's own FMS: Output/FMS plans/{}{}", fms_name, exists ? " (it is there: click twice to replace it)" : "").c_str()
                              : "Set From and To first");
  ImGui::SameLine(0.0f, ImGui::GetStyle().ItemSpacing.x * 2.0f);
  ui_map_modes_cai(mode);
  ui_build_button_cai();
  if (m_services.nav_source && mode != mx::settings::k_plan_map_wide)   // 105: wide: in the map icon's tooltip
    ImGui::TextColored(theme::k_text_dim, "%s", m_services.nav_source().c_str());
}

void flight_plan_page_cai::ui_save_row_cai()
{
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Save as");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16.0f);
  const bool enter = ImGui::InputTextWithHint("##plan_save_name", "a name: KPDX-KSFO, Morning run", &m_save_text, ImGuiInputTextFlags_EnterReturnsTrue);
  if (ImGui::IsItemEdited())
    m_save_replace = false;
  const std::string name  = trim_cai(m_save_text);
  const bool        valid = fp::plan_file_name_ok_cai(name);
  std::error_code   error;
  const bool        taken = valid && name != m_saved_name && std::filesystem::exists(fp::plan_file_cai(m_services.plans_folder(), name), error);
  ImGui::SameLine();
  // 103 fix4: an ID of its own (the toolbar's Save has the same text)
  const char* label = taken && m_save_replace ? ICON_FA_SAVE " Replace it##plan_save_row" : ICON_FA_SAVE " Save##plan_save_row";
  if ((ui_button_cai(label, ImVec2(0, 0), valid) || (enter && valid)))
  {
    if (taken && !m_save_replace)
      m_save_replace = true;
    else
      save_as_cai(name);
  }
  ImGui::SameLine();
  if (ImGui::Button("Cancel##plan_save"))
    m_save_open = false;
  if (!name.empty() && !valid)
    ui_wrapped_text_cai("Letters, digits, spaces, \"-\", \"_\" and \".\" only (not \"current\").", &theme::k_error_text);
  else if (taken)
    ui_wrapped_text_cai(m_save_replace ? fmt::format("\"{}\" is there already: Replace it, or type another name.", name)
                                       : fmt::format("\"{}\" is there already.", name),
                        &theme::k_warn_text);
}

void flight_plan_page_cai::ui_ends_cai()
{
  const bool airborne = m_services.airborne && m_services.airborne();
  if (!ImGui::BeginTable("##plan_ends", 3, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_BordersInnerV))
    return;
  ImGui::TableNextColumn();
  ui_end_box_cai("From", "##plan_from", m_plan.from, m_from_text, locked_cai() && airborne);
  ImGui::TableNextColumn();
  ui_end_box_cai("To", "##plan_to", m_plan.to, m_to_text, false);
  ImGui::TableNextColumn();
  ui_end_box_cai("Alternate", "##plan_alternate", m_plan.alternate, m_alternate_text, false);
  ImGui::EndTable();
}

void flight_plan_page_cai::ui_end_box_cai(const char* label, const char* id, fp::plan_airport& end, std::string& text, bool runway_locked)
{
  ImGui::TextColored(theme::k_text_dim, "%s", label);
  ui_icao_input_cai(id, end, text);
  ImGui::SameLine();
  ui_runway_combo_cai(fmt::format("{}_rwy", id).c_str(), end, runway_locked);
  if (end.icao.empty())
    ImGui::TextColored(theme::k_hint_text, "%s", "Type an ICAO");
  else if (const auto info = airport_cai(end.icao))
    ui_text_ellipsis_cai(info->name, ImGui::GetContentRegionAvail().x, &theme::k_text_dim);
  else
    ImGui::TextColored(theme::k_error_text, "%s", "No such airport");
}

void flight_plan_page_cai::ui_icao_input_cai(const char* id, fp::plan_airport& end, std::string& text)
{
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5.0f);
  ImGui::InputTextWithHint(id, "ICAO", &text, ImGuiInputTextFlags_CharsUppercase | ImGuiInputTextFlags_CharsNoBlank);
  if (text.size() > static_cast<std::size_t>(k_icao_chars))
    text.resize(static_cast<std::size_t>(k_icao_chars));
  if (ImGui::IsItemDeactivated() && text != end.icao)
  {
    end.icao = text;
    end.runway.clear();
    changed_cai();
  }
}

void flight_plan_page_cai::ui_runway_combo_cai(const char* id, fp::plan_airport& end, bool locked)
{
  const float font = ImGui::GetFontSize();
  const auto  info = airport_cai(end.icao);
  const auto  wind = wind_runway_cai(end.icao);
  const std::string preview = runway_text_cai(end);
  ImGui::SetNextItemWidth(font * 7.5f);
  ImGui::BeginDisabled(locked || !info || info->runways.empty());
  if (ImGui::BeginCombo(id, preview.c_str()))
  {
    if (ImGui::Selectable(wind ? fmt::format("Auto (wind): {}", *wind).c_str() : "Auto (wind)", end.runway.empty()))
    {
      end.runway.clear();
      changed_cai();
    }
    if (info)
      for (const auto& runway : info->runways)
      {
        const std::string item = wind && *wind == runway ? runway + "   (wind)" : runway;
        if (ImGui::Selectable(item.c_str(), runway == end.runway))
        {
          end.runway = runway;
          changed_cai();
        }
      }
    ImGui::EndCombo();
  }
  ImGui::EndDisabled();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(locked ? "The departure runway: you are airborne"
                          : (wind ? fmt::format("Auto: the wind favours {}. Pick one to choose it yourself.", *wind).c_str()
                                  : "Auto: the METAR's wind picks the runway (none when calm or no METAR). Pick one to choose it yourself."));
}

void flight_plan_page_cai::ui_route_cai(float width)
{
  const bool locked = locked_cai();
  // the title, then "Make it for me"
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(ICON_FA_ROUTE " Route");
  ImGui::SameLine();
  ImGui::TextColored(theme::k_text_dim, "%s", "Make it for me:");
  ImGui::SameLine();
  if (ui_button_cai("Direct", ImVec2(0, 0), !locked))
  {
    if (m_plan.kind.empty() && !trim_cai(m_plan.route).empty())
      m_own_route = m_plan.route;
    m_plan.route = "";
    m_plan.kind  = fp::k_kind_direct;
    changed_cai();
  }
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(locked ? "Not while flying a mission" : "From and To, nothing between");
  for (const char* kind : { "VFR", "IFR" })
  {
    ImGui::SameLine();
    ui_button_cai(kind, ImVec2(0, 0), false);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
      ui_tooltip_cai(fmt::format("{} routes: in a later build", kind).c_str());
  }
  if (!m_own_route.empty() && !m_plan.kind.empty() && !locked)
  {
    ImGui::SameLine();
    if (ImGui::SmallButton("Back to your route"))
    {
      m_plan.route = m_own_route;
      m_plan.kind.clear();
      m_own_route.clear();
      changed_cai();
    }
  }

  // the tools: A- / A+ / One per line / Copy / Edit, on the right
  const float tools_w = ImGui::CalcTextSize("A- A+ " ICON_FA_LIST " " ICON_FA_COPY " " ICON_FA_PEN).x + ImGui::GetStyle().FramePadding.x * 10.0f
                        + ImGui::GetStyle().ItemSpacing.x * 4.0f;
  ImGui::SameLine();
  const float start_x = ImGui::GetCursorPosX();
  const float right_x = ImGui::GetCursorStartPos().x + width - tools_w;
  if (right_x < start_x)   // 103 fix3: no room after "Make it for me": a line of their own, on the right
    ImGui::NewLine();
  ImGui::SetCursorPosX(std::max(ImGui::GetCursorStartPos().x, right_x));
  if (ImGui::SmallButton("A-##plan_route") && m_settings.plan_route_size > mx::settings::k_plan_route_size_min)
    --m_settings.plan_route_size;
  ImGui::SameLine();
  if (ImGui::SmallButton("A+##plan_route") && m_settings.plan_route_size < mx::settings::k_plan_route_size_max)
    ++m_settings.plan_route_size;
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("The route's text size");
  ImGui::SameLine();
  if (ImGui::SmallButton(m_settings.plan_route_lines ? ICON_FA_LIST "##plan_lines_on" : ICON_FA_LIST "##plan_lines"))
    m_settings.plan_route_lines = !m_settings.plan_route_lines;
  if (ImGui::IsItemHovered())
    ui_tooltip_cai(m_settings.plan_route_lines ? "One line (now: one waypoint per line)" : "One waypoint per line (easy to read out to the FMS)");
  ImGui::SameLine();
  if (ImGui::SmallButton(ICON_FA_COPY "##plan_copy"))
  {
    if (copy_cai(m_plan.route))
      mx::util::status_board_instance_cai().info_cai("The route is copied");
    else
      mx::util::status_board_instance_cai().warn_cai("Cannot copy: " + copy_needs_cai());
  }
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Copy the route text");
  ImGui::SameLine();
  if (ImGui::SmallButton(ICON_FA_PEN "##plan_edit"))
  {
    m_route_editing = !m_route_editing;
    m_route_focus   = m_route_editing;
  }
  if (ImGui::IsItemHovered())
    ui_tooltip_cai(m_route_editing ? "Done" : "Edit the route (or click the route)");

  // the box: the words (click to edit), or the text being edited
  ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase + static_cast<float>(m_settings.plan_route_size));
  const float line   = ImGui::GetTextLineHeightWithSpacing();
  const float height = line * static_cast<float>(k_plan_route_lines) + ImGui::GetStyle().FramePadding.y * 2.0f;
  if (m_route_editing)
  {
    if (m_route_focus)
    {
      ImGui::SetKeyboardFocusHere();
      m_route_focus = false;
    }
    std::string text = m_plan.route;
    if (ImGui::InputTextMultiline("##plan_route", &text, ImVec2(width, height), ImGuiInputTextFlags_WordWrap | ImGuiInputTextFlags_CharsUppercase))
    {
      std::replace(text.begin(), text.end(), '\n', ' ');
      set_route_text_cai(text);
    }
    if (ImGui::IsItemDeactivated())
      m_route_editing = false;
  }
  else
    ui_route_words_cai(width);
  ImGui::PopFont();

  // the notes: words not found (red), remarks (grey); then the length
  if (!m_parsed_with_nav && m_services.nav_source)
    ImGui::TextColored(theme::k_text_dim, "%s", "Reading the navigation data: the fixes are checked when it is ready.");
  for (const auto& note : m_route.notes)
    ui_wrapped_text_cai(note.text, note.problem ? &theme::k_error_text : &theme::k_text_dim);
  if (m_plan.has_ends_cai() && m_route.points.size() >= 2)
    ImGui::TextColored(theme::k_text_dim, "%s · %.0f nm · %d waypoint%s", kind_label_cai(m_plan.kind), m_route.length_nm_cai(), m_route.enroute_count_cai(),
                       m_route.enroute_count_cai() == 1 ? "" : "s");
}

void flight_plan_page_cai::ui_route_words_cai(float width)
{
  const float line   = ImGui::GetTextLineHeightWithSpacing();
  const float pad    = ImGui::GetStyle().FramePadding.x;
  const float gap    = ImGui::GetFontSize() * k_word_gap_em;
  const float right  = width - pad * 2.0f;
  // the lines first (for the height): word index -> x, line
  struct placed
  {
    std::size_t word;
    float       x;
    int         line;
  };
  std::vector<placed> placed_words;
  float               x     = 0.0f;
  int                 lines = 0;
  for (std::size_t i = 0; i < m_route.words.size(); ++i)
  {
    const auto& word   = m_route.words[i].text;
    const float w      = ImGui::CalcTextSize(word.c_str()).x;
    const bool  joiner = word == fp::k_via_direct || fp::is_airway_word_cai(word);
    bool        wrap   = x > 0.0f && x + w > right;
    // one per line: a new line for each place, its airway / DCT first ("Q1 ETCHY")
    if (m_settings.plan_route_lines && x > 0.0f && i > 0)
    {
      const auto& before        = m_route.words[i - 1].text;
      const bool  before_joiner = before == fp::k_via_direct || fp::is_airway_word_cai(before);
      wrap                      = wrap || joiner || !before_joiner;
    }
    if (wrap)
    {
      ++lines;
      x = 0.0f;
    }
    placed_words.push_back({ i, x, lines });
    x += w + gap;
  }
  const float pad_y     = ImGui::GetStyle().WindowPadding.y * 2.0f;
  const float content_h = (static_cast<float>(lines) + 1.0f) * line + pad_y;
  const float max_h     = line * static_cast<float>(k_plan_route_lines) + pad_y;
  const float height    = std::max(line + pad_y, std::min(content_h, max_h));

  ImGui::PushStyleColor(ImGuiCol_ChildBg, theme::k_input_bg);
  ImGui::BeginChild("##plan_route_words", ImVec2(width, height), ImGuiChildFlags_Borders,
                    content_h <= max_h ? (ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse) : ImGuiWindowFlags_None);
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  ImDrawList*  draw   = ImGui::GetWindowDrawList();
  if (m_route.words.empty())
    ImGui::TextColored(theme::k_hint_text, "%s", m_plan.kind == fp::k_kind_direct ? "Direct: From to To. Click to type a route."
                                                                                   : "Click to type the route: fixes, navaids, airways, 45.532N/122.613W ...");
  // which words are problems, which one is the next point
  std::vector<bool> problem(m_route.words.size(), false);
  for (const auto& note : m_route.notes)
    if (note.problem && note.word >= 0 && static_cast<std::size_t>(note.word) < problem.size())
      problem[static_cast<std::size_t>(note.word)] = true;
  const int next_word = m_next_point && *m_next_point < m_route.points.size() ? m_route.points[*m_next_point].word : -1;
  for (const auto& item : placed_words)
  {
    const auto&  word   = m_route.words[item.word].text;
    const ImVec2 at(origin.x + item.x, origin.y + static_cast<float>(item.line) * line);
    const ImVec2 size   = ImGui::CalcTextSize(word.c_str());
    const bool   joiner = word == fp::k_via_direct || fp::is_airway_word_cai(word);
    ImU32        colour = ImGui::GetColorU32(joiner ? theme::k_text_dim : theme::k_text);
    if (static_cast<int>(item.word) == next_word)
    {
      draw->AddRectFilled(ImVec2(at.x - 2.0f, at.y - 1.0f), ImVec2(at.x + size.x + 2.0f, at.y + size.y + 1.0f), ImGui::GetColorU32(theme::k_chosen), 3.0f);
    }
    if (problem[item.word])
    {
      colour = ImGui::GetColorU32(theme::k_error_text);
      draw->AddLine(ImVec2(at.x, at.y + size.y), ImVec2(at.x + size.x, at.y + size.y), colour, 1.5f);
    }
    draw->AddText(at, colour, word.c_str());
  }
  if (!m_route.words.empty())
    ImGui::Dummy(ImVec2(right, (static_cast<float>(lines) + 1.0f) * line - ImGui::GetStyle().ItemSpacing.y * 2.0f));
  // a click anywhere in the box: edit
  if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
  {
    m_route_editing = true;
    m_route_focus   = true;
  }
  ImGui::EndChild();
  ImGui::PopStyleColor();
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Click to edit");
}

// 104: the three stages as tabs; a narrow column (the map beside it): a drop-down list
void flight_plan_page_cai::ui_stages_cai()
{
  ImGui::Spacing();
  const std::string labels[k_stage_count] = {
    fmt::format(ICON_FA_PLANE_DEPARTURE " Takeoff {}", m_plan.from.icao),
    fmt::format(ICON_FA_PLANE " Cruise {}", cruise_text_cai(m_plan.cruise_ft)),
    fmt::format(ICON_FA_PLANE_ARRIVAL " Descent {}", m_plan.to.icao),
  };
  const ImGuiStyle& style  = ImGui::GetStyle();
  float             tabs_w = 0.0f;
  for (const auto& label : labels)
    tabs_w += ImGui::CalcTextSize(label.c_str()).x + style.FramePadding.x * 2.0f + style.ItemInnerSpacing.x;
  const bool tabs = tabs_w <= ImGui::GetContentRegionAvail().x;
  const bool keep = tabs && !m_stage_tabs;   // from the list back to tabs: the same stage stays chosen
  m_stage_tabs    = tabs;
  if (tabs)
  {
    if (ImGui::BeginTabBar("##plan_stages", ImGuiTabBarFlags_NoTooltip))
    {
      for (int i = 0; i < k_stage_count; ++i)
      {
        const std::string id = fmt::format("{}###plan_stage_{}", labels[i], i);
        if (ImGui::BeginTabItem(id.c_str(), nullptr, keep && i == m_stage ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None))
        {
          if (!keep)
            m_stage = i;
          ImGui::EndTabItem();
        }
      }
      ImGui::EndTabBar();
    }
  }
  else
  {
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::BeginCombo("##plan_stage_list", labels[m_stage].c_str()))
    {
      for (int i = 0; i < k_stage_count; ++i)
        if (ImGui::Selectable(labels[i].c_str(), i == m_stage))
          m_stage = i;
      ImGui::EndCombo();
    }
  }
  if (m_stage == 0)
    ui_stage_takeoff_cai();
  else if (m_stage == 1)
    ui_stage_cruise_cai();
  else
    ui_stage_descent_cai();
}

void flight_plan_page_cai::ui_metar_cai(const std::string& icao)
{
  if (icao.empty() || !m_services.metar)
    return;
  const std::string metar = m_services.metar(icao);
  if (!metar.empty())
    ui_wrapped_text_cai(metar, &theme::k_text_dim);
}

void flight_plan_page_cai::ui_stage_takeoff_cai()
{
  const bool airborne = m_services.airborne && m_services.airborne();
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Runway");
  ImGui::SameLine();
  ui_runway_combo_cai("##plan_takeoff_rwy", m_plan.from, locked_cai() && airborne);
  ImGui::SameLine();
  ImGui::TextColored(theme::k_text_dim, "SID: %s", m_route.sid.empty() ? "none in the route"
                                                                        : (m_route.sid + (m_route.sid_transition.empty() ? "" : "." + m_route.sid_transition)).c_str());
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Departure (Z)");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5.0f);
  if (ImGui::InputTextWithHint("##plan_departure", "18:55", &m_plan.departure_z, ImGuiInputTextFlags_CharsUppercase))
    changed_cai();
  if (m_services.time_text)
  {
    ImGui::SameLine();
    ImGui::TextColored(theme::k_text_dim, "%s", m_services.time_text().c_str());
  }
  ui_metar_cai(m_plan.from.icao);
  ImGui::TextColored(theme::k_text_dim, "%s", "Notes");
  if (ImGui::InputTextMultiline("##plan_takeoff_notes", &m_plan.takeoff.notes, ImVec2(-1.0f, ImGui::GetTextLineHeight() * 3.5f)))
    changed_cai();
}

void flight_plan_page_cai::ui_stage_cruise_cai()
{
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Cruise");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6.0f);
  ImGui::InputTextWithHint("##plan_cruise", "FL370, 4500", &m_cruise_text, ImGuiInputTextFlags_CharsUppercase);
  if (ImGui::IsItemDeactivated())
  {
    const auto feet = cruise_from_text_cai(m_cruise_text);
    if (feet && *feet != m_plan.cruise_ft)
    {
      m_plan.cruise_ft = *feet;
      changed_cai();
    }
    m_cruise_text = cruise_text_cai(m_plan.cruise_ft);
  }
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Feet (4500) or a flight level (FL370)");
  if (m_route.points.size() >= 2)
  {
    ImGui::SameLine();
    ImGui::TextColored(theme::k_text_dim, "%.0f nm · %d waypoint%s", m_route.length_nm_cai(), m_route.enroute_count_cai(), m_route.enroute_count_cai() == 1 ? "" : "s");
  }
  ImGui::TextColored(theme::k_text_dim, "%s", "Notes");
  if (ImGui::InputTextMultiline("##plan_cruise_notes", &m_plan.cruise.notes, ImVec2(-1.0f, ImGui::GetTextLineHeight() * 3.5f)))
    changed_cai();
}

void flight_plan_page_cai::ui_stage_descent_cai()
{
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Runway");
  ImGui::SameLine();
  ui_runway_combo_cai("##plan_descent_rwy", m_plan.to, false);
  ImGui::SameLine();
  ImGui::TextColored(theme::k_text_dim, "STAR: %s", m_route.star.empty() ? "none in the route"
                                                                          : ((m_route.star_transition.empty() ? "" : m_route.star_transition + ".") + m_route.star).c_str());
  ui_metar_cai(m_plan.to.icao);
  ImGui::TextColored(theme::k_text_dim, "%s", "Notes");
  if (ImGui::InputTextMultiline("##plan_descent_notes", &m_plan.descent.notes, ImVec2(-1.0f, ImGui::GetTextLineHeight() * 3.5f)))
    changed_cai();
}

std::string flight_plan_page_cai::build_problem_cai()
{
  if (m_plan.from.icao.empty() || m_plan.to.icao.empty())
    return "Set From and To first";
  if (!airport_cai(m_plan.from.icao))
    return fmt::format("From: {} is not an airport we know", m_plan.from.icao);
  if (!airport_cai(m_plan.to.icao))
    return fmt::format("To: {} is not an airport we know", m_plan.to.icao);
  if (m_route.has_problems_cai())
    return "Fix the route: some words are not found";
  return {};
}

// 103 fix3: on the toolbar's right end, green like "Fly this mission"; on when From and To are set
void flight_plan_page_cai::ui_build_button_cai()
{
  const std::string why   = build_problem_cai();
  const bool        can   = why.empty() && !locked_cai();
  const char*       label = "Build a mission " ICON_FA_ARROW_RIGHT;
  const float       width = ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2.0f;
  ImGui::SameLine();
  if (ImGui::GetContentRegionAvail().x < width)
    ImGui::NewLine();
  else
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - width);
  if (ui_color_button_cai(label, ImVec2(0, 0), theme::k_saved, can))
    mx::util::status_board_instance_cai().info_cai("Building a mission from the flight plan comes in a later build.");
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(locked_cai() ? "Not while flying a mission" : (why.empty() ? "Make a mission from this plan" : why.c_str()));
}

void flight_plan_page_cai::ui_list_cai()
{
  if (ImGui::Button(ICON_FA_ARROW_LEFT " Back to the plan"))
    m_view = view::plan;
  ImGui::SameLine();
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.0f);
  ImGui::InputTextWithHint("##plan_list_filter", ICON_FA_SEARCH " Search", &m_list_filter);
  ImGui::SameLine();
  if (ImGui::Button(ICON_FA_SYNC_ALT "##plan_list_refresh"))
    m_list = fp::list_plans_cai(m_services.plans_folder());
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Read the folder again");
  ui_separator_help_cai("Saved flight plans", nullptr, true);
  if (m_list.empty())
  {
    ui_wrapped_text_cai(fmt::format("No saved flight plans yet. Save one on the plan page; they are kept in {}.",
                                    m_services.plans_folder ? mx::util::to_utf8_cai(m_services.plans_folder()) : std::string("the missions folder")),
                        &theme::k_text_dim);
    return;
  }
  const std::string filter = upper_cai(m_list_filter);
  std::string       remove_name;
  if (ImGui::BeginTable("##plan_list", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp))
  {
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 3.0f);
    ImGui::TableSetupColumn("Route", ImGuiTableColumnFlags_WidthStretch, 2.0f);
    ImGui::TableSetupColumn("Kind", ImGuiTableColumnFlags_WidthStretch, 1.4f);
    ImGui::TableSetupColumn("Saved", ImGuiTableColumnFlags_WidthStretch, 2.2f);
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("Load").x + ImGui::GetStyle().FramePadding.x * 3.0f);
    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 2.2f);
    ImGui::TableHeadersRow();
    for (const auto& item : m_list)
    {
      if (!filter.empty() && upper_cai(item.name + " " + item.from + " " + item.to).find(filter) == std::string::npos)
        continue;
      ImGui::PushID(item.name.c_str());
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::AlignTextToFramePadding();
      if (item.readable)
        ImGui::TextUnformatted(item.name.c_str());
      else
        ImGui::TextColored(theme::k_error_text, "%s (cannot be read)", item.name.c_str());
      ImGui::TableNextColumn();
      ImGui::Text("%s " ICON_FA_ARROW_RIGHT " %s", item.from.c_str(), item.to.c_str());
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(item.source == fp::k_source_simbrief ? "SimBrief" : kind_label_cai(item.kind));
      ImGui::TableNextColumn();
      ImGui::TextColored(theme::k_text_dim, "%s", date_text_cai(item.saved_unix).c_str());
      ImGui::TableNextColumn();
      if (ui_button_cai("Load", ImVec2(0, 0), item.readable))
        load_cai(item.name);
      ImGui::TableNextColumn();
      if (ui_delete_button_cai(item.name, m_delete_key, m_delete_at))
        remove_name = item.name;
      ImGui::PopID();
    }
    ImGui::EndTable();
  }
  if (!remove_name.empty())
  {
    std::string error;
    if (fp::delete_plan_cai(m_services.plans_folder(), remove_name, error))
    {
      mx::util::status_board_instance_cai().info_cai(fmt::format("Flight plan deleted: {}", remove_name));
      if (remove_name == m_saved_name)
      {
        m_saved_name.clear();
        m_dirty = true;
      }
    }
    else
      mx::util::status_board_instance_cai().warn_cai(fmt::format("Flight plan {}: {}", remove_name, error));
    m_list = fp::list_plans_cai(m_services.plans_folder());
  }
}

} // namespace mx::ui
