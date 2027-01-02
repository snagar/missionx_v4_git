// =====================================================================================
// src/ui/user/flight_plan_page.cpp
// Developer: Snagar.Dev
//
// Role: see flight_plan_page.hpp (build 103).
// =====================================================================================

#include "ui/user/flight_plan_page.hpp"

#include "core/nav/airways.hpp"

#include "ui/common/advanced_panel.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <chrono>
#include <ctime>
#include <sstream>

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

constexpr int    k_transition_ft      = 18000;   // FL from here when the airport has no transition altitude (build 117)
constexpr int    k_feet_per_level     = 100;
constexpr int    k_icao_chars         = 7;
constexpr float  k_beside_map_min_em  = 14.0f;   // 108 fix8: the map beside the plan is never lower than this (x the font size)
constexpr float  k_map_resize_part    = 0.2f;    // 108 fix8: the map's size changed by more than this: fit it again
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

flight_plan_page_cai::~flight_plan_page_cai()
{
  cancel_vfr_cai();
  cancel_ifr_cai();   // 116
  cancel_simbrief_cai();
}

// ---------------------------------------------------------------- SimBrief (107)

bool flight_plan_page_cai::start_simbrief_cai()
{
  if (m_sb_job.valid() || locked_cai() || !m_services.simbrief_fetch || !m_settings.simbrief_on
      || !fp::simbrief_pilot_id_ok_cai(m_settings.simbrief_pilot_id))
    return false;
  m_sb_armed = false;
  m_sb_stop  = std::make_shared<std::atomic<bool>>(false);
  LOG_INFO("flight plan: SimBrief: fetching the latest plan");   // never the Pilot ID
  m_sb_job = std::async(std::launch::async, [fetch = m_services.simbrief_fetch, pilot_id = m_settings.simbrief_pilot_id, stop = m_sb_stop]() {
    const auto answer = fetch(pilot_id, stop.get());
    if (stop->load())
      return fp::simbrief_result{ std::nullopt, "Cancelled" };
    // an error answer can still be SimBrief's JSON with its reason ("Unknown UserID")
    if (!answer.body.empty())
    {
      auto result = fp::read_simbrief_cai(answer.body);
      if (result.plan || answer.ok)
        return result;
    }
    return fp::simbrief_result{ std::nullopt, answer.error.empty() ? std::string("SimBrief did not answer.") : "SimBrief: " + answer.error };
  });
  return true;
}

void flight_plan_page_cai::cancel_simbrief_cai()
{
  if (!m_sb_job.valid())
    return;
  if (m_sb_stop)
    m_sb_stop->store(true);
  m_sb_job.wait();
  m_sb_job = {};
}

void flight_plan_page_cai::poll_simbrief_cai()
{
  if (!m_sb_job.valid() || m_sb_job.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
    return;
  auto result = m_sb_job.get();
  m_sb_job    = {};
  if (!result.plan)
  {
    LOG_INFO("flight plan: SimBrief: no plan ({})", result.error);
    mx::util::status_board_instance_cai().warn_cai(result.error);
    return;
  }
  // 108 fix1: SimBrief's METARs into the stages' notes (From: Takeoff; To and the alternate: Descent)
  {
    auto&       got = *result.plan;
    const auto& sb  = got.simbrief;
    if (sb.is_object())
    {
      fp::put_metar_in_notes_cai(got.takeoff.notes, sb.value(fp::k_sb_metar_from, std::string{}));
      fp::put_metar_in_notes_cai(got.descent.notes, sb.value(fp::k_sb_metar_to, std::string{}));
      fp::put_metar_in_notes_cai(got.descent.notes, sb.value(fp::k_sb_metar_alt, std::string{}));
      // 108 fix2: the Cruise notes: the top of climb and the cost index (as v3); an older such
      // block there is replaced, the rest stays
      if (const std::string cruise = fp::simbrief_cruise_notes_cai(sb); !cruise.empty())
      {
        std::string        kept;
        std::istringstream lines(got.cruise.notes);
        std::string        line;
        while (std::getline(lines, line))
          if (line.rfind("TOC: ", 0) != 0 && line.rfind("Cost index: ", 0) != 0)
            kept += line + "\n";
        while (!kept.empty() && (kept.back() == '\n' || kept.back() == ' '))
          kept.pop_back();
        got.cruise.notes = kept.empty() ? cruise : kept + "\n" + cruise;
      }
    }
  }
  set_plan_cai(*result.plan);
  m_fit_route = true;   // 108 fix2: the map shows the route
  m_saved_name.clear();
  m_vfr_options.clear();
  changed_cai();   // current.json follows; Save keeps it under a name
  LOG_INFO("flight plan: SimBrief plan {} -> {} (AIRAC {})", m_plan.from.icao, m_plan.to.icao, m_plan.airac);
  const std::string ours = m_services.airac ? m_services.airac() : std::string{};
  mx::util::status_board_instance_cai().info_cai(
      fmt::format("SimBrief plan: {} " ICON_FA_ARROW_RIGHT " {}{}", m_plan.from.icao, m_plan.to.icao,
                  !ours.empty() && !m_plan.airac.empty() && ours != m_plan.airac ? fmt::format(" (AIRAC {}; your navigation data: {})", m_plan.airac, ours) : ""));
}

// the toolbar's button: no Pilot ID yet -> the row to type it; a plan with changes -> asks first
void flight_plan_page_cai::ui_simbrief_button_cai(bool locked)
{
  if (m_sb_job.valid())
  {
    static constexpr const char* k_glass[] = { ICON_FA_HOURGLASS_START, ICON_FA_HOURGLASS_HALF, ICON_FA_HOURGLASS_END };
    const std::string label = fmt::format("{} SimBrief: Cancel##plan_sb", k_glass[static_cast<int>(ImGui::GetTime() * 3.0) % 3]);
    if (ui_button_cai(label.c_str()))
      cancel_simbrief_cai();
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("Fetching your latest SimBrief plan ...");
    return;
  }
  const bool  on    = m_settings.simbrief_on && m_services.simbrief_fetch != nullptr;
  const char* label = m_sb_armed ? ICON_FA_CLOUD_DOWNLOAD_ALT " SimBrief: replace your plan?##plan_sb" : ICON_FA_CLOUD_DOWNLOAD_ALT " SimBrief##plan_sb";
  if (ui_button_cai(label, ImVec2(0, 0), on && !locked))
    simbrief_clicked_cai();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(locked ? "Not while flying a mission"
                          : (!on ? "SimBrief is off (Settings, External sources)"
                                 : (fp::simbrief_pilot_id_ok_cai(m_settings.simbrief_pilot_id) ? "Your latest SimBrief flight plan" : "Your latest SimBrief flight plan: type your Pilot ID first")));
}

void flight_plan_page_cai::simbrief_clicked_cai()
{
  if (locked_cai() || !m_settings.simbrief_on || m_sb_job.valid())
    return;
  const bool content = m_plan.has_ends_cai() || !trim_cai(m_plan.route).empty();
  const bool ask     = content && (m_dirty || m_saved_name.empty());   // not saved under a name: ask first
  if (!fp::simbrief_pilot_id_ok_cai(m_settings.simbrief_pilot_id))
  {
    m_sb_row_open = !m_sb_row_open;
    m_sb_id_text  = m_settings.simbrief_pilot_id;
  }
  else if (ask && !m_sb_armed)
    m_sb_armed = true;
  else
    start_simbrief_cai();
}

void flight_plan_page_cai::ui_simbrief_row_cai()
{
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("SimBrief Pilot ID");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.0f);
  const bool enter = ImGui::InputTextWithHint("##plan_sb_id", "digits", &m_sb_id_text, ImGuiInputTextFlags_CharsDecimal | ImGuiInputTextFlags_EnterReturnsTrue);
  if (m_sb_id_text.size() > fp::k_simbrief_id_max_chars)
    m_sb_id_text.resize(fp::k_simbrief_id_max_chars);
  const bool valid = fp::simbrief_pilot_id_ok_cai(m_sb_id_text);
  ImGui::SameLine();
  if (ui_button_cai(ICON_FA_CLOUD_DOWNLOAD_ALT " Fetch##plan_sb_row", ImVec2(0, 0), valid) || (enter && valid))
  {
    m_settings.simbrief_pilot_id = m_sb_id_text;   // kept in the settings (never in the log)
    m_sb_row_open                = false;
    start_simbrief_cai();
  }
  ImGui::SameLine();
  if (ImGui::Button("Cancel##plan_sb_row"))
    m_sb_row_open = false;
  ui_wrapped_text_cai("Your Pilot ID is on simbrief.com, under Account Settings. It is kept in your settings, never in a plan or the log.",
                      &theme::k_text_dim);
}

// the Cruise stage: SimBrief's small set (read only)
void flight_plan_page_cai::ui_simbrief_facts_cai()
{
  const auto& sb = m_plan.simbrief;
  if (m_plan.source != fp::k_source_simbrief || !sb.is_object() || sb.empty())
    return;
  auto lmbda_text = [&sb](const char* key) { return sb.value(key, std::string{}); };
  const std::string units = lmbda_text(fp::k_sb_units) == "lbs" ? "lb" : "kg";
  struct fact
  {
    const char* label;
    std::string value;
  };
  // 108 fix2: kg and lb (the plan's unit first)
  auto lmbda_amount = [&](const char* key) {
    return lmbda_text(key).empty() ? std::string{} : fp::simbrief_weight_text_cai(lmbda_text(key), lmbda_text(fp::k_sb_units));
  };
  const std::string oat = lmbda_text(fp::k_sb_toc_oat);
  const fact facts[] = {
    { "Flight", lmbda_text(fp::k_sb_flight) },
    { "Aircraft", lmbda_text(fp::k_sb_aircraft) + (lmbda_text(fp::k_sb_registration).empty() ? "" : " (" + lmbda_text(fp::k_sb_registration) + ")") },
    { "Cost index", lmbda_text(fp::k_sb_cost_index) },
    { "Block fuel", lmbda_amount(fp::k_sb_block_fuel) },
    { "Trip fuel", lmbda_amount(fp::k_sb_trip_fuel) },
    { "Reserve", lmbda_amount(fp::k_sb_reserve_fuel) },
    { "Payload", lmbda_amount(fp::k_sb_payload) },
    { "Takeoff weight", lmbda_amount(fp::k_sb_takeoff_wt) },
    { "Top of climb", lmbda_text(fp::k_sb_toc_wind).empty() ? std::string{}
                                                           : fmt::format("wind {}, {} \xC2\xB0" "C, ISA {}{}", lmbda_text(fp::k_sb_toc_wind), oat,
                                                                         lmbda_text(fp::k_sb_toc_isa_dev).rfind('-', 0) == 0 ? "" : "+", lmbda_text(fp::k_sb_toc_isa_dev)) },
  };
  ImGui::Spacing();
  if (!ImGui::CollapsingHeader(ICON_FA_CLOUD_DOWNLOAD_ALT " SimBrief##plan_sb_facts_head", ImGuiTreeNodeFlags_DefaultOpen))
    return;
  if (ImGui::BeginTable("##plan_sb_facts", 2, ImGuiTableFlags_SizingFixedFit))
  {
    for (const auto& f : facts)
    {
      if (f.value.empty() || f.value == " ")
        continue;
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::TextColored(theme::k_text_dim, "%s", f.label);
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(f.value.c_str());
    }
    ImGui::EndTable();
  }
  for (const char* key : { fp::k_sb_metar_from, fp::k_sb_metar_to, fp::k_sb_metar_alt })
    if (!lmbda_text(key).empty())
      ui_wrapped_text_cai(lmbda_text(key), &theme::k_text_dim);
}

// ---------------------------------------------------------------- VFR (106)

bool flight_plan_page_cai::start_vfr_cai()
{
  if (m_vfr_job.valid() || locked_cai() || !m_services.vfr_finder)
    return false;
  auto find = m_services.vfr_finder();
  if (!find)
  {
    mx::util::status_board_instance_cai().info_cai("VFR: the airport database or the navigation data is not ready yet.");
    return false;
  }
  const auto from_info = airport_cai(m_plan.from.icao);
  const auto to_info   = airport_cai(m_plan.to.icao);
  if (!from_info || !to_info)
    return false;
  const fp::vfr_candidate from{ from_info->icao, fp::point_kind::airport, from_info->lat, from_info->lon, true, from_info->elev_ft };
  const fp::vfr_candidate to{ to_info->icao, fp::point_kind::airport, to_info->lat, to_info->lon, true, to_info->elev_ft };
  m_vfr_stop    = std::make_shared<std::atomic<bool>>(false);
  m_vfr_started = now_cai();
  m_vfr_for     = m_plan.from.icao + "-" + m_plan.to.icao;
  m_vfr_options.clear();
  LOG_INFO("flight plan: VFR search {} -> {}", from.ident, to.ident);
  // the worker gets copies (and the stop flag); nothing of the page
  m_vfr_job = std::async(std::launch::async, [find = std::move(find), from, to, stop = m_vfr_stop]() {
    std::vector<fp::vfr_option> options;
    const auto candidates = find(fp::vfr_search_boxes_cai(from.lat, from.lon, to.lat, to.lon), stop.get());
    for (const auto style : { fp::vfr_style::navaids, fp::vfr_style::airports })
    {
      if (stop->load())
        break;
      auto option = fp::make_vfr_route_cai(from, to, candidates, style, stop.get());
      // the same words as an option before it: one card is enough
      if (option && std::none_of(options.begin(), options.end(), [&option](const fp::vfr_option& o) { return o.route_text == option->route_text; }))
        options.push_back(std::move(*option));
    }
    return options;
  });
  return true;
}

void flight_plan_page_cai::cancel_vfr_cai()
{
  if (!m_vfr_job.valid())
    return;
  if (m_vfr_stop)
    m_vfr_stop->store(true);
  m_vfr_job.wait();
  m_vfr_job = {};
}

void flight_plan_page_cai::poll_vfr_cai()
{
  if (!m_vfr_job.valid())
    return;
  if (now_cai() - m_vfr_started > k_plan_search_limit_sec && m_vfr_stop)
    m_vfr_stop->store(true);   // the time is up: it ends with what it found
  if (m_vfr_job.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
    return;
  m_vfr_options = m_vfr_job.get();
  m_vfr_job     = {};
  LOG_INFO("flight plan: VFR search found {} option(s)", m_vfr_options.size());
  if (m_vfr_options.empty())
  {
    mx::util::status_board_instance_cai().info_cai("VFR: no navaids or airports along the way. Direct is the way to go here.");
    return;
  }
  if (m_vfr_for != m_plan.from.icao + "-" + m_plan.to.icao)
  {
    m_vfr_options.clear();   // From or To changed while it searched
    return;
  }
  choose_vfr_cai(0);   // the first one at once; the other card switches to its route
}

void flight_plan_page_cai::choose_vfr_cai(std::size_t index)
{
  if (index >= m_vfr_options.size())
    return;
  if (m_plan.kind.empty() && !trim_cai(m_plan.route).empty())
    m_own_route = m_plan.route;   // "Back to your route"
  m_vfr_chosen = index;
  m_plan.route = m_vfr_options[index].route_text;
  m_plan.kind  = fp::k_kind_vfr;
  if (m_plan.cruise_ft == 0)   // only an empty cruise altitude
  {
    m_plan.cruise_ft = suggested_cruise_ft_cai();
    m_cruise_text    = cruise_text_cai(m_plan.cruise_ft);
  }
  changed_cai();
  fill_runways_cai();   // 116 fix3
}

bool flight_plan_page_cai::vfr_cards_shown_cai() const
{
  return !m_vfr_options.empty() && m_plan.kind == fp::k_kind_vfr && m_vfr_for == m_plan.from.icao + "-" + m_plan.to.icao;
}

double flight_plan_page_cai::magnetic_course_cai()
{
  const auto from = airport_cai(m_plan.from.icao);
  const auto to   = airport_cai(m_plan.to.icao);
  if (!from || !to)
    return 0.0;
  const double course    = fp::initial_course_deg_cai(from->lat, from->lon, to->lat, to->lon);
  const auto   variation = m_services.magnetic_variation ? m_services.magnetic_variation(from->lat, from->lon) : std::nullopt;
  return std::fmod(course - variation.value_or(0.0) + 720.0, 360.0);
}

int flight_plan_page_cai::highest_field_ft_cai()
{
  int highest = 0;
  for (const auto& p : m_route.points)
    if (p.kind == fp::point_kind::airport)
      if (const auto info = airport_cai(p.ident))
        highest = std::max(highest, info->elev_ft);
  for (const auto* end : { &m_plan.from, &m_plan.to })
    if (const auto info = airport_cai(end->icao))
      highest = std::max(highest, info->elev_ft);
  return highest;
}

int flight_plan_page_cai::suggested_cruise_ft_cai()
{
  if (!m_plan.has_ends_cai())
    return 0;
  const bool helicopter = m_services.helicopter && m_services.helicopter();
  return fp::vfr_cruise_ft_cai(magnetic_course_cai(), highest_field_ft_cai(), helicopter);
}

// the option cards under the route box: the chosen one lit; a click switches the route
void flight_plan_page_cai::ui_vfr_cards_cai(float width)
{
  if (m_vfr_job.valid())
  {
    // the hourglass turns while it searches
    static constexpr const char* k_glass[] = { ICON_FA_HOURGLASS_START, ICON_FA_HOURGLASS_HALF, ICON_FA_HOURGLASS_END };
    const int frame = static_cast<int>(ImGui::GetTime() * 3.0) % 3;
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(theme::k_text_dim, "%s Looking for VFR routes ...", k_glass[frame]);
    ImGui::SameLine();
    if (ImGui::SmallButton("Cancel##plan_vfr_cancel"))
      cancel_vfr_cai();
    return;
  }
  if (!vfr_cards_shown_cai())
    return;
  const ImGuiStyle&        style = ImGui::GetStyle();
  std::vector<std::string> labels;
  float                    widest = 0.0f;
  for (std::size_t i = 0; i < m_vfr_options.size(); ++i)
  {
    const auto& o = m_vfr_options[i];
    labels.push_back(fmt::format("{}{}  \xC2\xB7  {:.0f} nm  \xC2\xB7  {} waypoint{}###plan_vfr_{}", i == m_vfr_chosen ? ICON_FA_CHECK " " : "", o.style,
                                 o.length_nm, o.points.size(), o.points.size() == 1 ? "" : "s", i));
    widest = std::max(widest, ImGui::CalcTextSize(labels.back().c_str(), nullptr, true).x + style.FramePadding.x * 2.0f);
  }
  // side by side when they fit, else one under the other (the whole width)
  const float count       = static_cast<float>(m_vfr_options.size());
  const float side        = std::floor((width - style.ItemSpacing.x * (count - 1.0f)) / count);
  const bool  side_by_side = widest <= side;
  const float card        = side_by_side ? side : width;
  for (std::size_t i = 0; i < m_vfr_options.size(); ++i)
  {
    const auto&        o     = m_vfr_options[i];
    const std::string& label = labels[i];
    if (i > 0 && side_by_side)
      ImGui::SameLine();
    const bool chosen = i == m_vfr_chosen;
    if (ui_color_button_cai(label.c_str(), ImVec2(card, 0.0f), chosen ? theme::k_button : theme::k_button_off) && !chosen)
      choose_vfr_cai(i);
    if (ImGui::IsItemHovered())
      ui_tooltip_cai(fmt::format("{}: {}", o.style, o.route_text).c_str());
  }
}

// ---------------------------------------------------------------- IFR (116)

// the level the search flies: the plan's cruise (kept within the level's airways: Low below FL180,
// High from FL180), or the one for the plane type when the plan has none
// 116 fix1: the plane type, the route's length, the band, the grid MORA, the semicircular rule
fp::ifr_cruise flight_plan_page_cai::ifr_cruise_for_cai(fp::ifr_level level)
{
  const auto from = airport_cai(m_plan.from.icao);
  const auto to   = airport_cai(m_plan.to.icao);
  fp::ifr_cruise_input input;
  input.plane           = m_services.ifr_plane ? m_services.ifr_plane() : fp::ifr_plane::piston;
  input.level           = level;
  input.distance_nm     = from && to ? fp::route_distance_nm_cai(from->lat, from->lon, to->lat, to->lon) : 0.0;
  input.magnetic_course = magnetic_course_cai();
  if (from && to && m_services.highest_mora)
    input.terrain_ft = m_services.highest_mora(from->lat, from->lon, to->lat, to->lon);
  return fp::ifr_cruise_cai(input);
}

// the level the search flies: the plan's cruise (kept within the chosen airways' band), or the one
// worked out for the plane type and the route when the plan has none
int flight_plan_page_cai::ifr_search_fl_cai(fp::ifr_level level)
{
  int feet = m_plan.cruise_ft > 0 ? m_plan.cruise_ft : ifr_cruise_for_cai(level).feet;
  feet     = level == fp::ifr_level::low ? std::min(feet, fp::k_ifr_low_top_ft) : std::max(feet, fp::k_ifr_high_floor_ft);
  return feet / 100;
}

bool flight_plan_page_cai::start_ifr_cai(fp::ifr_level level)
{
  if (m_ifr_job.valid() || locked_cai() || !m_services.ifr_finder)
    return false;
  const auto from_info = airport_cai(m_plan.from.icao);
  const auto to_info   = airport_cai(m_plan.to.icao);
  if (!from_info || !to_info)
    return false;
  fp::ifr_request request;
  request.from      = from_info->icao;
  request.from_lat  = from_info->lat;
  request.from_lon  = from_info->lon;
  request.to        = to_info->icao;
  request.to_lat    = to_info->lat;
  request.to_lon    = to_info->lon;
  request.level     = level;
  request.cruise_fl = ifr_search_fl_cai(level);
  // 116 fix1: the runways: the pilot's pick, else the wind's (Auto); never another one
  const auto runways = plan_with_runways_cai();
  auto       find    = m_services.ifr_finder(request, runways.from.runway, runways.to.runway);
  if (!find)
  {
    mx::util::status_board_instance_cai().info_cai("IFR: the navigation data is not ready yet.");
    return false;
  }
  m_ifr_stop    = std::make_shared<std::atomic<bool>>(false);
  m_ifr_started = now_cai();
  m_ifr_for     = m_plan.from.icao + "-" + m_plan.to.icao;
  m_ifr_level   = level;
  m_ifr_fl      = request.cruise_fl;
  m_ifr_options.clear();
  m_ifr_runway_note.clear();
  LOG_INFO("flight plan: {} search {} -> {} at {} (runways {} / {})", level == fp::ifr_level::low ? fp::k_ifr_style_low : fp::k_ifr_style_high, request.from,
           request.to, cruise_text_cai(request.cruise_fl * 100), runways.from.runway.empty() ? "any" : runways.from.runway,
           runways.to.runway.empty() ? "any" : runways.to.runway);
  m_ifr_job = std::async(std::launch::async, [find = std::move(find), stop = m_ifr_stop]() { return find(stop.get()); });
  return true;
}

void flight_plan_page_cai::cancel_ifr_cai()
{
  if (!m_ifr_job.valid())
    return;
  if (m_ifr_stop)
    m_ifr_stop->store(true);
  m_ifr_job.wait();
  m_ifr_job = {};
}

void flight_plan_page_cai::poll_ifr_cai()
{
  if (!m_ifr_job.valid())
    return;
  if (now_cai() - m_ifr_started > k_plan_search_limit_sec && m_ifr_stop)
    m_ifr_stop->store(true);   // the time is up: it ends with what it found
  if (m_ifr_job.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
    return;
  const auto result = m_ifr_job.get();
  m_ifr_job         = {};
  m_ifr_options     = result.options;
  LOG_INFO("flight plan: IFR search found {} option(s)", m_ifr_options.size());
  const std::string style = m_ifr_level == fp::ifr_level::low ? fp::k_ifr_style_low : fp::k_ifr_style_high;
  const auto        fl    = cruise_text_cai(m_ifr_fl * 100);
  auto&             board = mx::util::status_board_instance_cai();
  switch (result.outcome)
  {
    case fp::ifr_outcome::found: break;
    case fp::ifr_outcome::no_airways: board.info_cai("IFR: no airway data (earth_awy.dat) in the navigation data."); return;
    case fp::ifr_outcome::no_way_on:
      board.info_cai(fmt::format("{}: no airway at {} near {} (or its SIDs). Try {} or VFR.", style, fl, m_plan.from.icao,
                                 m_ifr_level == fp::ifr_level::low ? "High IFR" : "Low IFR"));
      return;
    case fp::ifr_outcome::no_way_off:
      board.info_cai(fmt::format("{}: no airway at {} near {} (or its STARs). Try {} or VFR.", style, fl, m_plan.to.icao,
                                 m_ifr_level == fp::ifr_level::low ? "High IFR" : "Low IFR"));
      return;
    case fp::ifr_outcome::no_route:
      board.info_cai(fmt::format("{}: no airway route between {} and {} at {}. VFR or Direct may do.", style, m_plan.from.icao, m_plan.to.icao, fl));
      return;
    case fp::ifr_outcome::stopped: board.info_cai(fmt::format("{}: stopped before a route was found.", style)); return;
    case fp::ifr_outcome::only_zigzag:   // 116 fix2
      board.info_cai(fmt::format("{}: the airways there only make a zig-zag (crossing, turning back). Try {}, VFR or Direct.", style,
                                 m_ifr_level == fp::ifr_level::low ? "High IFR" : "Low IFR"));
      return;
  }
  if (m_ifr_for != m_plan.from.icao + "-" + m_plan.to.icao)
  {
    m_ifr_options.clear();   // the airports changed while it searched
    return;
  }
  // 116 fix1: the pilot's runway is kept; say when it has no SID / STAR onto these airways
  const auto runways = plan_with_runways_cai();
  const auto& first  = m_ifr_options.front();
  std::string note;
  // 116 fix2: an airport with no SIDs / STARs at all says so (not "none for the runway")
  if (first.sid.empty())
  {
    if (!result.departure_has_sids)
      note = fmt::format("{} has no SIDs: radar vectors (ATC) to the airways.", m_plan.from.icao);
    else if (!runways.from.runway.empty())
      note = fmt::format("No SID from {} reaches the {} airways: radar vectors (ATC) to them.", runways.from.runway, m_ifr_level == fp::ifr_level::low ? "low" : "high");
  }
  if (first.star.empty())
  {
    std::string star_note;
    if (!result.arrival_has_stars)
      star_note = fmt::format("{} has no STARs: radar vectors (ATC) to the approach.", m_plan.to.icao);
    else if (!runways.to.runway.empty())
      star_note = fmt::format("No STAR for {} from these airways: radar vectors (ATC) to the approach.", runways.to.runway);
    note += (note.empty() || star_note.empty() ? "" : " ") + star_note;
  }
  m_ifr_runway_note = note;
  if (!note.empty())
    board.info_cai(fmt::format("{}: {}", style, note));
  choose_ifr_cai(0);
}

// 116 fix1: the route's SID / STAR does not serve the runway (the pilot's, else the wind's)
std::string flight_plan_page_cai::procedure_runway_hint_cai(bool departure)
{
  const auto& info   = departure ? m_sid_info : m_star_info;
  const auto  plan   = plan_with_runways_cai();
  const auto& runway = departure ? plan.from.runway : plan.to.runway;
  if (!info || runway.empty() || fp::procedure_serves_runway_cai(*info, runway))
    return {};
  return fmt::format(ICON_FA_EXCLAMATION_TRIANGLE " {} does not serve runway {}", info->name, runway);
}

// 116 fix1: an IFR plan's cruise: the semicircular rule, the route's length, the grid MORA
void flight_plan_page_cai::ui_ifr_cruise_hint_cai()
{
  if (m_plan.kind != fp::k_kind_ifr || !m_plan.has_ends_cai())
    return;
  const auto   level   = m_plan.cruise_ft > 0 && m_plan.cruise_ft < fp::k_ifr_high_floor_ft ? fp::ifr_level::low : fp::ifr_level::high;
  const auto   cruise  = ifr_cruise_for_cai(level);
  const double course  = magnetic_course_cai();
  const bool   east    = course < 180.0;
  std::vector<std::string> notes;
  if (m_plan.cruise_ft > 0 && !fp::ifr_direction_fits_cai(m_plan.cruise_ft, course))
    notes.push_back(fmt::format("Flying {} ({:03.0f}\xC2\xB0): IFR uses {} thousands, like {}", east ? "east" : "west", course, east ? "odd" : "even",
                                east ? "9000 or FL350" : "8000 or FL340"));
  if (m_plan.cruise_ft > cruise.length_top_ft && cruise.length_top_ft > 0)
    notes.push_back(fmt::format("Too high for this distance: the climb and descent need most of the route. Best: {} or lower", cruise_text_cai(cruise.length_top_ft)));
  if (cruise.terrain_ft > 0 && m_plan.cruise_ft > 0 && m_plan.cruise_ft < cruise.terrain_ft)
    notes.push_back(fmt::format("Lower than the safe height over the terrain on the way ({})", cruise_text_cai(cruise.terrain_ft)));
  if (!notes.empty())
  {
    std::string text = ICON_FA_EXCLAMATION_TRIANGLE " ";
    for (std::size_t each = 0; each < notes.size(); ++each)
      text += (each == 0 ? "" : ". ") + notes[each];
    ui_wrapped_text_cai(fmt::format("{}. Suggested: {}.", text, cruise_text_cai(cruise.feet)), &theme::k_warn_text);
  }
  else
  {
    ImGui::TextColored(theme::k_text_dim, "Suggested IFR: %s", cruise_text_cai(cruise.feet).c_str());
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("Worked out from: your plane type, the distance (time to climb and descend), the safe height over the terrain "
                     "(when the navigation data has it), and the IFR rule: flying east, odd thousands; flying west, even thousands.");
  }
}

void flight_plan_page_cai::choose_ifr_cai(std::size_t index)
{
  if (index >= m_ifr_options.size())
    return;
  if (m_plan.kind.empty() && !trim_cai(m_plan.route).empty())
    m_own_route = m_plan.route;   // "Back to your route"
  m_ifr_chosen = index;
  m_plan.route = m_ifr_options[index].route_text;
  m_plan.kind  = fp::k_kind_ifr;
  if (m_plan.cruise_ft == 0)   // only an empty cruise altitude: the level it searched at
  {
    m_plan.cruise_ft = m_ifr_fl * 100;
    m_cruise_text    = cruise_text_cai(m_plan.cruise_ft);
  }
  changed_cai();
  fill_runways_cai();   // 116 fix3
}

bool flight_plan_page_cai::ifr_cards_shown_cai() const
{
  return !m_ifr_options.empty() && m_plan.kind == fp::k_kind_ifr && m_ifr_for == m_plan.from.icao + "-" + m_plan.to.icao;
}

// "IFR" opens a small menu: Low IFR / High IFR (the low or the high airways)
void flight_plan_page_cai::ui_ifr_button_cai(bool locked)
{
  const bool helicopter = m_services.helicopter && m_services.helicopter();
  const bool ends       = airport_cai(m_plan.from.icao) && airport_cai(m_plan.to.icao);
  const bool can_ifr    = !locked && !helicopter && !m_ifr_job.valid() && m_services.ifr_finder && ends;
  if (ui_button_cai("IFR " ICON_FA_CARET_DOWN "##plan_ifr", ImVec2(0, 0), can_ifr))
    ImGui::OpenPopup("##plan_ifr_menu");
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(locked       ? "Not while flying a mission"
                   : helicopter ? "IFR routes for helicopters are not supported by this planner: VFR or Direct"
                   : !ends      ? "Set the departure and the arrival first"
                   : m_ifr_job.valid() ? "Searching ..."
                                       : "A route on the airways: Low IFR (low airways, below FL180) or High IFR (high airways)");
  if (ImGui::BeginPopup("##plan_ifr_menu"))
  {
    // 116 fix1: the plane type and the route's length pick the first (jets High; long turboprops High)
    const auto   plane = m_services.ifr_plane ? m_services.ifr_plane() : fp::ifr_plane::piston;
    const auto   from  = airport_cai(m_plan.from.icao);
    const auto   to    = airport_cai(m_plan.to.icao);
    const double nm    = from && to ? fp::route_distance_nm_cai(from->lat, from->lon, to->lat, to->lon) : 0.0;
    const auto   first = fp::ifr_first_level_cai(plane, nm);
    const fp::ifr_level order[2] = { first, first == fp::ifr_level::low ? fp::ifr_level::high : fp::ifr_level::low };
    for (const auto level : order)
    {
      const bool        low    = level == fp::ifr_level::low;
      const bool        short_ = !low && m_plan.cruise_ft == 0 && ifr_cruise_for_cai(level).short_for_high;
      const std::string label  = fmt::format("{}  \xC2\xB7  {}{}##plan_ifr_{}", low ? fp::k_ifr_style_low : fp::k_ifr_style_high,
                                             cruise_text_cai(ifr_search_fl_cai(level) * 100), short_ ? "  (short for High IFR)" : "", low ? "low" : "high");
      if (ImGui::Selectable(label.c_str()))
        start_ifr_cai(level);
      if (ImGui::IsItemHovered())
        ui_tooltip_cai(low ? "The low airways (V, T ...), below FL180" : "The high airways (J, Q ...), from FL180");
    }
    ImGui::EndPopup();
  }
}

// the option cards under the route box (as VFR's): the chosen one lit; a click switches the route
void flight_plan_page_cai::ui_ifr_cards_cai(float width)
{
  if (m_ifr_job.valid())
  {
    static constexpr const char* k_glass[] = { ICON_FA_HOURGLASS_START, ICON_FA_HOURGLASS_HALF, ICON_FA_HOURGLASS_END };
    const int frame = static_cast<int>(ImGui::GetTime() * 3.0) % 3;
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(theme::k_text_dim, "%s Looking for %s routes at %s ...", k_glass[frame],
                       m_ifr_level == fp::ifr_level::low ? fp::k_ifr_style_low : fp::k_ifr_style_high, cruise_text_cai(m_ifr_fl * 100).c_str());
    ImGui::SameLine();
    if (ImGui::SmallButton("Cancel##plan_ifr_cancel"))
      cancel_ifr_cai();
    return;
  }
  if (!ifr_cards_shown_cai())
    return;
  const ImGuiStyle&        style = ImGui::GetStyle();
  std::vector<std::string> labels;
  float                    widest = 0.0f;
  for (std::size_t i = 0; i < m_ifr_options.size(); ++i)
  {
    const auto& o = m_ifr_options[i];
    // 116 fix2: the way first ("Airways + direct", "Airways only"); a long one says so
    labels.push_back(fmt::format("{}{}  \xC2\xB7  {:.0f} nm{}  \xC2\xB7  {} airway{}###plan_ifr_{}", i == m_ifr_chosen ? ICON_FA_CHECK " " : "", o.way, o.length_nm,
                                 o.long_route ? " (long)" : "", o.airways, o.airways == 1 ? "" : "s", i));
    widest = std::max(widest, ImGui::CalcTextSize(labels.back().c_str(), nullptr, true).x + style.FramePadding.x * 2.0f);
  }
  const float count        = static_cast<float>(m_ifr_options.size());
  const float side         = std::floor((width - style.ItemSpacing.x * (count - 1.0f)) / count);
  const bool  side_by_side = widest <= side;
  const float card         = side_by_side ? side : width;
  for (std::size_t i = 0; i < m_ifr_options.size(); ++i)
  {
    if (i > 0 && side_by_side)
      ImGui::SameLine();
    const bool chosen = i == m_ifr_chosen;
    if (ui_color_button_cai(labels[i].c_str(), ImVec2(card, 0.0f), chosen ? theme::k_button : theme::k_button_off) && !chosen)
      choose_ifr_cai(i);
    if (ImGui::IsItemHovered())
      ui_tooltip_cai(fmt::format("{}, {} at {}: {}{}", m_ifr_options[i].way, m_ifr_options[i].style, cruise_text_cai(m_ifr_fl * 100), m_ifr_options[i].route_text,
                                 m_ifr_options[i].long_route ? "\nLong: no airway goes the straight way there." : "")
                       .c_str());
  }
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
  m_filled_from   = false;   // 116 fix3
  m_filled_to     = false;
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
  m_dirty       = true;
  m_changed_at  = now_cai();
  m_new_armed   = false;
  m_parse_after = -1.0;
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

// 114 fix2: the plane in X-Plane, and SimBrief's plane when the plan came from SimBrief (amber
// when the types differ: SimBrief's fuel, payload and speeds are for its plane)
void flight_plan_page_cai::ui_plane_line_cai()
{
  const std::string plane = m_services.plane_name();
  std::string       text  = fmt::format(ICON_FA_PLANE " Plane in X-Plane: {}", plane.empty() ? "not known" : plane);
  const auto        sb    = fp::simbrief_aircraft_cai(m_plan.simbrief);
  bool              differs = false;
  if (!sb.icao.empty() || !sb.text.empty())
  {
    text += " \xC2\xB7 SimBrief: " + sb.text;
    const std::string xplane_icao = fp::icao_in_plane_name_cai(plane);
    differs = !sb.icao.empty() && !xplane_icao.empty() && sb.icao != xplane_icao;
  }
  ui_text_ellipsis_cai(text, ImGui::GetContentRegionAvail().x, differs ? &theme::k_warn_text : &theme::k_text_dim);
  if (differs && ImGui::IsItemHovered())
    ui_tooltip_cai(fmt::format("SimBrief planned this flight for a {}; X-Plane has a {}. SimBrief's fuel, payload and speeds are for its plane.", sb.icao,
                               fp::icao_in_plane_name_cai(plane))
                     .c_str());
}

// 114 fix1: "Tel Aviv Ben Gurion (LLBG)", or the ICAO alone when the name is not known
std::string flight_plan_page_cai::airport_label_cai(const std::string& icao)
{
  const auto info = airport_cai(icao);
  return info && !info->name.empty() ? fmt::format("{} ({})", info->name, icao) : icao;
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
  finder.procedure         = m_services.finder.procedure;
  finder.procedures_named = m_services.finder.procedures_named;   // 108 fix4
  if (nav)
    finder.airway = m_services.finder.airway;   // build 115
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
  // 116 fix1: the route's SID / STAR with their runways (the Takeoff / Descent hints), once here
  m_sid_info.reset();
  m_star_info.reset();
  if (m_services.finder.procedure && nav)
  {
    if (!m_route.sid.empty() && m_route.sid_checked)
      m_sid_info = m_services.finder.procedure(m_plan.from.icao, m_route.sid, true);
    if (!m_route.star.empty() && m_route.star_checked)
      m_star_info = m_services.finder.procedure(m_plan.to.icao, m_route.star, false);
  }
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
  if (!info)
    return std::nullopt;
  const auto wind = wind_for_cai(icao).wind;   // 116 fix3: the mission's wind first
  if (!wind)
    return std::nullopt;
  return fp::wind_runway_cai(info->runways, *wind);
}

// 116 fix3: the wind the mission will have: its own weather set (Advanced settings) when there is
// one; else X-Plane's: the real weather's METAR (X-Plane's own data, for the current time), or the
// wind around the plane (manual weather). Online METARs are never used here.
flight_plan_page_cai::wind_source flight_plan_page_cai::wind_for_cai(const std::string& icao)
{
  wind_source result;
  const auto& options = advanced_cai();
  if (options.weather == mx::weather::weather_choice::predefined)
  {
    const unsigned sets  = options.weather_sets;
    int            count = 0;
    int            only  = -1;
    for (int each = 0; each < mx::weather::k_weather_set_count; ++each)
      if (sets == 0u || (sets & (1u << each)) != 0u)
      {
        ++count;
        only = each;
      }
    if (count == 1)
    {
      const auto& set = mx::weather::weather_sets_cai()[static_cast<std::size_t>(only)];
      result.wind     = fp::set_surface_wind_cai(set.values);
      result.source   = fmt::format("mission weather: {}", set.name);
    }
    else
      result.source = "mission weather: a set picked when the mission is built";
    return result;
  }
  if (const auto metar = metar_cai(icao); !metar.empty())   // 116 fix4: kept a while
  {
    result.wind   = fp::metar_wind_cai(metar);
    result.source = "X-Plane real weather";
    return result;
  }
  if (m_services.region_wind)
    if (const auto wind = m_services.region_wind(); wind && (wind->dir_deg != 0 || wind->speed_kt != 0))   // 116 fix4: 000/0 = not known
    {
      result.wind   = wind;
      result.source = "X-Plane's weather (around the plane)";
    }
  return result;
}

// 116 fix4: X-Plane's METAR for an airport, the last one kept k_metar_keep_sec (the call can come
// back empty for a moment, e.g. while X-Plane reloads its weather)
std::string flight_plan_page_cai::metar_cai(const std::string& icao)
{
  constexpr double k_metar_keep_sec = 300.0;
  if (icao.empty() || !m_services.metar)
    return {};
  std::string text = m_services.metar(icao);
  auto&       kept = m_metars[icao];
  if (!text.empty())
  {
    kept = { text, now_cai() };
    return text;
  }
  return now_cai() - kept.at <= k_metar_keep_sec ? kept.text : std::string{};
}

// build 117: an airport's procedures in short, kept; asked again every k_procs_again_sec while
// empty (they are read on a worker)
const std::vector<flight_plan_services::procedure_summary>& flight_plan_page_cai::procedures_of_cai(const std::string& icao)
{
  constexpr double k_procs_again_sec = 2.0;
  auto&            kept              = m_procedures[icao];
  if (kept.list.empty() && m_services.airport_procedures && now_cai() - kept.at >= k_procs_again_sec && !icao.empty())
  {
    kept.at   = now_cai();
    kept.list = m_services.airport_procedures(icao);
  }
  return kept.list;
}

// build 117: the transition altitude (departure: its SIDs') or level (arrival: its STARs' /
// approaches'), as the navigation data gives it
std::optional<int> flight_plan_page_cai::transition_of_cai(const std::string& icao, bool departure)
{
  std::optional<int> best;
  for (const auto& p : procedures_of_cai(icao))
  {
    const bool fits = departure ? p.kind == mx::nav::proc_kind::sid : p.kind != mx::nav::proc_kind::sid;
    if (fits && p.transition_ft && *p.transition_ft > 0)
      best = std::max(best.value_or(0), *p.transition_ft);
  }
  return best;
}

std::string flight_plan_page_cai::cruise_text_cai(int feet)
{
  if (feet <= 0)
    return {};
  const int transition = transition_of_cai(m_plan.from.icao, true).value_or(k_transition_ft);
  return feet >= transition ? fmt::format("FL{:03d}", feet / k_feet_per_level) : fmt::format("{}", feet);
}

// build 117: the route has no SID: one from the runway whose exit is the route's first fix
void flight_plan_page_cai::ui_sid_suggestion_cai()
{
  if (!m_route.sid.empty() || locked_cai())
    return;
  const auto found = std::find_if(m_route.points.begin(), m_route.points.end(), [](const fp::route_point& p) { return p.word >= 0; });
  if (found == m_route.points.end())
    return;
  const auto  runway = plan_with_runways_cai().from.runway;
  const auto& first  = *found;
  for (const auto& p : procedures_of_cai(m_plan.from.icao))
  {
    if (p.kind != mx::nav::proc_kind::sid || std::find(p.ends.begin(), p.ends.end(), first.ident) == p.ends.end())
      continue;
    if (!runway.empty() && !p.runways.empty() && std::find(p.runways.begin(), p.runways.end(), runway) == p.runways.end())
      continue;
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(theme::k_text_dim, "Suggested SID: %s (it ends at %s)", p.ident.c_str(), first.ident.c_str());
    ImGui::SameLine();
    if (ui_button_cai("Add##plan_add_sid"))
    {
      // "VECTORS FIX ..." -> "SID FIX ...": the SID takes the vectors' place
      std::string route = trim_cai(m_plan.route);
      if (route.rfind(fp::k_word_vectors, 0) == 0)
        route = trim_cai(route.substr(std::string(fp::k_word_vectors).size()));
      m_plan.route = p.ident + " " + route;
      changed_cai();
    }
    return;
  }
}

// build 117: no STAR: one for the runway whose entry is the route's last fix
void flight_plan_page_cai::ui_star_suggestion_cai()
{
  if (!m_route.star.empty() || locked_cai())
    return;
  const auto found = std::find_if(m_route.points.rbegin(), m_route.points.rend(), [](const fp::route_point& p) { return p.word >= 0; });
  if (found == m_route.points.rend())
    return;
  const auto  runway = plan_with_runways_cai().to.runway;
  const auto& last   = *found;
  for (const auto& p : procedures_of_cai(m_plan.to.icao))
  {
    if (p.kind != mx::nav::proc_kind::star || std::find(p.ends.begin(), p.ends.end(), last.ident) == p.ends.end())
      continue;
    if (!runway.empty() && !p.runways.empty() && std::find(p.runways.begin(), p.runways.end(), runway) == p.runways.end())
      continue;
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(theme::k_text_dim, "Suggested STAR: %s (it starts at %s)", p.ident.c_str(), last.ident.c_str());
    ImGui::SameLine();
    if (ui_button_cai("Add##plan_add_star"))
    {
      std::string route = trim_cai(m_plan.route);
      for (const std::string& tail : { std::string(" ") + fp::k_word_vectors, std::string(" ") + fp::k_via_direct })
        if (route.size() > tail.size() && route.compare(route.size() - tail.size(), tail.size(), tail) == 0)
          route = trim_cai(route.substr(0, route.size() - tail.size()));
      m_plan.route = route + " " + p.ident;
      changed_cai();
    }
    return;
  }
}

// build 117: the arrival runway's approaches, the best kinds first (a hint: ATC gives the approach)
void flight_plan_page_cai::ui_approach_hint_cai()
{
  const auto runway = plan_with_runways_cai().to.runway;
  std::vector<const flight_plan_services::procedure_summary*> list;
  for (const auto& p : procedures_of_cai(m_plan.to.icao))
    if (p.kind == mx::nav::proc_kind::approach && (runway.empty() || p.runways.empty() || std::find(p.runways.begin(), p.runways.end(), runway) != p.runways.end()))
      list.push_back(&p);
  if (list.empty())
    return;
  std::stable_sort(list.begin(), list.end(), [](const auto* l, const auto* r) { return mx::nav::approach_rank_cai(l->ident) < mx::nav::approach_rank_cai(r->ident); });
  constexpr std::size_t k_most_shown = 3;
  std::string text = runway.empty() ? std::string("Approaches: ") : fmt::format("Approaches for {}: ", runway);
  for (std::size_t each = 0; each < list.size() && each < k_most_shown; ++each)
    text += fmt::format("{}{} ({})", each == 0 ? "" : " \xC2\xB7 ", mx::nav::approach_type_text_cai(list[each]->ident), list[each]->ident);
  if (list.size() > k_most_shown)
    text += fmt::format(" \xC2\xB7 {} more", list.size() - k_most_shown);
  ui_text_ellipsis_cai(text, ImGui::GetContentRegionAvail().x, &theme::k_text_dim);
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("A hint: ATC gives the approach. The route (and the FMS file) does not include it.");
  // the route ends at an approach's first fix
  const auto found = std::find_if(m_route.points.rbegin(), m_route.points.rend(), [](const fp::route_point& p) { return p.word >= 0; });
  if (m_route.star.empty() && found != m_route.points.rend())
  {
    const auto& last = found->ident;
    for (const auto* p : list)
      if (std::find(p->ends.begin(), p->ends.end(), last) != p->ends.end())
      {
        ui_text_ellipsis_cai(fmt::format("The route ends at {}: the {} approach ({}) starts there", last, mx::nav::approach_type_text_cai(p->ident), p->ident),
                             ImGui::GetContentRegionAvail().x, &theme::k_text_dim);
        break;
      }
  }
}

// 116 fix4: the plane's airport (the database), once every k_here_every_sec; an empty Departure is
// filled from it once (a new plan, the page opened) when the plane is on the ground there
void flight_plan_page_cai::update_here_cai()
{
  constexpr double k_here_every_sec = 2.0;
  if (!m_services.airport_here || now_cai() - m_here_at < k_here_every_sec)
    return;
  m_here_at = now_cai();
  m_here    = m_services.airport_here();
  if (m_departure_armed && m_here && m_here->on_ground && m_plan.from.icao.empty() && !locked_cai() && airport_cai(m_here->icao))
  {
    m_departure_armed = false;
    m_plan.from.icao  = m_here->icao;
    m_from_text       = m_here->icao;
    mx::util::status_board_instance_cai().info_cai(fmt::format("Departure: {} (where the plane is)", m_here->icao));
    changed_cai();
  }
}

// 116 fix4: a small button: this box's airport = the plane's airport
void flight_plan_page_cai::ui_here_button_cai(const char* id, fp::plan_airport& end, std::string& text, bool locked)
{
  const bool can = !locked && m_here.has_value();
  if (ui_button_cai(fmt::format(ICON_FA_MAP_MARKER_ALT "##{}_here", id).c_str(), ImVec2(0, 0), can) && m_here)
  {
    end.icao = m_here->icao;
    end.runway.clear();
    text = m_here->icao;
    if (&end == &m_plan.from)
      m_departure_armed = false;
    changed_cai();
  }
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(locked ? "Not while flying a mission"
                   : m_here ? fmt::format("Use {} (the plane is there)", m_here->icao).c_str()
                            : "The plane is not at an airport");
}

// 116 fix3: "838 nm": the arrival from the departure; the alternate from the arrival (its leg)
std::string flight_plan_page_cai::end_distance_text_cai(const fp::plan_airport& end)
{
  const fp::plan_airport* from = &end == &m_plan.to ? &m_plan.from : (&end == &m_plan.alternate ? &m_plan.to : nullptr);
  if (from == nullptr)
    return {};
  const auto a = airport_cai(from->icao);
  const auto b = airport_cai(end.icao);
  if (!a || !b)
    return {};
  return fmt::format("{:.0f} nm", fp::route_distance_nm_cai(a->lat, a->lon, b->lat, b->lon));
}

// 116 fix3: each Auto runway (or one the plan chose before) gets a real one for the route
void flight_plan_page_cai::fill_runways_cai()
{
  if (m_route.points.size() < 2)
    return;
  const auto variation_at = [this](double lat, double lon) {
    return m_services.magnetic_variation ? m_services.magnetic_variation(lat, lon).value_or(0.0) : 0.0;
  };
  auto lmbda_strip_rw = [](const std::vector<std::string>& runways) {
    std::vector<std::string> out;
    for (const auto& r : runways)
      out.push_back(r.rfind("RW", 0) == 0 ? r.substr(2) : r);
    return out;
  };
  std::vector<std::string> said;
  bool                     changed = false;
  auto lmbda_fill = [&](fp::plan_airport& end, bool& filled, bool departure) {
    if (!end.runway.empty() && !filled)
      return;   // the pilot's pick stays
    const auto info = airport_cai(end.icao);
    if (!info || info->runways.empty())
      return;
    // the course: from the departure to the first point, or from the last point to the arrival
    const auto& a = departure ? m_route.points.front() : m_route.points[m_route.points.size() - 2];
    const auto& b = departure ? m_route.points[1] : m_route.points.back();
    const double course = std::fmod(fp::initial_course_deg_cai(a.lat, a.lon, b.lat, b.lon) - variation_at(info->lat, info->lon) + 720.0, 360.0);
    const auto&  proc   = departure ? m_sid_info : m_star_info;
    auto         allowed = proc ? lmbda_strip_rw(proc->runways) : std::vector<std::string>{};
    std::string  proc_name = proc ? proc->name : std::string{};
    // build 117: an IFR route that ends at an approach's first fix: that approach's runway
    if (!departure && !proc && m_ifr_chosen < m_ifr_options.size() && m_ifr_options[m_ifr_chosen].route_text == m_plan.route &&
        !m_ifr_options[m_ifr_chosen].approach.empty())
      for (const auto& p : procedures_of_cai(end.icao))
        if (p.kind == mx::nav::proc_kind::approach && p.ident == m_ifr_options[m_ifr_chosen].approach)
        {
          allowed   = p.runways;
          proc_name = "its " + mx::nav::approach_type_text_cai(p.ident) + " approach";
        }
    const auto   wind    = wind_for_cai(end.icao);
    const auto   pick    = fp::pick_runway_cai(info->runways, allowed, wind.wind, course);
    // 116 fix4: the sim's date and the METAR's time (day and hour Zulu): does X-Plane give the
    // METAR of the sim's date?
    const std::string metar      = metar_cai(end.icao);
    const std::string metar_time = metar.size() > 12 ? metar.substr(metar.find(' ') + 1, 7) : std::string("none");
    const auto        sim_day    = m_services.sim_day ? m_services.sim_day() : std::nullopt;
    LOG_INFO("flight plan: weather check: {}: wind {} ({}); runway {}{}; sim day {}, X-Plane METAR {}", end.icao,
             wind.wind ? fmt::format("{:03}/{}", wind.wind->dir_deg, wind.wind->speed_kt) : std::string("none"),
             wind.source.empty() ? "no source" : wind.source, pick.empty() ? "none" : pick, proc_name.empty() ? "" : " (" + proc_name + ")",
             sim_day ? std::to_string(*sim_day) : std::string("?"), metar_time);
    if (pick.empty() || pick == end.runway)
      return;
    end.runway = pick;
    filled     = true;
    changed    = true;
    std::string why = !proc_name.empty() && !allowed.empty() ? proc_name
                      : (wind.wind && wind.wind->speed_kt >= fp::k_wind_min_kt ? "the wind, " + wind.source
                                                                               : std::string(departure ? "most aligned with the departure" : "most aligned with the arrival"));
    said.push_back(fmt::format("{} {} ({})", end.icao, pick, why));
  };
  lmbda_fill(m_plan.from, m_filled_from, true);
  lmbda_fill(m_plan.to, m_filled_to, false);
  if (!changed)
    return;
  std::string text = "Runways: ";
  for (std::size_t each = 0; each < said.size(); ++each)
    text += (each == 0 ? "" : ", ") + said[each];
  mx::util::status_board_instance_cai().info_cai(text);
  changed_cai();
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
  m_departure_armed = true;   // 116 fix4: a new plan starts where the plane is
  m_here_at         = -100.0;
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
  m_fit_route = true;   // 108 fix2: the map shows the loaded route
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
    mx::util::status_board_instance_cai().warn_cai("The departure cannot change: you are airborne");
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
  update_here_cai();   // 116 fix4
  if (m_parse_after >= 0.0 && now_cai() >= m_parse_after)
    changed_cai();       // 108 fix1: typing paused
  poll_vfr_cai();        // 106
  poll_ifr_cai();        // 116
  poll_simbrief_cai();   // 107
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
    return "No departure and arrival yet";
  const int count = m_route.enroute_count_cai();
  return fmt::format("{} " ICON_FA_ARROW_RIGHT " {} \xC2\xB7 {} waypoint{}", m_plan.from.icao, m_plan.to.icao, count, count == 1 ? "" : "s");
}

std::vector<plan_map_point> flight_plan_page_cai::map_line_cai() const
{
  std::vector<plan_map_point> line;
  for (std::size_t i = 0; i < m_route.points.size(); ++i)
  {
    const auto& p = m_route.points[i];
    line.push_back({ p.lat, p.lon, p.kind == fp::point_kind::map_point ? std::string{} : p.ident, m_next_point && *m_next_point == i, 0 });
  }
  // 106: the other VFR options: faint lines From - their points - To
  if (vfr_cards_shown_cai() && m_route.points.size() >= 2)
  {
    int number = 1;
    for (std::size_t i = 0; i < m_vfr_options.size(); ++i)
    {
      if (i == m_vfr_chosen)
        continue;
      const auto& first = m_route.points.front();
      const auto& last  = m_route.points.back();
      line.push_back({ first.lat, first.lon, {}, false, number });
      for (const auto& p : m_vfr_options[i].points)
        line.push_back({ p.lat, p.lon, {}, false, number });
      line.push_back({ last.lat, last.lon, {}, false, number });
      ++number;
    }
  }
  return line;
}

// the map (fills the space it is given); fit_when_opened: on the plane when it comes on screen
void flight_plan_page_cai::ui_map_cai(bool compact, bool fit_when_opened)
{
  if (!m_services.draw_map)
    return;
  const bool   opened = m_map_frame < ImGui::GetFrameCount() - 1;   // 103 fix3: not on screen the frame before
  m_map_frame         = ImGui::GetFrameCount();
  // 108 fix8: the window changed size (its toggle): the map fits again, so a smaller map
  // starts zoomed out enough to show the same place
  const ImVec2 size    = ImGui::GetContentRegionAvail();
  const bool   resized = !opened && m_map_w > 0.0f && m_map_h > 0.0f &&
                       (std::abs(size.x - m_map_w) > m_map_w * k_map_resize_part || std::abs(size.y - m_map_h) > m_map_h * k_map_resize_part);
  if (opened || resized)
  {
    m_map_w = size.x;
    m_map_h = size.y;
  }
  if (m_services.map_airways)   // 116 fix5: the route's airways; the IFR level while its options are shown
  {
    std::set<std::string> airways;
    for (const auto& p : m_route.points)
      if (!p.via.empty() && p.via != fp::k_via_direct && p.via != fp::k_via_departure && p.via != fp::k_via_arrival && p.via != m_route.sid &&
          p.via != m_route.star)
        airways.insert(p.via);
    const int level = ifr_cards_shown_cai() ? (m_ifr_level == fp::ifr_level::low ? mx::nav::k_airway_level_low : mx::nav::k_airway_level_high) : 0;
    m_services.map_airways(airways, level);
  }
  m_services.draw_map(map_line_cai(), compact);
  if (m_fit_route && m_route.points.size() >= 2 && m_services.map_fit)
  {
    // 108 fix2: a plan fetched or loaded: the map shows its route (the words not found are
    // left out of the line; the notes name them)
    std::vector<std::pair<double, double>> points;
    for (const auto& p : m_route.points)
      points.emplace_back(p.lat, p.lon);
    m_services.map_fit(points);
    m_fit_route = false;
  }
  else if ((opened || resized) && fit_when_opened)   // after the draw: the map knows its size now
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
  ui_advanced_cai();   // 114 fix1: the popup opens from the Build row or the Takeoff tab's clock
  if (m_save_open)
    ui_save_row_cai();
  if (m_sb_row_open)
    ui_simbrief_row_cai();   // 107
  if (m_build_open)
  {
    if (locked_cai() || !build_problem_cai().empty())
      m_build_open = false;   // a mission started, or From / To were cleared
    else
      ui_build_row_cai();     // 108
  }
  if (locked_cai())
  {
    ui_status_strip_cai(ICON_FA_PLANE " In flight: changes here update your plan, not the running mission.", theme::k_warn_yellow,
                        theme::k_text_on_warn);
  }
  ui_ends_cai();
  if (m_services.plane_name && mode != mx::settings::k_plan_map_wide)   // 105: wide: the map gets the line
    ui_plane_line_cai();
  ImGui::Spacing();

  // 103 fix3: the rows above stay; only the part below scrolls
  // 108 fix8: beside: a short window keeps the map at k_beside_map_min_em; the page scrolls instead
  const float lower_h  = ImGui::GetContentRegionAvail().y;
  const float beside_h = std::max(lower_h, ImGui::GetFontSize() * k_beside_map_min_em);
  const bool  scrolls  = mode == mx::settings::k_plan_map_beside && beside_h > lower_h + 1.0f;
  ImGui::BeginChild("##plan_lower", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None,
                    mode == mx::settings::k_plan_map_beside && !scrolls ? (ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse) : ImGuiWindowFlags_None);
  if (mode == mx::settings::k_plan_map_wide)
    ui_big_map_cai();
  else if (mode == mx::settings::k_plan_map_beside)
  {
    const float avail = ImGui::GetContentRegionAvail().x;
    const float part_h = scrolls ? beside_h : 0.0f;
    ImGui::BeginChild("##plan_left", ImVec2(std::floor(avail * (1.0f - k_map_share)), part_h), ImGuiChildFlags_None);
    ui_route_cai(ImGui::GetContentRegionAvail().x);
    ui_stages_cai();
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##plan_map", ImVec2(0.0f, part_h), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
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
// 114 fix2: toggles: a click on the mode that is on hides the map (no "off" button); in full
// screen (no toolbar there) Esc or its own button leaves it
void flight_plan_page_cai::ui_map_modes_cai(int mode)
{
  struct mode_button
  {
    int         mode;
    const char* label;
    const char* tip;
  };
  static constexpr mode_button k_modes[] = {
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
      set_map_mode_cai(chosen ? mx::settings::k_plan_map_off : button.mode);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
      ui_tooltip_cai(!m_services.draw_map ? "The map: not here" : chosen ? "Hide the map (click a mode to show it again)" : button.tip);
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
  // 108 fix11: each end in a small box in the theme's card colours; a box that does not fit goes
  // to the next line; Exit full screen is its icon only when the line is short
  // 114 fix3: the widths are worked out this frame (the last frame's could be stale)
  const float gap = ImGui::GetStyle().ItemSpacing.x;
  ui_end_compact_cai("Departure", "##plan_from", m_plan.from, m_from_text, locked_cai() && airborne, 0);
  ImGui::SameLine(0.0f, gap);
  m_ends_wrapped = false;
  if (ImGui::GetContentRegionAvail().x < end_box_width_cai("Arrival"))
  {
    ImGui::NewLine();
    m_ends_wrapped = true;
  }
  ui_end_compact_cai("Arrival", "##plan_to", m_plan.to, m_to_text, false, 1);
  ImGui::SameLine(0.0f, gap);
  if (ImGui::GetContentRegionAvail().x < end_box_width_cai("Alt"))
  {
    ImGui::NewLine();
    m_ends_wrapped = true;
  }
  ui_end_compact_cai("Alt", "##plan_alternate", m_plan.alternate, m_alternate_text, false, 2);
  const char* full_label = ICON_FA_COMPRESS_ARROWS_ALT " Exit full screen##plan_full_exit";
  const float full_w     = ImGui::CalcTextSize(full_label, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2.0f;
  ImGui::SameLine(0.0f, gap);
  const bool  roomy = ImGui::GetContentRegionAvail().x >= full_w;
  const char* label = roomy ? full_label : ICON_FA_COMPRESS_ARROWS_ALT "##plan_full_exit";
  const float width = roomy ? full_w : ImGui::CalcTextSize(ICON_FA_COMPRESS_ARROWS_ALT).x + ImGui::GetStyle().FramePadding.x * 2.0f;
  if (ImGui::GetContentRegionAvail().x >= width)
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - width);
  else
    ImGui::NewLine();
  if (ui_button_cai(label))
    leave_full_screen_cai();
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Exit full screen: back to the plan (Esc)");
}

void flight_plan_page_cai::ui_end_compact_cai(const char* label, const char* id, fp::plan_airport& end, std::string& text, bool runway_locked, int box)
{
  const float font = ImGui::GetFontSize();
  ImGui::PushStyleColor(ImGuiCol_ChildBg, theme::palette_cai().end_card_bg);
  ImGui::PushStyleColor(ImGuiCol_Border, theme::palette_cai().end_card_line);
  ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, font * 0.4f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(font * k_end_box_pad_em, font * 0.2f));
  ImGui::BeginChild(fmt::format("{}_box", id).c_str(), ImVec2(0.0f, 0.0f),
                    ImGuiChildFlags_AutoResizeX | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding,
                    ImGuiWindowFlags_NoScrollbar);
  ImGui::PopStyleColor();   // the border colour: the box's own frame only
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(label);
  ImGui::SameLine();
  ui_icao_input_cai(id, end, text);
  if (box == 0)   // 116 fix4: the full-screen line has room for the departure's button only
  {
    ImGui::SameLine(0.0f, 2.0f);
    ui_here_button_cai(id, end, text, runway_locked);
  }
  ImGui::SameLine();
  ui_runway_combo_cai(fmt::format("{}_rwy", id).c_str(), end, runway_locked);
  // the airport's name: the box's tooltip, in the theme's amber
  if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && !end.icao.empty() && !ImGui::IsAnyItemActive())
  {
    const auto info = airport_cai(end.icao);
    if (ImGui::BeginTooltip())
    {
      ImGui::TextColored(info ? theme::k_name_accent : theme::k_error_text, "%s", info ? info->name.c_str() : "No such airport");
      if (const auto distance = end_distance_text_cai(end); !distance.empty())   // 116 fix3
        ImGui::TextColored(theme::k_text_dim, "%s from %s", distance.c_str(), (&end == &m_plan.alternate ? m_plan.to.icao : m_plan.from.icao).c_str());
      ImGui::EndTooltip();
    }
  }
  ImGui::EndChild();
  m_end_box_w[box] = ImGui::GetItemRectSize().x;   // the tests compare it with end_box_width_cai()
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor();
}

void flight_plan_page_cai::map_opened_cai()
{
  if (!m_services.map_fit)
    return;
  std::vector<std::pair<double, double>> points;
  auto plane = m_services.plane_at ? m_services.plane_at() : std::nullopt;
  // 108 fix6: a plan's route wins when the plane is not near it (a plan made elsewhere)
  if (plane && m_route.points.size() >= 2)
  {
    double nearest = -1.0;
    for (const auto& p : m_route.points)
    {
      const double nm = fp::route_distance_nm_cai(plane->first, plane->second, p.lat, p.lon);
      nearest         = nearest < 0.0 ? nm : std::min(nearest, nm);
    }
    if (nearest > k_map_plane_near_nm)
      plane.reset();
  }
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
  const bool  locked = locked_cai();
  const char* why    = "Not while flying a mission";
  // 108 fix8: one line: what plan this is (a small icon), New, SimBrief, the File menu (Load,
  // Save, X-Plane FMS), Build a mission; the map modes on the right
  const std::string title = m_saved_name.empty() ? std::string(m_plan.source == fp::k_source_simbrief ? "SimBrief plan" : "Your plan") : m_saved_name;
  const bool        marked = m_dirty && !m_saved_name.empty();
  ImGui::AlignTextToFramePadding();
  ImGui::TextColored(marked ? theme::k_changed : theme::k_text_dim, "%s", m_plan.source == fp::k_source_simbrief ? ICON_FA_CLOUD : ICON_FA_FILE_ALT);
  if (ImGui::IsItemHovered())
    ui_tooltip_cai(fmt::format("{}{}", title, marked ? ": changed since it was saved" : "").c_str());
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
  ui_simbrief_button_cai(locked);   // 107
  ImGui::SameLine();
  ui_file_menu_cai(locked);         // 108 fix8
  // the map modes' width: the map icon and four icon buttons (their spacing is 0.3 of the usual)
  const auto& style   = ImGui::GetStyle();
  const float icon_w  = ImGui::CalcTextSize(ICON_FA_EXPAND_ARROWS_ALT).x + style.FramePadding.x * 2.0f;
  const float modes_w = ImGui::CalcTextSize(ICON_FA_MAP).x + (icon_w + style.ItemSpacing.x * 0.3f) * 4.0f + 2.0f;
  ui_build_button_cai(modes_w + style.ItemSpacing.x * 3.0f);
  ImGui::SameLine(0.0f, style.ItemSpacing.x * 2.0f);
  // the map modes on the right when there is room (the navigation data: the map icon's tooltip)
  if (ImGui::GetContentRegionAvail().x > modes_w)
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - modes_w);
  ui_map_modes_cai(mode);
}

// 108 fix8: Load, Save and X-Plane FMS under one button (a save icon)
void flight_plan_page_cai::ui_file_menu_cai(bool locked)
{
  const bool can_files = !locked && m_services.plans_folder != nullptr;
  const bool can_export = m_plan.has_ends_cai() && m_services.fms_folder != nullptr;
  if (ui_button_cai(ICON_FA_SAVE " " ICON_FA_CARET_DOWN "##plan_file", ImVec2(0, 0), can_files || can_export))
    ImGui::OpenPopup("##plan_file_menu");
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(locked ? "Not while flying a mission" : "Load, Save, X-Plane FMS");
  if (!ImGui::BeginPopup("##plan_file_menu"))
    return;
  if (ImGui::MenuItem(ICON_FA_FOLDER_OPEN "  Load ...", nullptr, false, can_files))
    show_list_cai(true);
  if (ImGui::MenuItem(ICON_FA_SAVE "  Save ...", nullptr, false, can_files))
  {
    m_save_open    = true;
    m_save_text    = !m_saved_name.empty() ? m_saved_name : (m_plan.has_ends_cai() ? m_plan.from.icao + "-" + m_plan.to.icao : std::string{});
    m_save_replace = false;
  }
  // X-Plane FMS: a file that is there asks once more (the menu stays open for that click)
  const std::string fms_name = fp::fms_file_name_cai(m_plan, m_saved_name);
  bool              exists   = false;
  if (can_export)
  {
    std::error_code error;
    exists = std::filesystem::exists(m_services.fms_folder() / mx::util::from_utf8_cai(fms_name), error);
  }
  const bool armed = exists && now_cai() - m_export_armed_at < k_export_arm_sec;
  ImGui::BeginDisabled(!can_export);
  const char* label = armed ? ICON_FA_FILE_EXPORT "  X-Plane FMS: replace it?##plan_fms" : ICON_FA_FILE_EXPORT "  X-Plane FMS##plan_fms";
  if (ImGui::Selectable(label, false, exists && !armed ? ImGuiSelectableFlags_NoAutoClosePopups : ImGuiSelectableFlags_None))
  {
    if (exists && !armed)
      m_export_armed_at = now_cai();
    else
    {
      export_fms_cai();
      m_export_armed_at = -100.0;
    }
  }
  ImGui::EndDisabled();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(can_export ? fmt::format("Write the plan for X-Plane's own FMS: Output/FMS plans/{}{}", fms_name, exists ? " (it is there: click twice to replace it)" : "").c_str()
                              : "Set the departure and the arrival first");
  ImGui::EndPopup();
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
  // 108 fix6: each end in a shaded card with rounded corners (a button's look), its title on top
  if (!ImGui::BeginTable("##plan_ends", 3, ImGuiTableFlags_SizingStretchSame))
    return;
  struct end_card
  {
    const char*        title;
    const char*        icon;
    const char*        id;
    fp::plan_airport*  end;
    std::string*       text;
    bool               runway_locked;
  };
  const end_card cards[] = {
    { "Departure", ICON_FA_PLANE_DEPARTURE, "##plan_from", &m_plan.from, &m_from_text, locked_cai() && airborne },
    { "Arrival", ICON_FA_PLANE_ARRIVAL, "##plan_to", &m_plan.to, &m_to_text, false },
    { "Alternate", ICON_FA_RANDOM, "##plan_alternate", &m_plan.alternate, &m_alternate_text, false },
  };
  for (const auto& card : cards)
  {
    ImGui::TableNextColumn();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, theme::palette_cai().end_card_bg);   // 108 fix10: the theme's card colour
    ImGui::PushStyleColor(ImGuiCol_Border, theme::palette_cai().end_card_line);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, ImGui::GetFontSize() * 0.4f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(ImGui::GetFontSize() * 0.5f, ImGui::GetFontSize() * 0.3f));   // 108 fix8: tighter
    ImGui::BeginChild(fmt::format("{}_card", card.id).c_str(), ImVec2(0.0f, 0.0f), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleColor();   // the border colour: the card's own frame only
    ui_end_box_cai(fmt::format("{} {}:", card.icon, card.title).c_str(), card.id, *card.end, *card.text, card.runway_locked);
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
  }
  ImGui::EndTable();
}

void flight_plan_page_cai::ui_end_box_cai(const char* label, const char* id, fp::plan_airport& end, std::string& text, bool runway_locked)
{
  // 108 fix8: the title and the airport's name on one line ("From: Portland Intl", the name in
  // the theme's amber, cut at the end), then the ICAO and the runway
  ImGui::TextUnformatted(label);
  ImGui::SameLine();
  if (end.icao.empty())
    ImGui::TextColored(theme::k_hint_text, "%s", "type an ICAO");
  else if (const auto info = airport_cai(end.icao))
    ui_text_ellipsis_cai(info->name, ImGui::GetContentRegionAvail().x, &theme::k_name_accent);
  else
    ImGui::TextColored(theme::k_error_text, "%s", "no such airport");
  ui_icao_input_cai(id, end, text);
  ImGui::SameLine(0.0f, 2.0f);
  ui_here_button_cai(id, end, text, runway_locked);   // 116 fix4
  ImGui::SameLine();
  ui_runway_combo_cai(fmt::format("{}_rwy", id).c_str(), end, runway_locked);
  // 116 fix3: the distance (the arrival from the departure; the alternate from the arrival)
  if (const auto distance = end_distance_text_cai(end); !distance.empty())
  {
    ImGui::SameLine();
    ImGui::TextColored(theme::k_text_dim, "%s", distance.c_str());
    if (ImGui::IsItemHovered())
      ui_tooltip_cai(&end == &m_plan.alternate ? fmt::format("From {} (the arrival), the straight line", m_plan.to.icao).c_str()
                                               : fmt::format("From {}, the straight line", m_plan.from.icao).c_str());
  }
}

// 114 fix3: four characters (the widest, "WWWW") and the field's padding
float flight_plan_page_cai::icao_input_width_cai()
{
  constexpr const char* k_widest_icao = "WWWW";
  return ImGui::CalcTextSize(k_widest_icao).x + ImGui::GetStyle().FramePadding.x * 2.0f + 2.0f;
}

void flight_plan_page_cai::ui_icao_input_cai(const char* id, fp::plan_airport& end, std::string& text)
{
  ImGui::SetNextItemWidth(icao_input_width_cai());
  ImGui::InputTextWithHint(id, "ICAO", &text, ImGuiInputTextFlags_CharsUppercase | ImGuiInputTextFlags_CharsNoBlank);
  if (text.size() > static_cast<std::size_t>(k_icao_chars))
    text.resize(static_cast<std::size_t>(k_icao_chars));
  if (ImGui::IsItemDeactivated() && text != end.icao)
  {
    end.icao = text;
    end.runway.clear();
    if (&end == &m_plan.from)
      m_departure_armed = false;   // 116 fix4: the pilot's departure (even an empty one) stays
    changed_cai();
  }
}

// 114 fix3: the runway list's width: the longest text it shows ("auto" and a runway) and its arrow
float flight_plan_page_cai::runway_combo_width_cai()
{
  constexpr const char* k_longest_runway_text = "auto 88W";   // wider than any real runway name
  return ImGui::CalcTextSize(k_longest_runway_text).x + ImGui::GetStyle().FramePadding.x * 2.0f + ImGui::GetFrameHeight();
}

// 114 fix3: a full-screen box's width, worked out this frame (no widths from the last frame)
float flight_plan_page_cai::end_box_width_cai(const char* label, bool here)
{
  const auto& style = ImGui::GetStyle();
  const float font  = ImGui::GetFontSize();
  const float here_w = here ? 2.0f + ImGui::CalcTextSize(ICON_FA_MAP_MARKER_ALT).x + style.FramePadding.x * 2.0f : 0.0f;   // 116 fix4
  return font * k_end_box_pad_em * 2.0f + ImGui::CalcTextSize(label).x + style.ItemSpacing.x + icao_input_width_cai() + here_w + style.ItemSpacing.x
         + runway_combo_width_cai() + k_end_box_border_px;
}

void flight_plan_page_cai::ui_runway_combo_cai(const char* id, fp::plan_airport& end, bool locked)
{
  const float font = ImGui::GetFontSize();
  const auto  info = airport_cai(end.icao);
  const auto  wind = wind_runway_cai(end.icao);
  const std::string preview = runway_text_cai(end);
  (void)font;
  // 116 fix3: the pilot's pick (or Auto) is the pilot's: the plan no longer changes it
  auto lmbda_pilot_picked = [this, &end] {
    if (&end == &m_plan.from)
      m_filled_from = false;
    if (&end == &m_plan.to)
      m_filled_to = false;
  };
  ImGui::SetNextItemWidth(runway_combo_width_cai());   // 114 fix3: as wide as its longest text ("auto 28L"); the list opens wider
  ImGui::BeginDisabled(locked || !info || info->runways.empty());
  if (ImGui::BeginCombo(id, preview.c_str()))
  {
    if (ImGui::Selectable(wind ? fmt::format("Auto (wind): {}", *wind).c_str() : "Auto (wind)", end.runway.empty()))
    {
      end.runway.clear();
      lmbda_pilot_picked();
      changed_cai();
    }
    if (info)
      for (const auto& runway : info->runways)
      {
        const std::string item = wind && *wind == runway ? runway + "   (wind)" : runway;
        if (ImGui::Selectable(item.c_str(), runway == end.runway))
        {
          end.runway = runway;
          lmbda_pilot_picked();
          changed_cai();
        }
      }
    ImGui::EndCombo();
  }
  ImGui::EndDisabled();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(locked ? "The departure runway: you are airborne"
                          : (wind ? fmt::format("Auto: the wind favours runway {} (wind from {}). Pick a runway to choose it yourself.", *wind,
                                                wind_for_cai(end.icao).source)
                                        .c_str()
                                  : "Auto: no wind. When you make a route, the runway that best matches its direction is chosen. Pick a runway to choose it yourself."));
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
  if (ui_button_cai("D" ICON_FA_LONG_ARROW_ALT_RIGHT "##plan_direct", ImVec2(0, 0), !locked))   // 108 fix8: the Direct-To sign
  {
    if (m_plan.kind.empty() && !trim_cai(m_plan.route).empty())
      m_own_route = m_plan.route;
    m_plan.route = "";
    m_plan.kind  = fp::k_kind_direct;
    changed_cai();
  }
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(locked ? "Not while flying a mission" : "Direct: the departure and the arrival, nothing between");
  // 106: VFR: Navaids and Airports
  ImGui::SameLine();
  const bool can_vfr = !locked && !m_vfr_job.valid() && m_services.vfr_finder && airport_cai(m_plan.from.icao) && airport_cai(m_plan.to.icao);
  if (ui_button_cai("VFR##plan_vfr", ImVec2(0, 0), can_vfr))
    start_vfr_cai();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(locked ? "Not while flying a mission"
                          : (can_vfr ? "Up to two routes: by navaids (VOR, NDB) and airports, or by airports only"
                                     : (m_vfr_job.valid() ? "Searching ..." : "Set the departure and the arrival first")));
  ImGui::SameLine();
  ui_ifr_button_cai(locked);   // 116: Low IFR / High IFR
  if (!m_own_route.empty() && !m_plan.kind.empty() && !locked)
  {
    ImGui::SameLine();
    if (ImGui::GetContentRegionAvail().x < ImGui::CalcTextSize("Back to your route").x + ImGui::GetStyle().FramePadding.x * 2.0f)
      ImGui::NewLine();   // 106: a narrow column: a line of its own, not cut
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
  // 108 fix1: a toggle that is on is orange (as the window size toggle)
  if (m_settings.plan_route_lines)
    ImGui::PushStyleColor(ImGuiCol_Button, theme::k_changed);
  const bool lines_clicked = ImGui::SmallButton(ICON_FA_LIST "##plan_lines");
  if (m_settings.plan_route_lines)
    ImGui::PopStyleColor();
  if (lines_clicked)
    toggle_route_table_cai();
  if (ImGui::IsItemHovered())
    ui_tooltip_cai(m_settings.plan_route_lines ? "Back to the words" : "The waypoints as a table (click a row: the map goes there)");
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
  if (m_route_editing)
    ImGui::PushStyleColor(ImGuiCol_Button, theme::k_changed);
  const bool edit_clicked = ImGui::SmallButton(ICON_FA_PEN "##plan_edit");
  if (m_route_editing)
    ImGui::PopStyleColor();
  if (edit_clicked)
    toggle_route_edit_cai();
  if (ImGui::IsItemHovered())
    ui_tooltip_cai(m_route_editing ? "Done" : "Edit the route (or click the route)");

  // the box: the words (click to edit), or the text being edited
  ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase + static_cast<float>(m_settings.plan_route_size));
  const float line   = ImGui::GetTextLineHeightWithSpacing();
  const float pad_y  = ImGui::GetStyle().FramePadding.y * 2.0f;
  // 108 fix5: the edit box as tall as its text wraps (2 lines at least, k_plan_route_lines at most)
  const float text_h = ImGui::CalcTextSize(m_plan.route.c_str(), nullptr, false, width - ImGui::GetStyle().FramePadding.x * 2.0f).y;
  const float height = std::clamp(text_h + line + pad_y, line * 2.0f + pad_y, line * static_cast<float>(k_plan_route_lines) + pad_y);
  if (m_route_editing)
  {
    if (m_route_focus)
    {
      ImGui::SetKeyboardFocusHere();
      m_route_focus = false;
    }
    std::string text = m_plan.route;
    // 108 fix1: Enter (and a pasted new line) types a space: the box keeps the same text as the
    // plan (a new line in the box and a space in the plan made the box "changed" at every frame,
    // so the route was read again and again while the box was open)
    auto lmbda_no_new_line = [](ImGuiInputTextCallbackData* data) -> int {
      if (data->EventChar == '\n' || data->EventChar == '\r' || data->EventChar == '\t')
        data->EventChar = ' ';
      return 0;
    };
    if (ImGui::InputTextMultiline("##plan_route", &text, ImVec2(width, height),
                                  ImGuiInputTextFlags_WordWrap | ImGuiInputTextFlags_CharsUppercase | ImGuiInputTextFlags_CallbackCharFilter,
                                  lmbda_no_new_line))
    {
      std::replace(text.begin(), text.end(), '\n', ' ');
      // 108 fix1: the words are read after a short pause in typing (not at every key: each read
      // asks the database and the SID / STAR reader)
      m_plan.route  = text;
      m_plan.kind.clear();
      m_dirty       = true;
      m_changed_at  = now_cai();
      m_parse_after = now_cai() + k_route_read_pause_sec;
    }
    if (ImGui::IsItemDeactivated() && m_parse_after >= 0.0)
      changed_cai();   // left the box: read now (108 fix5: still editing until the Edit button)
  }
  else if (m_settings.plan_route_lines)
    ui_route_table_cai(width);   // 108 fix5
  else
    ui_route_words_cai(width);
  ImGui::PopFont();

  ui_vfr_cards_cai(width);   // 106
  ui_ifr_cards_cai(width);   // 116

  ui_route_reading_cai(width);   // 108 fix4: in a box of its own
  if (m_plan.has_ends_cai() && m_route.points.size() >= 2)
    ImGui::TextColored(theme::k_text_dim, "%s · %.0f nm · %d waypoint%s", kind_label_cai(m_plan.kind), m_route.length_nm_cai(), m_route.enroute_count_cai(),
                       m_route.enroute_count_cai() == 1 ? "" : "s");
}

// 108 fix4: under the route, in a box of its own (it scrolls past k_reading_max_lines lines, so
// many notes do not push the page down): "Read as" (smaller; SID / STAR names bold; words not
// found red), the data's procedure at the same point ("Use MINNE6"), the words not found (red),
// other remarks
void flight_plan_page_cai::ui_route_reading_cai(float width)
{
  const bool waiting = !m_parsed_with_nav && m_services.nav_source;
  if (m_route.words.empty() && !waiting)
    return;
  const float max_h = ImGui::GetTextLineHeightWithSpacing() * k_reading_max_lines + ImGui::GetStyle().WindowPadding.y * 2.0f;
  ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, 0.0f), ImVec2(FLT_MAX, max_h));
  if (!ImGui::BeginChild("##plan_reading", ImVec2(width, 0.0f), ImGuiChildFlags_AutoResizeY))
  {
    ImGui::EndChild();
    return;
  }
  // "Read as": the parts flow over the lines; SID / STAR names bold (drawn twice, 1 px apart)
  if (!m_route.words.empty())
  {
    ImGui::PushFont(nullptr, std::round(ImGui::GetStyle().FontSizeBase * k_reading_scale));
    const auto  parts  = fp::read_as_parts_cai(m_route, m_plan.from.icao, m_plan.to.icao);
    const float right  = ImGui::GetContentRegionAvail().x;
    const float gap    = ImGui::CalcTextSize(" \xC2\xB7 ").x;
    float       x      = 0.0f;
    auto        lmbda_piece = [&](const std::string& text, const ImVec4& colour, bool bold) {
      const float w = ImGui::CalcTextSize(text.c_str()).x + (bold ? 1.0f : 0.0f);
      if (x > 0.0f && x + w > right)
        x = 0.0f;   // a new line
      else if (x > 0.0f)
        ImGui::SameLine(0.0f, 0.0f);
      const ImVec2 at = ImGui::GetCursorScreenPos();
      ImGui::TextColored(colour, "%s", text.c_str());
      if (bold)
        ImGui::GetWindowDrawList()->AddText(ImVec2(at.x + 1.0f, at.y), ImGui::GetColorU32(colour), text.c_str());
      x += w;
    };
    lmbda_piece("Read as: ", theme::k_text_dim, false);
    for (std::size_t i = 0; i < parts.size(); ++i)
    {
      const auto& part = parts[i];
      if (i > 0)
        lmbda_piece(part.text.front() == '(' ? " " : " \xC2\xB7 ", theme::k_text_dim, false);
      lmbda_piece(part.text, part.problem ? theme::k_error_text : (part.bold ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : theme::k_text_dim), part.bold);
    }
    (void)gap;
    ImGui::PopFont();
  }
  // the data's procedure at the same point (another revision): only this button changes the text
  auto lmbda_offer = [&](const std::string& named, const std::string& in_data, fp::word_reading reading, const char* what) {
    if (in_data.empty())
      return;
    for (const auto& w : m_route.words)
      if (w.reading == reading && w.text == named)
      {
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(theme::k_text_dim, "Your navigation data has %s %s (same point, another revision).", what, in_data.c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton(fmt::format("Use {}##plan_use_{}", in_data, what).c_str()))
          set_route_text_cai(fp::replace_word_cai(m_plan.route, w, in_data));
        break;
      }
  };
  lmbda_offer(m_route.sid, m_route.sid_in_data, fp::word_reading::sid_by_name, "SID");
  lmbda_offer(m_route.star, m_route.star_in_data, fp::word_reading::star_by_name, "STAR");
  if (waiting)
    ImGui::TextColored(theme::k_text_dim, "%s", "Reading the navigation data: the fixes are checked when it is ready.");
  for (const auto& note : m_route.notes)
    if (note.problem)
      ui_wrapped_text_cai(ICON_FA_EXCLAMATION_TRIANGLE " " + note.text, &theme::k_error_text);
  // other remarks (the airways and the names read are in "Read as")
  for (const auto& note : m_route.notes)
  {
    if (note.problem || note.word < 0 || note.word >= static_cast<int>(m_route.words.size()))
    {
      if (!note.problem && note.word < 0)
        ui_wrapped_text_cai(note.text, &theme::k_text_dim);
      continue;
    }
    const auto reading = m_route.words[static_cast<std::size_t>(note.word)].reading;
    if (reading != fp::word_reading::airway && reading != fp::word_reading::sid_by_name && reading != fp::word_reading::star_by_name)
      ui_wrapped_text_cai(note.text, &theme::k_text_dim);
  }
  ImGui::EndChild();
}

// 108 fix5: the table, or back to the words; never with Edit
void flight_plan_page_cai::toggle_route_table_cai()
{
  m_settings.plan_route_lines = !m_settings.plan_route_lines;
  if (m_settings.plan_route_lines)
    leave_route_edit_cai();
}

// 108 fix5: only this ends editing (clicking elsewhere keeps it); never with the table
void flight_plan_page_cai::toggle_route_edit_cai()
{
  if (m_route_editing)
  {
    leave_route_edit_cai();
    return;
  }
  m_route_editing             = true;
  m_route_focus               = true;
  m_settings.plan_route_lines = false;
}

void flight_plan_page_cai::leave_route_edit_cai()
{
  m_route_editing = false;
  m_route_focus   = false;
  if (m_parse_after >= 0.0)
    changed_cai();
}

// 108 fix5: one waypoint per row, in a box of its own (it scrolls): # | Via | Waypoint | Type |
// Leg nm | Total nm; a word not found is a red row; a click: the map goes there
std::vector<route_table_row> flight_plan_page_cai::route_table_rows_cai() const
{
  using row = route_table_row;
  std::vector<row> rows;
  auto lmbda_via = [this](const fp::route_point& p) -> std::string {
    if (p.via == fp::k_via_departure || p.via == fp::k_via_arrival)
      return {};
    if (p.word >= 0 && p.word < static_cast<int>(m_route.words.size()))
    {
      const auto& w = m_route.words[static_cast<std::size_t>(p.word)];
      if (w.reading == fp::word_reading::sid_by_name)
        return "SID " + w.text;
      if (w.reading == fp::word_reading::star_by_name)
        return "STAR " + w.text;
    }
    if (p.via == m_route.sid && !m_route.sid.empty())
      return "SID " + p.via;
    if (p.via == m_route.star && !m_route.star.empty())
      return "STAR " + p.via;
    return p.via;
  };
  auto lmbda_type = [this](const fp::route_point& p) {
    std::string type = fp::point_kind_text_cai(p.kind);
    if (p.word >= 0 && p.word < static_cast<int>(m_route.words.size()))
    {
      const auto reading = m_route.words[static_cast<std::size_t>(p.word)].reading;
      if (reading == fp::word_reading::sid_transition || reading == fp::word_reading::star_transition)
        type += " (transition)";
    }
    return type;
  };
  // the points in route order; a word not found where it was written (before the next point)
  const auto& words     = m_route.words;
  std::size_t next_word = 0;
  auto        lmbda_missing_before = [&](std::size_t up_to) {
    for (; next_word < up_to && next_word < words.size(); ++next_word)
      if (words[next_word].reading == fp::word_reading::not_found)
        rows.push_back({ "", words[next_word].text, "not found", 0.0, 0.0, false });
  };
  for (std::size_t k = 0; k < m_route.points.size(); ++k)
  {
    const auto& p = m_route.points[k];
    if (p.word >= 0)
      lmbda_missing_before(static_cast<std::size_t>(p.word));
    else if (k > 0)   // To
      lmbda_missing_before(words.size());
    rows.push_back({ lmbda_via(p), p.ident, lmbda_type(p), p.lat, p.lon, true });
  }
  lmbda_missing_before(words.size());
  return rows;
}

void flight_plan_page_cai::focus_table_row_cai(const route_table_row& r)
{
  if (r.found && m_services.map_fit)
    m_services.map_fit({ { r.lat - k_table_focus_deg, r.lon - k_table_focus_deg }, { r.lat + k_table_focus_deg, r.lon + k_table_focus_deg } });
}

void flight_plan_page_cai::ui_route_table_cai(float width)
{
  using row             = route_table_row;
  const auto rows       = route_table_rows_cai();
  const float line   = ImGui::GetTextLineHeightWithSpacing();
  const float height = line * static_cast<float>(k_plan_route_lines + 1) + ImGui::GetStyle().WindowPadding.y * 2.0f;
  ImGui::BeginChild("##plan_route_table_box", ImVec2(width, height), ImGuiChildFlags_Borders);
  if (rows.empty())
    ImGui::TextColored(theme::k_text_dim, "%s", "Type a route, or let \"Make it for me\" make one.");
  else if (ImGui::BeginTable("##plan_route_table", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_ScrollY))
  {
    ImGui::TableSetupScrollFreeze(0, 1);
    for (const char* head : { "#", "Via", "Waypoint", "Type", "Leg nm", "Total nm" })
      ImGui::TableSetupColumn(head);
    ImGui::TableHeadersRow();
    double total = 0.0;
    const row* before = nullptr;
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
      const auto& r = rows[i];
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      const ImVec4 colour = r.found ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : theme::k_error_text;
      if (ImGui::Selectable(fmt::format("{}##plan_row_{}", i + 1, i).c_str(), false, ImGuiSelectableFlags_SpanAllColumns))
        focus_table_row_cai(r);
      if (r.found && ImGui::IsItemHovered())
        ui_tooltip_cai(fmt::format("{}: show it on the map", r.ident).c_str());
      ImGui::TableNextColumn();
      ImGui::TextColored(theme::k_text_dim, "%s", r.via.c_str());
      ImGui::TableNextColumn();
      ImGui::TextColored(colour, "%s", r.ident.c_str());
      ImGui::TableNextColumn();
      ImGui::TextColored(r.found ? theme::k_text_dim : theme::k_error_text, "%s", r.type.c_str());
      ImGui::TableNextColumn();
      if (r.found && before != nullptr)
      {
        const double leg = fp::route_distance_nm_cai(before->lat, before->lon, r.lat, r.lon);
        total += leg;
        ImGui::Text("%.0f", leg);
        ImGui::TableNextColumn();
        ImGui::Text("%.0f", total);
      }
      else
        ImGui::TableNextColumn();
      if (r.found)
        before = &r;
    }
    ImGui::EndTable();
  }
  ImGui::EndChild();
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
    const bool wrap = x > 0.0f && x + w > right;   // 108 fix5: one per line is the table now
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
    ImGui::TextColored(theme::k_hint_text, "%s", m_plan.kind == fp::k_kind_direct ? "Direct: the departure to the arrival. Click to type a route."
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
  // from the list back to tabs, or set_stage_cai(): the tab bar is told which stage is chosen
  const bool keep  = tabs && (!m_stage_tabs || m_stage_pending);
  m_stage_tabs     = tabs;
  m_stage_pending  = false;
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
  ui_simbrief_facts_cai();   // 108 fix1: under the stages, whichever is shown
}

void flight_plan_page_cai::ui_metar_cai(const std::string& icao, std::string& notes)
{
  if (icao.empty() || !m_services.metar)
    return;
  const std::string metar = metar_cai(icao);   // 116 fix4: kept a while
  if (metar.empty())
    return;
  // 108 fix1: into this stage's notes (it replaces an older METAR of the airport there)
  if (ImGui::SmallButton(fmt::format(ICON_FA_PLUS "##plan_metar_{}", icao).c_str()))
  {
    fp::put_metar_in_notes_cai(notes, metar);
    changed_cai();
  }
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Put this METAR in the notes");
  ImGui::SameLine();
  ui_wrapped_text_cai(metar, &theme::k_text_dim);
}

// 108 fix1: "Notes" with a Clear button: the first click asks, the second clears
void flight_plan_page_cai::ui_notes_head_cai(const char* stage, std::string& notes)
{
  ImGui::AlignTextToFramePadding();
  ImGui::TextColored(theme::k_text_dim, "%s", "Notes");
  if (notes.empty())
    return;
  ImGui::SameLine();
  const bool        armed = m_clear_armed == stage;
  const std::string label = fmt::format("{}##plan_notes_clear_{}", armed ? "Clear the notes?" : ICON_FA_ERASER " Clear", stage);
  if (armed)
    ImGui::PushStyleColor(ImGuiCol_Button, theme::k_changed);
  const bool clicked = ImGui::SmallButton(label.c_str());
  if (armed)
    ImGui::PopStyleColor();
  if (clicked)
  {
    if (armed)
    {
      notes.clear();
      m_clear_armed.clear();
      changed_cai();
    }
    else
      m_clear_armed = stage;
  }
  if (ImGui::IsItemHovered())
    ui_tooltip_cai(armed ? "Click again to clear this stage's notes" : "Clear this stage's notes");
}

void flight_plan_page_cai::ui_stage_takeoff_cai()
{
  const bool airborne = m_services.airborne && m_services.airborne();
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Runway");
  ImGui::SameLine();
  ui_runway_combo_cai("##plan_takeoff_rwy", m_plan.from, locked_cai() && airborne);
  ImGui::SameLine();
  // 116 fix4: simple words; no SID after VECTORS: ATC guides the plane
  const bool sid_vectors = m_route.sid.empty() && !m_route.words.empty() && m_route.words.front().reading == fp::word_reading::vectors;
  if (m_route.sid.empty())
    ImGui::TextColored(theme::k_text_dim, "%s", sid_vectors ? "No SID: ATC will guide you to the airways (vectors)" : "No SID in the route");
  else
    ImGui::TextColored(theme::k_text_dim, "SID: %s%s", (m_route.sid + (m_route.sid_transition.empty() ? "" : "." + m_route.sid_transition)).c_str(),
                       m_route.sid_checked ? "" : " (by its name)");   // 108 fix3
  if (!m_route.sid.empty() && !m_route.sid_checked && ImGui::IsItemHovered())
    ui_tooltip_cai("Not in your navigation data (another AIRAC, or not read yet): its end point is a waypoint, and the FMS file has no SID line");
  // 116 fix1: no SID: ATC's vectors; a SID that is not for the runway

  if (const auto hint = procedure_runway_hint_cai(true); !hint.empty())
    ui_text_ellipsis_cai(hint + ": pick IFR again, or change the runway", ImGui::GetContentRegionAvail().x, &theme::k_warn_text);
  ui_sid_suggestion_cai();   // build 117
  if (const auto transition = transition_of_cai(m_plan.from.icao, true))   // build 117: the airport's own
    ui_text_ellipsis_cai(fmt::format("Transition altitude: {} ft (set the altimeter to standard above it)", *transition), ImGui::GetContentRegionAvail().x, &theme::k_text_dim);
  // 114 fix1: where the start time comes from (set in the Advanced settings only)
  if (ui_button_cai(ICON_FA_CLOCK "##plan_takeoff_time"))
  {
    m_advanced_open = true;
    m_advanced_tab  = 0;
  }
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("The start time and the plan's departure are set in the Advanced settings");
  ImGui::SameLine();
  ui_text_ellipsis_cai(fp::start_time_source_cai(advanced_cai(), m_plan.departure_z), ImGui::GetContentRegionAvail().x, &theme::k_text_dim);
  ui_metar_cai(m_plan.from.icao, m_plan.takeoff.notes);
  ui_notes_head_cai("takeoff", m_plan.takeoff.notes);   // 108 fix1: Clear
  if (ImGui::InputTextMultiline("##plan_takeoff_notes", &m_plan.takeoff.notes, ImVec2(-1.0f, ImGui::GetTextLineHeight() * k_notes_lines), ImGuiInputTextFlags_WordWrap))   // 108 fix6: long lines wrap on screen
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
  // 106: VFR: the suggestion, and a note when the altitude does not follow the hemispheric rule
  if (m_plan.kind == fp::k_kind_vfr && m_plan.has_ends_cai())
  {
    const double course    = magnetic_course_cai();
    const int    suggested = suggested_cruise_ft_cai();
    const bool   east      = course < 180.0;
    if (m_plan.cruise_ft > 0 && !(m_services.helicopter && m_services.helicopter()) && !fp::vfr_cruise_fits_cai(m_plan.cruise_ft, course, highest_field_ft_cai()))
      ui_wrapped_text_cai(fmt::format("{} ({:03.0f}\xC2\xB0 magnetic): VFR above 3 000 ft AGL flies {} thousands + 500. Suggested: {}.",
                                      east ? "Eastbound" : "Westbound", course, east ? "odd" : "even", cruise_text_cai(suggested)),
                          &theme::k_text_dim);
    else
    {
      ImGui::TextColored(theme::k_text_dim, "Suggested VFR: %s", cruise_text_cai(suggested).c_str());
      if (ImGui::IsItemHovered())
        ui_tooltip_cai("3 000 ft above the highest airport on the route, east odd / west even thousands + 500 (helicopters: 1 500 ft above it). "
                       "The ground between the points is not checked: look at the terrain on your chart.");
    }
  }
  ui_ifr_cruise_hint_cai();   // 116 fix1
  if (m_route.points.size() >= 2)
  {
    ImGui::SameLine();
    ImGui::TextColored(theme::k_text_dim, "%.0f nm · %d waypoint%s", m_route.length_nm_cai(), m_route.enroute_count_cai(), m_route.enroute_count_cai() == 1 ? "" : "s");
  }
  ui_notes_head_cai("cruise", m_plan.cruise.notes);   // 108 fix1: Clear
  if (ImGui::InputTextMultiline("##plan_cruise_notes", &m_plan.cruise.notes, ImVec2(-1.0f, ImGui::GetTextLineHeight() * k_notes_lines), ImGuiInputTextFlags_WordWrap))   // 108 fix6: long lines wrap on screen
    changed_cai();
}

void flight_plan_page_cai::ui_stage_descent_cai()
{
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Runway");
  ImGui::SameLine();
  ui_runway_combo_cai("##plan_descent_rwy", m_plan.to, false);
  ImGui::SameLine();
  const bool star_vectors = m_route.star.empty() && !m_route.words.empty() && m_route.words.back().reading == fp::word_reading::vectors;
  if (m_route.star.empty())
    ImGui::TextColored(theme::k_text_dim, "%s", star_vectors ? "No STAR: ATC will guide you to the approach (vectors)" : "No STAR in the route");
  else
    ImGui::TextColored(theme::k_text_dim, "STAR: %s%s", ((m_route.star_transition.empty() ? "" : m_route.star_transition + ".") + m_route.star).c_str(),
                       m_route.star_checked ? "" : " (by its name)");   // 108 fix3
  if (!m_route.star.empty() && !m_route.star_checked && ImGui::IsItemHovered())
    ui_tooltip_cai("Not in your navigation data (another AIRAC, or not read yet): its first point is a waypoint, and the FMS file has no STAR line");

  if (const auto hint = procedure_runway_hint_cai(false); !hint.empty())   // 116 fix1
    ui_text_ellipsis_cai(hint + ": pick IFR again, or change the runway", ImGui::GetContentRegionAvail().x, &theme::k_warn_text);
  ui_star_suggestion_cai();   // build 117
  ui_approach_hint_cai();
  if (const auto transition = transition_of_cai(m_plan.to.icao, false))
    ui_text_ellipsis_cai(fmt::format("Transition level: FL{:03d} (set the local altimeter below it)", *transition / k_feet_per_level), ImGui::GetContentRegionAvail().x,
                         &theme::k_text_dim);
  ui_metar_cai(m_plan.to.icao, m_plan.descent.notes);
  ui_notes_head_cai("descent", m_plan.descent.notes);   // 108 fix1: Clear
  if (ImGui::InputTextMultiline("##plan_descent_notes", &m_plan.descent.notes, ImVec2(-1.0f, ImGui::GetTextLineHeight() * k_notes_lines), ImGuiInputTextFlags_WordWrap))   // 108 fix6: long lines wrap on screen
    changed_cai();
}

std::string flight_plan_page_cai::build_problem_cai()
{
  if (m_plan.from.icao.empty() || m_plan.to.icao.empty())
    return "Set the departure and the arrival first";
  if (!airport_cai(m_plan.from.icao))
    return fmt::format("Departure: {} is not an airport we know", m_plan.from.icao);
  if (!airport_cai(m_plan.to.icao))
    return fmt::format("Arrival: {} is not an airport we know", m_plan.to.icao);
  // 108 fix2: words not found do not block it: they are left out (the notes name them)
  return {};
}

// 103 fix3: on the toolbar's right end, green like "Fly this mission"; on when From and To are set
void flight_plan_page_cai::ui_build_button_cai(float room)
{
  const std::string why   = build_problem_cai();
  const bool        can   = why.empty() && !locked_cai();
  // 108 fix8: on the toolbar's line, after the File menu; a narrow window: the icon only
  const char*       full  = "Build a mission " ICON_FA_ARROW_RIGHT "##plan_build";
  ImGui::SameLine();
  const bool        wide  = ImGui::GetContentRegionAvail().x > ImGui::CalcTextSize(full, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2.0f + room;
  const char*       label = wide ? full : ICON_FA_TOOLS "##plan_build";
  if (ui_color_button_cai(label, ImVec2(0, 0), theme::k_saved, can && m_services.build_mission != nullptr))
    build_clicked_cai();   // 108: the row under the toolbar
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(locked_cai() ? "Not while flying a mission" : (why.empty() ? "Build a mission: make a mission from this plan" : why.c_str()));
}

// ---------------------------------------------------------------- Build a mission (108)

void flight_plan_page_cai::build_clicked_cai()
{
  if (locked_cai() || !build_problem_cai().empty() || !m_services.build_mission)
    return;
  m_build_open = !m_build_open;
}

std::optional<double> flight_plan_page_cai::plane_from_nm_cai()
{
  const auto from  = airport_cai(m_plan.from.icao);
  const auto plane = m_services.plane_at ? m_services.plane_at() : std::nullopt;
  if (!from || !plane)
    return std::nullopt;
  return fp::route_distance_nm_cai(plane->first, plane->second, from->lat, from->lon);
}

bool flight_plan_page_cai::build_mission_cai()
{
  if (locked_cai() || !build_problem_cai().empty() || !m_services.build_mission)
    return false;
  fp::plan_mission_request request;
  request.plan     = plan_with_runways_cai();   // "Auto" runways from the wind
  request.route    = m_route;
  request.start    = m_build_start;
  request.load_gps = m_build_gps;
  request.advanced = advanced_cai();   // 109
  {
    const std::time_t now = std::time(nullptr);
    if (const std::tm* local = std::localtime(&now))
      request.now_local = *local;
  }
  if (m_build_gps)
    request.fms_text = fp::fms_text_cai(request.plan, m_route, m_services.airac ? m_services.airac() : std::string{});
  const auto answer = m_services.build_mission(request);
  auto&      board  = mx::util::status_board_instance_cai();
  if (answer.file.empty())
  {
    board.warn_cai(answer.error.empty() ? std::string("The mission could not be made.") : answer.error);
    return false;
  }
  for (const auto& warning : answer.warnings)
    board.warn_cai(warning);
  board.info_cai(fmt::format("Mission built: {}{}", fp::plan_mission_title_cai(m_plan), answer.park_text.empty() ? "" : ", park at " + answer.park_text));
  m_build_open = false;
  if (m_open_mission)
    m_open_mission(answer.file);   // its briefing: "Fly this mission", Back to the plan
  return true;
}

// the row under the toolbar: where to start, the GPS, Build
void flight_plan_page_cai::ui_build_row_cai()
{
  const float font = ImGui::GetFontSize();
  ImGui::PushStyleColor(ImGuiCol_ChildBg, theme::palette_cai().popup_bg);
  ImGui::BeginChild("##plan_build", ImVec2(0.0f, 0.0f), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_Borders);
  const std::string title = fmt::format(ICON_FA_ROUTE " Build a mission: {}{}", fp::plan_mission_title_cai(m_plan),
                                        m_plan.alternate.icao.empty() ? "" : " (alternate " + m_plan.alternate.icao + ")");
  ui_separator_help_cai(title.c_str(), nullptr, true);
  // where it starts
  ImGui::AlignTextToFramePadding();
  ImGui::TextColored(theme::k_text_dim, "Pick the starting location:");   // 108 fix6
  struct start_choice
  {
    fp::plan_start start;
    const char*    label;
    const char*    tip;
  };
  static constexpr start_choice k_starts[] = {
    { fp::plan_start::ramp_for_plane, ICON_FA_PARKING " A ramp for my plane##plan_build_ramp", nullptr },   // 114 fix1: the tip names the airport
    { fp::plan_start::plane_position, ICON_FA_PLANE " Where I am now##plan_build_here", "The mission starts where your plane is (it is not moved)" },
  };
  for (const auto& choice : k_starts)
  {
    ImGui::SameLine();
    const bool chosen = m_build_start == choice.start;
    if (ui_color_button_cai(choice.label, ImVec2(0, 0), chosen ? theme::k_button : theme::k_button_off))
      m_build_start = choice.start;
    if (ImGui::IsItemHovered())
      ui_tooltip_cai((choice.tip != nullptr ? std::string(choice.tip)
                                            : fmt::format("A ramp at {} that suits your plane (the plane is moved there)", airport_label_cai(m_plan.from.icao)))
                         .c_str());
  }
  if (m_build_start == fp::plan_start::plane_position)
    if (const auto away = plane_from_nm_cai(); away && *away > fp::k_plan_start_near_nm)
      ui_wrapped_text_cai(fmt::format(ICON_FA_EXCLAMATION_TRIANGLE " Your plane is {:.0f} nm from {}. The mission starts there anyway.", *away, m_plan.from.icao),
                          &theme::k_warn_text);
  // the GPS (opt-in)
  ImGui::Checkbox("Load the route into the GPS##plan_build_gps", &m_build_gps);
  ImGui::SameLine();
  ui_help_marker_cai("When the mission starts, the route goes into X-Plane's own GPS / FMS (G1000, GNS 430 / 530, the default FMS). "
                     "Add-on FMCs (airliners) may need it loaded by hand: the X-Plane FMS button saves the file for that.");
  // build 109: the Advanced settings (the time and the weight; all off: X-Plane's own)
  if (ui_button_cai(ICON_FA_SLIDERS_H " Advanced settings ...##plan_build_adv"))
    m_advanced_open = true;
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("When the mission starts (the date and the time), what the plane carries, the weather");
  ImGui::SameLine();
  ui_wrapped_text_cai(fp::advanced_summary_cai(advanced_cai()), &theme::k_text_dim);
  ImGui::Spacing();
  const char* build_label = ICON_FA_PLAY " Build##plan_build_go";
  if (ui_color_button_cai(build_label, ImVec2(font * 7.0f, 0.0f), theme::k_saved))
    build_mission_cai();
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Make the mission and open its briefing (saved as random/mission/flight_plan.json in your missions folder)");
  ImGui::SameLine();
  if (ImGui::Button("Cancel##plan_build_cancel"))
    m_build_open = false;
  ImGui::EndChild();
  ImGui::PopStyleColor();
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


// =====================================================================================
// build 109: the Advanced settings window (build 110: its tabs are ui/common/advanced_panel)
// =====================================================================================
const fp::advanced_options& flight_plan_page_cai::advanced_cai()
{
  if (!m_advanced_read)
  {
    m_advanced      = fp::advanced_from_json_cai(m_settings.plan_advanced);
    m_advanced_read = true;
  }
  return m_advanced;
}

void flight_plan_page_cai::set_advanced_cai(const fp::advanced_options& options)
{
  m_advanced      = options;
  m_advanced_read = true;
  m_advanced_state.clear_texts_cai();
  m_settings.plan_advanced = fp::advanced_to_json_cai(m_advanced);
}

void flight_plan_page_cai::ui_advanced_cai()
{
  constexpr const char* k_popup        = "Advanced settings##plan_adv";
  constexpr float       k_adv_width_em = 38.0f;
  if (m_advanced_open)
  {
    ImGui::OpenPopup(k_popup);
    m_advanced_open = false;
  }
  advanced_cai();
  const float font   = ImGui::GetFontSize();
  const auto& screen = ImGui::GetMainViewport()->WorkSize;
  const float width  = std::min(font * k_adv_width_em, screen.x - font * 2.0f);
  ImGui::SetNextWindowSize(ImVec2(width, 0.0f), ImGuiCond_Always);
  ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0.0f), ImVec2(width, screen.y - font * 2.0f));
  // 111 fix1: centred every frame: a taller tab grows both ways and stays inside the window
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  if (!ImGui::BeginPopupModal(k_popup, nullptr, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove))
    return;
  m_advanced_state.tab_pick = m_advanced_tab;
  m_advanced_tab            = -1;
  const std::string departure_before = m_plan.departure_z;
  if (ui_advanced_tabs_cai("plan_adv", m_advanced, &m_plan, m_advanced_state))
    m_settings.plan_advanced = fp::advanced_to_json_cai(m_advanced);
  if (m_plan.departure_z != departure_before)   // 114 fix1: the departure is the plan's
    changed_cai();
  ImGui::Separator();
  ui_wrapped_text_cai(fp::advanced_summary_cai(m_advanced), &theme::k_text_dim);
  if (ui_button_cai(ICON_FA_UNDO " All off##plan_adv_reset"))
    set_advanced_cai(fp::advanced_options{});
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Back to X-Plane's own time, weight and weather");
  ImGui::SameLine();
  const float done_w = font * 6.0f;
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, ImGui::GetContentRegionAvail().x - done_w));
  if (ui_color_button_cai(ICON_FA_CHECK " Done##plan_adv_done", ImVec2(done_w, 0.0f), theme::k_saved) || ImGui::IsKeyPressed(ImGuiKey_Escape))
    ImGui::CloseCurrentPopup();
  ImGui::EndPopup();
}

} // namespace mx::ui
