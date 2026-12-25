// =====================================================================================
// ui/user/user_panel.cpp
// Developer: Snagar.Dev
//
// Role:
//   The pilot's window (see user_panel.hpp).
// =====================================================================================

#include "core/mission/io/paths.hpp"
#include "ui/user/user_panel.hpp"

#include <algorithm>
#include <cfloat>
#include <string_view>

#include "core/db/xp_db_service.hpp"

#include <fstream>
#include <sstream>

#include <IconsFontAwesome5.h>
#include <fmt/format.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include "core/about.hpp"
#include "core/engine/geo.hpp"
#include "core/activation/features.hpp"
#include "core/info.hpp"
#include "core/log/log.hpp"
#include "core/util/status_board.hpp"
#include "core/util/utf8_path.hpp"
#include "ui/common/theme.hpp"
#include "ui/common/clipboard.hpp"
#include "ui/common/notes_panel.hpp"
#include "ui/common/status_bar.hpp"
#include "ui/common/widgets.hpp"

namespace mx::ui
{
namespace
{

namespace mm = mx::mission;

// Big buttons for VR: the height of two text lines.
ImVec2 big_cai(float width)
{
  return ImVec2(width * ImGui::GetFontSize() / theme::k_body_font_size, ImGui::GetFrameHeight() * 1.6f);
}

// "label: value" when the value is there.
void ui_fact_cai(const char* label, const std::optional<std::string>& value)
{
  if (!value || value->empty())
    return;
  ImGui::TextColored(theme::k_text_dim, "%s", label);
  ImGui::SameLine(130.0f * ImGui::GetFontSize() / theme::k_body_font_size);
  ImGui::TextWrapped("%s", value->c_str());
}

} // namespace

user_panel_cai::user_panel_cai(mx::settings::settings_data& settings, mx::engine::flight_session_cai& flight, mx::sim::sim_interface_cai& sim,
                               const mx::mission::io::schema_checker_cai& checker, const mx::mission::io::object_finder_cai* finder,
                               std::filesystem::path default_missions_folder)
  : m_settings(settings), m_flight(flight), m_sim(sim), m_checker(checker), m_finder(finder), m_default_folder(std::move(default_missions_folder))
{
}

std::filesystem::path user_panel_cai::missions_folder_cai() const
{
  return m_settings.missions_folder.empty() ? m_default_folder : mx::util::from_utf8_cai(m_settings.missions_folder);
}

void user_panel_cai::refresh_cai()
{
  m_list   = mx::designer::list_missions_cai(missions_folder_cai());
  m_listed = true;
}

void user_panel_cai::open_cai(const std::filesystem::path& file)
{
  m_file   = file;
  m_loaded = mx::mission::io::load_mission_cai(file, m_checker, m_finder);
  m_note.clear();
  m_saves_listed = false;
  m_page         = page::briefing;
  LOG_INFO("user: opened {} ({} errors)", mx::util::to_utf8_cai(file), m_loaded->report.error_count());
}

std::string user_panel_cai::text_of_cai(const mm::text_block& tb) const
{
  if (tb.how != mm::text_block::form::file)
  {
    std::string out;
    for (std::size_t i = 0; i < tb.lines.size(); ++i)
      out += (i ? "\n" : "") + tb.lines[i];
    return out;
  }
  std::ifstream in(mx::mission::io::pack_folder_cai(m_file) / "text" / mx::util::from_utf8_cai(tb.file), std::ios::binary);
  if (!in)
    return "(text file missing: text/" + tb.file + ")";
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

// ---- build 80: the shell ------------------------------------------------------------------

namespace
{
constexpr float k_rail_width_em        = 5.8f;    // the rail with labels (x the font size; fix3: was 5.2)
constexpr float k_rail_narrow_width_em = 2.9f;    // icons only
constexpr float k_rail_version_scale   = 0.7f;    // build 84: the build at the rail's foot (x the font size)
constexpr float k_rail_narrow_below_em = 30.0f;   // a narrower window: icons only (fix1: was 36)
constexpr float k_tile_height_em       = 6.2f;
constexpr int   k_back_history_max     = 20;
constexpr float k_rail_edge_em         = 0.9f;    // fix1: the folded rail (Map focus)
constexpr double k_rail_peek_sec       = 0.3;     // fix1: rest at the edge this long: the rail shows

struct rail_item
{
  user_panel_cai::nav target;
  const char*         icon;
  const char*         label;
};

const char* nav_title_cai(user_panel_cai::nav target)
{
  using nav = user_panel_cai::nav;
  switch (target)
  {
    case nav::flight: return "Flight";
    case nav::map: return "Map";
    case nav::home: return "Home";
    case nav::missions: return "Load a mission";
    case nav::generate: return "Generate a mission";
    case nav::flight_plan: return "Flight plan";
    case nav::approaches: return "Practice approaches";
    case nav::stats: return "Stats";
    case nav::settings: return "Settings";
    case nav::about: return "About Mission-X";
  }
  return "";
}

// a big tile: a coloured card with an icon, a title and a line of text; true when clicked
bool ui_tile_cai(const char* id, const char* icon, const char* title, const char* text, const ImVec4& bg, const ImVec4& fg, ImVec2 size,
                 bool dashed = false)
{
  const ImVec2 at      = ImGui::GetCursorScreenPos();
  const bool   clicked = ImGui::InvisibleButton(id, size);
  const bool   hovered = ImGui::IsItemHovered();
  ImDrawList*  draw    = ImGui::GetWindowDrawList();
  const float  font    = ImGui::GetFontSize();
  const float  pad     = font * 0.8f;
  ImVec4       fill    = bg;
  if (hovered)
    fill = ImVec4(std::min(1.0f, bg.x + 0.06f), std::min(1.0f, bg.y + 0.06f), std::min(1.0f, bg.z + 0.06f), bg.w);
  const ImVec2 end(at.x + size.x, at.y + size.y);
  if (dashed)
    draw->AddRect(at, end, ImGui::GetColorU32(theme::k_button_off), font * 0.6f, 0, 1.5f);
  else
    draw->AddRectFilled(at, end, ImGui::GetColorU32(fill), font * 0.6f);
  const ImU32 ink = ImGui::GetColorU32(fg);
  draw->AddText(ImGui::GetFont(), font * 1.5f, ImVec2(at.x + pad, at.y + pad), ink, icon);
  draw->AddText(ImGui::GetFont(), font * 1.1f, ImVec2(at.x + pad, at.y + pad + font * 2.0f), ink, title);
  draw->AddText(ImGui::GetFont(), font * 0.85f, ImVec2(at.x + pad, at.y + pad + font * 3.4f), ink, text, nullptr, size.x - pad * 2.0f);
  return clicked;
}
} // namespace

ImVec2 user_panel_cai::default_pixels_cai(ImVec2 screen, float scale) const
{
  // a part of the screen, within the limits (never the whole screen), x the text scale
  const float width  = std::clamp(screen.x * k_main_screen_part_x, k_main_min_width * scale, std::max(k_main_min_width * scale, std::min(k_main_max_width * scale, screen.x * 0.95f)));
  const float height = std::clamp(screen.y * k_main_screen_part_y, k_main_min_height * scale, std::max(k_main_min_height * scale, std::min(k_main_max_height * scale, screen.y * 0.95f)));
  if (m_settings.main_window_size == "smaller")
    return ImVec2(std::max(min_size_cai().x * scale, width * k_main_smaller_part), std::max(min_size_cai().y * scale, height * k_main_smaller_part));
  return ImVec2(width, height);
}

bool user_panel_cai::locked_cai(nav target) const
{
  const auto* runner = m_flight.runner_cai();
  if (runner == nullptr || runner->is_finished_cai())
    return false;
  return target == nav::missions || target == nav::generate || target == nav::flight_plan || target == nav::approaches;
}

void user_panel_cai::go_cai(nav target)
{
  if (target == m_nav || locked_cai(target))
    return;
  m_back.push_back(m_nav);
  if (static_cast<int>(m_back.size()) > k_back_history_max)
    m_back.erase(m_back.begin());
  m_nav = target;
}

// the airport database's build shows as a job in the status bar
void user_panel_cai::follow_database_cai()
{
  if (m_database == nullptr)
    return;
  auto& board = mx::util::status_board_instance_cai();
  if (m_database->busy_cai())
  {
    if (m_database_job == 0)
      m_database_job = board.begin_job_cai("Airport database");
    board.job_stage_cai(m_database_job, database_status_line_cai(*m_database));
  }
  else if (m_database_job != 0)
  {
    const bool failed = m_database->status_cai().stage == mx::db::build_stage::failed;
    board.end_job_cai(m_database_job, !failed, failed ? database_status_line_cai(*m_database) : std::string("Airport database ready"));
    m_database_job = 0;
  }
}

void user_panel_cai::ui_draw_cai()
{
  // step 1: follow the flight (a Test fly from the Designer shows here too)
  const auto* runner  = m_flight.runner_cai();
  const bool  running = runner != nullptr;
  if (running)
    m_page = runner->is_finished_cai() ? page::end : page::flying;
  else if (m_page == page::flying || m_page == page::end)
    m_page = page::missions;
  if (running && !m_was_running)
    go_cai(nav::flight);   // a mission started: its page
  if (!running && m_nav == nav::flight)
    m_nav = nav::home;
  m_was_running = running;
  if (locked_cai(m_nav))
    m_nav = nav::flight;
  follow_database_cai();

  // step 2: the status bar's height, then the rail and the page above it
  auto&             board   = mx::util::status_board_instance_cai();
  const auto        view    = board.view_cai();
  const std::string idle    = fmt::format("Ready - Mission-X {}", mx::info::short_version_text_cai());   // build 84: the build is always visible
  const float       bar_h   = status_bar_height_cai(view, true);
  const float       body_h  = std::max(ImGui::GetFrameHeight() * 4.0f, ImGui::GetContentRegionAvail().y - bar_h - ImGui::GetStyle().ItemSpacing.y);
  // build 81 fix1: Map focus: the rail folds to a thin edge (rest the mouse there or click: it
  // shows over the map) and the header is one thin line
  const bool  focus  = m_map_focus && m_nav == nav::map;
  const float font   = ImGui::GetFontSize();
  ImVec2      rail_at = ImGui::GetCursorScreenPos();
  if (focus)
  {
    const auto& pal = theme::palette_cai();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.rail_bg);
    ImGui::BeginChild("##rail_edge", ImVec2(font * k_rail_edge_em, body_h));
    ImGui::InvisibleButton("##rail_edge_button", ImVec2(font * k_rail_edge_em, body_h));
    const bool edge_hovered = ImGui::IsItemHovered();
    const bool edge_clicked = ImGui::IsItemClicked();
    const ImVec2 mid(ImGui::GetItemRectMin().x + font * 0.05f, ImGui::GetItemRectMin().y + body_h * 0.5f - font * 0.5f);
    ImGui::GetWindowDrawList()->AddText(mid, ImGui::GetColorU32(pal.rail_text), ICON_FA_CHEVRON_RIGHT);
    ImGui::EndChild();
    ImGui::PopStyleColor();
    if (edge_hovered)
    {
      if (m_rail_peek_at < 0.0)
        m_rail_peek_at = ImGui::GetTime();
      if (ImGui::GetTime() - m_rail_peek_at > k_rail_peek_sec)
        m_rail_peek = true;
    }
    else
      m_rail_peek_at = -1.0;
    if (edge_clicked)
      m_rail_peek = !m_rail_peek;   // VR: a click
  }
  else
  {
    m_rail_peek = false;
    ui_rail_cai(body_h);
  }
  ImGui::SameLine();
  // fix3: the header is a toolbar that never scrolls; the page scrolls under it
  ImGui::BeginGroup();
  ui_page_header_cai();
  if (!focus)
    ImGui::Separator();
  const float page_h = std::max(ImGui::GetFrameHeight() * 2.0f, body_h - (ImGui::GetCursorPosY() - ImGui::GetStyle().WindowPadding.y));
  if (ImGui::BeginChild("##page", ImVec2(0.0f, page_h), ImGuiChildFlags_None))
  {
    switch (m_nav)
    {
      case nav::flight: ui_flight_page_cai(); break;
      case nav::map:
        if (draw_map)
          draw_map();
        else
          ui_wrapped_text_cai("The map is not available here.");
        break;
      case nav::home: ui_home_cai(); break;
      case nav::missions:
        if (m_page == page::briefing)
          ui_briefing_cai();
        else
          ui_missions_cai();
        break;
      case nav::generate:
        ui_coming_cai("Generate a mission", "Medevac, cargo, oil rig and scenario missions built from the world around you: the next big step. "
                                            "Steps or on the map, with the next leg built while you fly.");
        break;
      case nav::flight_plan:
        ui_coming_cai("Flight plan", "Fetch your SimBrief flight plan (or make your own), choose what each waypoint becomes, and build a mission from it.");
        break;
      case nav::approaches:
        ui_coming_cai("Practice approaches", "Find runways with ILS or VFR approaches around you and fly one, starting on the runway or at a ramp.");
        break;
      case nav::stats: ui_coming_cai("Stats", "Your last flights: scores, landings and legs, and two flights side by side."); break;
      case nav::settings:
        if (m_settings_page != nullptr)
          m_settings_page->ui_draw_cai();
        break;
      case nav::about: ui_about_cai(); break;
    }
  }
  ImGui::EndChild();
  ImGui::EndGroup();
  // fix1: the rail over the map (Map focus); it folds again when the mouse leaves it
  if (focus && m_rail_peek)
  {
    ui_rail_cai(body_h, rail_at);
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const float  width = font * k_rail_width_em;
    if (mouse.x > rail_at.x + width + font || mouse.y < rail_at.y || mouse.y > rail_at.y + body_h)
      m_rail_peek = false;
  }
  ui_status_bar_cai(view, idle, board);
}

void user_panel_cai::ui_rail_cai(float height, std::optional<ImVec2> floating_at)
{
  const auto&  pal    = theme::palette_cai();
  const float  font   = ImGui::GetFontSize();
  const bool   narrow = !floating_at && ImGui::GetContentRegionAvail().x < font * k_rail_narrow_below_em;
  const float  width  = font * (narrow ? k_rail_narrow_width_em : k_rail_width_em);
  const bool   flying = m_flight.runner_cai() != nullptr;
  std::vector<rail_item> items;
  if (flying)
    items.push_back({ nav::flight, ICON_FA_PLANE, "Flight" });
  items.push_back({ nav::home, ICON_FA_HOME, "Home" });
  if (draw_map)
    items.push_back({ nav::map, ICON_FA_MAP_MARKED_ALT, "Map" });   // build 81: also during a flight
  items.push_back({ nav::missions, ICON_FA_IMAGES, "Missions" });
  items.push_back({ nav::generate, ICON_FA_MAGIC, "Generate" });
  items.push_back({ nav::flight_plan, ICON_FA_ROUTE, "Flight plan" });
  items.push_back({ nav::approaches, ICON_FA_PLANE_ARRIVAL, "Approaches" });
  items.push_back({ nav::stats, ICON_FA_CHART_BAR, "Stats" });

  ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.rail_bg);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(font * 0.3f, font * 0.4f));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, font * 0.25f));
  const bool shown = floating_at ? ui_begin_floating_child_cai("##rail_over", *floating_at, ImVec2(width, height), ImGuiChildFlags_AlwaysUseWindowPadding,
                                                               ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoMove)
                                 : ImGui::BeginChild("##rail", ImVec2(width, height), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);
  if (shown)
  {
    const float item_w = ImGui::GetContentRegionAvail().x;
    const float item_h = narrow ? font * 2.3f : font * 3.3f;
    ImDrawList* draw   = ImGui::GetWindowDrawList();
    auto lmbda_item = [&](const char* icon, const char* label, bool active, bool locked, const char* tip) {
      const ImVec2 at      = ImGui::GetCursorScreenPos();
      ImGui::PushID(label);
      bool clicked = false;
      if (locked)
        ImGui::BeginDisabled();
      clicked = ImGui::InvisibleButton("##rail_item", ImVec2(item_w, item_h));
      if (locked)
        ImGui::EndDisabled();
      const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
      ImGui::PopID();
      const ImVec2 end(at.x + item_w, at.y + item_h);
      const bool   overlay = active && std::string_view(label) == "Notes";   // fix3: the notes card is an overlay: green
      if (active)
        draw->AddRectFilled(at, end, ImGui::GetColorU32(overlay ? theme::k_saved : pal.rail_active), font * 0.5f);
      else if (hovered && !locked)
        draw->AddRectFilled(at, end, ImGui::GetColorU32(ImVec4(pal.rail_text.x, pal.rail_text.y, pal.rail_text.z, 0.12f)), font * 0.5f);
      const ImU32  ink       = ImGui::GetColorU32(active ? pal.rail_active_text : locked ? pal.rail_off : pal.rail_text);
      const float  icon_size = font * 1.15f;
      const ImVec2 icon_dim  = ImGui::GetFont()->CalcTextSizeA(icon_size, FLT_MAX, 0.0f, icon);
      const float  icon_y    = narrow ? at.y + (item_h - icon_dim.y) * 0.5f : at.y + font * 0.35f;
      draw->AddText(ImGui::GetFont(), icon_size, ImVec2(at.x + (item_w - icon_dim.x) * 0.5f, icon_y), ink, icon);
      if (!narrow)
      {
        const float  label_size = font * 0.85f;   // fix3: was 0.72
        const ImVec2 label_dim  = ImGui::GetFont()->CalcTextSizeA(label_size, FLT_MAX, 0.0f, label);
        draw->AddText(ImGui::GetFont(), label_size, ImVec2(at.x + std::max(0.0f, (item_w - label_dim.x) * 0.5f), at.y + font * 1.85f), ink, label);
      }
      if (hovered)   // fix3: every item has a tooltip, in a larger font
      {
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase + 3.0f);
        ui_tooltip_cai(locked ? fmt::format("{}: finish or stop the mission first", label).c_str() : tip != nullptr ? tip : label);
        ImGui::PopFont();
      }
      return clicked && !locked;
    };
    for (const auto& item : items)
      if (lmbda_item(item.icon, item.label, m_nav == item.target, locked_cai(item.target), nullptr))
      {
        go_cai(item.target);
        m_rail_peek = false;
      }
    // Notes: the card in this window (not a page)
    if (lmbda_item(ICON_FA_STICKY_NOTE, "Notes", notes_cai().is_open_in_cai(id_cai()), false,
                   notes_cai().is_open_in_cai(id_cai()) ? "Notes: open over this page (click: close them)" : "Notes: open your notes over this page"))
      notes_cai().toggle_in_cai(id_cai());
    if (lmbda_item(ICON_FA_COG, "Settings", m_nav == nav::settings, m_settings_page == nullptr, nullptr))
      go_cai(nav::settings);
    if (lmbda_item(ICON_FA_INFO_CIRCLE, "About", m_nav == nav::about, false, nullptr))
      go_cai(nav::about);

    // build 84: the running build at the rail's foot (small; the full text in the tooltip)
    {
      const float  small_size = font * k_rail_version_scale;
      const std::string lines = narrow ? fmt::format("b{}{}", mx::info::k_build, mx::info::k_fix > 0 ? fmt::format(".{}", mx::info::k_fix) : std::string{})
                                       : fmt::format("v{}\nbuild {}{}", mx::info::k_version, mx::info::k_build,
                                                     mx::info::k_fix > 0 ? fmt::format("\nfix {}", mx::info::k_fix) : std::string{});
      const ImVec2 text_dim = ImGui::GetFont()->CalcTextSizeA(small_size, FLT_MAX, 0.0f, lines.c_str());
      const float  bottom   = ImGui::GetWindowPos().y + ImGui::GetWindowSize().y - ImGui::GetStyle().WindowPadding.y;
      const float  top      = std::max(ImGui::GetCursorScreenPos().y, bottom - text_dim.y);
      const ImVec2 at(ImGui::GetWindowPos().x + std::max(0.0f, (ImGui::GetWindowSize().x - text_dim.x) * 0.5f), top);
      draw->AddText(ImGui::GetFont(), small_size, at, ImGui::GetColorU32(pal.rail_off), lines.c_str());
      if (ImGui::IsMouseHoveringRect(at, ImVec2(at.x + text_dim.x, at.y + text_dim.y)) && ImGui::IsWindowHovered())
        ui_tooltip_cai(fmt::format("Mission-X {}", mx::info::version_text_cai()).c_str());
    }
  }
  ImGui::EndChild();
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor();
}

void user_panel_cai::ui_page_header_cai()
{
  // fix1: the Map page: Map focus on / off
  if (m_nav == nav::map)
  {
    if (ImGui::Button(m_map_focus ? ICON_FA_COMPRESS "##map_focus" : ICON_FA_EXPAND "##map_focus"))
    {
      m_map_focus = !m_map_focus;
      LOG_DEBUG("ui: map focus {}", m_map_focus ? "on" : "off");
    }
    if (ImGui::IsItemHovered())
      ui_tooltip_cai(m_map_focus ? "Back to the normal page (the rail and the header)"
                                 : "Map focus: the map gets almost the whole window; the rail folds to the left edge (rest the mouse there or click)");
    ImGui::SameLine();
    if (m_map_focus)
    {
      ImGui::AlignTextToFramePadding();
      ImGui::TextDisabled("Map");
      return;   // one thin line
    }
  }
  if (m_nav != nav::home)
  {
    if (ui_button_cai(ICON_FA_ARROW_LEFT " Back"))
    {
      nav target = nav::home;
      while (!m_back.empty())
      {
        target = m_back.back();
        m_back.pop_back();
        if (!locked_cai(target) && target != m_nav && (target != nav::flight || m_flight.runner_cai() != nullptr))
          break;
        target = nav::home;
      }
      m_nav = target;
    }
    ImGui::SameLine();
  }
  ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase + 4.0f);
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(nav_title_cai(m_nav));
  ImGui::PopFont();
  // fix1: the clock and Reset keep the minimize button's corner free (ui_top_right_reserve_cai)
  // fix4: SameLine(x) counts from the group's start (after the rail): place it with SetCursorPosX
  // (window-local) on the same line, from the window's own right edge
  const float clock_w = ui_clock_text_cai(true);
  const float reset_w = reset_window ? ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x : 0.0f;
  const float right   = ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x;
  ImGui::SameLine();
  ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), right - clock_w - reset_w - ui_top_right_reserve_cai()));
  ImGui::AlignTextToFramePadding();
  ui_clock_text_cai();
  if (reset_window)
  {
    ImGui::SameLine();
    // build 81: the button switches between the two sizes (Normal and Smaller, Settings >
    // Appearance) and puts the window there, centred; the icon shows where it goes
    const bool smaller = m_settings.main_window_size == "smaller";
    if (ImGui::Button(smaller ? ICON_FA_EXPAND_ARROWS_ALT "##size_toggle" : ICON_FA_COMPRESS_ARROWS_ALT "##size_toggle", ImVec2(ImGui::GetFrameHeight(), 0.0f)))
    {
      m_settings.main_window_size = smaller ? "normal" : "smaller";
      LOG_INFO("ui: Mission-X window size: {}", m_settings.main_window_size);
      reset_window();
    }
    if (ImGui::IsItemHovered())
      ui_tooltip_cai(smaller ? "Normal size (centred)" : "Smaller size: two thirds (centred)");
  }
  ImGui::Spacing();
}

void user_panel_cai::ui_home_cai()
{
  const auto& pal  = theme::palette_cai();
  const float font = ImGui::GetFontSize();
  // the running mission: a banner back to it
  if (const auto* runner = m_flight.runner_cai())
  {
    const std::string title = fmt::format("Continue: {}", runner->mission_cai().info.title);
    const std::string line  = runner->is_finished_cai() ? std::string("The mission ended: see the result") : std::string("A mission is running");
    if (ui_tile_cai("##continue", ICON_FA_PLAY, title.c_str(), line.c_str(), pal.banner_bg, pal.banner_text,
                    ImVec2(ImGui::GetContentRegionAvail().x, font * 4.8f)))
      go_cai(nav::flight);
  }
  if (!m_listed)
    refresh_cai();
  const int   columns = ImGui::GetContentRegionAvail().x > font * 34.0f ? 3 : 2;
  const float gap     = ImGui::GetStyle().ItemSpacing.x;
  const float tile_w  = (ImGui::GetContentRegionAvail().x - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns);
  const ImVec2 size(tile_w, font * k_tile_height_em);
  const std::string missions = fmt::format("{} missions in your missions folder", m_list.size());
  struct tile
  {
    const char* id;
    const char* icon;
    const char* title;
    std::string text;
    nav         target;
    bool        primary;
    bool        later;
  };
  const tile tiles[] = {
    { "##t_generate", ICON_FA_MAGIC, "Generate a mission", "Coming next: missions built from the world around you", nav::generate, true, false },
    { "##t_missions", ICON_FA_IMAGES, "Load a mission", missions, nav::missions, false, false },
    { "##t_plan", ICON_FA_ROUTE, "Flight plan", "From SimBrief, or your own (coming)", nav::flight_plan, false, false },
    { "##t_approaches", ICON_FA_PLANE_ARRIVAL, "Practice approaches", "ILS and VFR near you (coming)", nav::approaches, false, false },
    { "##t_stats", ICON_FA_CHART_BAR, "Stats", "Scores and landings (coming)", nav::stats, false, false },
    { "##t_templates", ICON_FA_COPY, "Templates", "Shared mission templates: later", nav::home, false, true },
  };
  int column = 0;
  for (const auto& item : tiles)
  {
    if (column > 0)
      ImGui::SameLine();
    const bool   locked = locked_cai(item.target);
    const ImVec4 bg     = item.primary ? pal.primary_tile : pal.card_bg;
    const ImVec4 fg     = item.later || locked ? theme::k_text_dim : item.primary ? pal.primary_tile_text : pal.card_text;
    if (ui_tile_cai(item.id, item.icon, item.title, item.text.c_str(), bg, fg, size, item.later) && !item.later)
      go_cai(item.target);
    if (locked && ImGui::IsItemHovered())
      ui_tooltip_cai("Finish or stop the mission first");
    column = (column + 1) % columns;
  }
}

void user_panel_cai::ui_flight_page_cai()
{
  const auto* runner = m_flight.runner_cai();
  if (runner == nullptr)
  {
    ui_wrapped_text_cai("No mission is being flown.");
    return;
  }
  if (runner->is_finished_cai())
  {
    ui_end_cai();
    if (m_flight.runner_cai() == nullptr)
      m_nav = nav::missions;
    return;
  }
  if (!draw_deck)
  {
    ui_flying_cai();
    return;
  }
  // build 80 fix1: the deck lives here while this window is open (monitor and VR); the small
  // deck window takes over when this window is closed
  const auto& pal = theme::palette_cai();
  ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.deck_bg);
  ImGui::PushStyleColor(ImGuiCol_Text, pal.deck_text);
  ImGui::PushStyleColor(ImGuiCol_TextDisabled, pal.deck_dim);
  if (ImGui::BeginChild("##deck_page", ImVec2(0.0f, 0.0f), ImGuiChildFlags_AlwaysUseWindowPadding))
    draw_deck(ui_in_vr_cai());
  ImGui::EndChild();
  ImGui::PopStyleColor(3);
}

void user_panel_cai::ui_coming_cai(const char* title, const char* text)
{
  const auto& pal = theme::palette_cai();
  ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.card_bg);
  ImGui::PushStyleColor(ImGuiCol_Text, pal.card_text);
  if (ImGui::BeginChild("##coming", ImVec2(0.0f, 0.0f), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding))
  {
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase + 2.0f);
    ImGui::TextUnformatted(title);
    ImGui::PopFont();
    ImGui::TextWrapped("%s", text);
    ImGui::Spacing();
    ImGui::TextColored(theme::k_text_dim, "Coming in a later build. See the design in the roadmap.");
  }
  ImGui::EndChild();
  ImGui::PopStyleColor(2);
}

void user_panel_cai::ui_about_cai()
{
  const auto& pal = theme::palette_cai();
  ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.banner_bg);
  ImGui::PushStyleColor(ImGuiCol_Text, pal.banner_text);
  if (ImGui::BeginChild("##about_head", ImVec2(0.0f, 0.0f), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding))
  {
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase + 8.0f);
    ImGui::TextUnformatted("Mission-X");
    ImGui::PopFont();
    ImGui::TextUnformatted(mx::info::version_text_cai().c_str());
    ImGui::TextUnformatted("by Snagar.Dev");
  }
  ImGui::EndChild();
  ImGui::PopStyleColor(2);

  const std::string internet = mx::about::internet_text_cai();
  const std::string log_file = mx::util::to_utf8_cai(mx::log::log_file_path_cai());
  const bool        pro      = mx::activation::has_feature_cai(mx::activation::feature::designer);
  ImGui::Text("Pro features: %s", pro ? "active" : "not active");
  ImGui::Text("Internet: %s", internet.c_str());
  ImGui::TextWrapped("Log file: %s", log_file.c_str());
  if (ui_button_cai(ICON_FA_COPY " Copy for a bug report"))
  {
    const std::string report = fmt::format("{}\nPro features: {}\nInternet: {}\nTheme: {}\n", mx::info::version_text_cai(), pro ? "active" : "not active",
                                           internet, theme::theme_key_cai());
    copy_cai(report);
    mx::util::status_board_instance_cai().info_cai("Copied the version details for a bug report");
  }

  ImGui::Spacing();
  ImGui::TextUnformatted("Made with");
  // fix1: in groups; "used for" under the name; fixed columns so nothing wraps letter by letter
  struct group
  {
    const char*                          title;
    std::vector<mx::about::library_info> items;
  };
  std::vector<group> groups = {
    { "Plugin and windows",
      { { "X-Plane SDK", "4", "X-Plane SDK", "the plugin" },
        { "Dear ImGui", IMGUI_VERSION, "MIT", "every window" },
        { "ImgWindow", "2.7", "BSD style", "X-Plane windows" },
        { "ImGee TimedTooltip, Markdown", "ImgWindow 2.7", "BSD 3-Clause", "tooltips, notes" } } },
    { "Internet", {} },
    { "Data and files", {} },
    { "Text and log", {} },
    { "Fonts and icons", { { "Noto Sans", "—", "SIL OFL 1.1", "text" }, { "Font Awesome 5 Free", "5", "OFL 1.1 / MIT", "icons" } } },
    { "Map and data sources",
      { { "Natural Earth", "—", "public domain", "the world map" },
        { "X-Plane's own data", "—", "Laminar Research", "airports, navaids, scenery" },
        { "Your Custom Data (Navigraph)", "—", "your licence", "procedures and plates: read only, never shipped" },
        { "aviationweather.gov", "—", "public (NOAA)", "METAR (when on)" } } },
  };
  for (auto& library : mx::about::core_libraries_cai())
  {
    const std::string& name = library.name;
    const bool         web  = name == "libcurl" || name == "zlib" || library.used_for.find("HTTPS") != std::string::npos;
    const int          slot = web ? 1 : name == "fmt" || name == "loguru" ? 3 : 2;
    groups[static_cast<std::size_t>(slot)].items.push_back(std::move(library));
  }
  const float font = ImGui::GetFontSize();
  if (ImGui::BeginTable("##libraries", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingFixedFit))
  {
    ImGui::TableSetupColumn("Library", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("Version", ImGuiTableColumnFlags_WidthFixed, font * 7.0f);
    ImGui::TableSetupColumn("Licence", ImGuiTableColumnFlags_WidthFixed, font * 9.5f);
    ImGui::TableHeadersRow();
    for (const auto& item : groups)
    {
      if (item.items.empty())
        continue;
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::TextColored(theme::k_button, "%s", item.title);
      for (const auto& library : item.items)
      {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::Indent(font * 0.6f);
        ImGui::TextUnformatted(library.name.c_str());
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase - 2.0f);
        ImGui::TextColored(theme::k_text_dim, "%s", library.used_for.c_str());
        ImGui::PopFont();
        ImGui::Unindent(font * 0.6f);
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(library.version.c_str());
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(library.licence.c_str());
      }
    }
    ImGui::EndTable();
  }
}

void user_panel_cai::ui_missions_cai()
{
  if (!m_listed)
    refresh_cai();
  ImGui::TextColored(theme::k_text_dim, "%s", mx::util::to_utf8_cai(missions_folder_cai()).c_str());
  if (ui_button_cai(ICON_FA_SYNC_ALT " Refresh", big_cai(110)))
    refresh_cai();

  ImGui::BeginChild("##list", ImVec2(0, 0), ImGuiChildFlags_Borders);
  if (m_list.empty())
    ui_wrapped_text_cai("No missions here yet. Missions are folders with mission/<folder name>.json in the missions folder (see Settings).");
  for (const auto& e : m_list)
  {
    ImGui::PushID(mx::util::to_utf8_cai(e.file).c_str());
    const std::string label = e.readable ? fmt::format("{}\n{} legs   {}", e.title.empty() ? e.name : e.title, e.legs, e.name)
                                         : e.name + "\n(cannot be read)";
    if (ImGui::Selectable(label.c_str(), false, ImGuiSelectableFlags_None, ImVec2(0, ImGui::GetTextLineHeightWithSpacing() * 2.2f)) && e.readable)
      open_cai(e.file);
    ImGui::Separator();
    ImGui::PopID();
  }
  ImGui::EndChild();
}

void user_panel_cai::ui_briefing_cai()
{
  if (!m_loaded)
  {
    m_page = page::missions;
    return;
  }
  const auto& m      = m_loaded->data;
  const auto& report = m_loaded->report;

  if (ui_button_cai(ICON_FA_ARROW_LEFT " Missions", big_cai(110)))
  {
    m_page = page::missions;
    return;
  }

  ImGui::BeginChild("##brief", ImVec2(0, -(big_cai(0).y + ImGui::GetStyle().ItemSpacing.y * 2)), ImGuiChildFlags_None);
  ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase + 5.0f);
  ImGui::TextWrapped("%s", m.info.title.c_str());
  ImGui::PopFont();

  // step 1: facts
  ui_fact_cai("Written by", m.info.written_by);
  ui_fact_cai("Plane", m.info.plane_type);
  ui_fact_cai("Difficulty", m.info.difficulty);
  ui_fact_cai("Time", m.info.estimate_time);
  ui_fact_cai("Weather", m.info.weather_notes);
  ui_fact_cai("Scenery", m.info.scenery_notes);
  std::string start = m.start.icao.value_or("");
  if (m.start.name)
    start += (start.empty() ? "" : "  ") + *m.start.name;
  start += fmt::format("  ({:.4f}, {:.4f})", m.start.lat, m.start.lon);
  ui_fact_cai("Start", start);
  ImGui::Text("%zu legs", m.flight_plan.legs.size());

  // step 2: the briefing text
  if (m.briefer)
  {
    ui_separator_help_cai("Briefing", nullptr, true);
    ImGui::PushFont(nullptr, theme::help_font_size_cai());
    ui_wrapped_text_cai(text_of_cai(m.briefer->text));
    ImGui::PopFont();
  }

  // step 3: problems (errors stop the start; "to fill in" notes are for the designer only)
  if (report.error_count() + report.warning_count() > 0)
  {
    ui_separator_help_cai("Problems", nullptr, true);
    for (const auto& r : report.results)
    {
      if (r.level == mm::io::severity::info)
        continue;
      const bool err = r.level == mm::io::severity::error;
      ImGui::TextColored(err ? theme::k_error_text : theme::k_warn_text, "%s %s  %s", err ? ICON_FA_TIMES_CIRCLE : ICON_FA_EXCLAMATION_TRIANGLE,
                         r.path.c_str(), r.text.c_str());
    }
  }
  // step 3b: checkpoints of this mission
  if (!m_saves_folder.empty())
  {
    if (!m_saves_listed)
    {
      m_saves        = mx::engine::list_checkpoints_cai(m_saves_folder, m.info.id);
      m_saves_listed = true;
    }
    if (!m_saves.empty())
    {
      ui_separator_help_cai("Checkpoints", nullptr, true);
      for (const auto& e : m_saves)
      {
        ImGui::PushID(mx::util::to_utf8_cai(e.file).c_str());
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%s   %d min   %s", e.saved_at.c_str(), static_cast<int>(e.elapsed_sec / 60), e.active_leg.c_str());
        ImGui::SameLine();
        if (ui_button_cai(ICON_FA_PLAY " Go on from here", ImVec2(0, 0), !report.has_errors()))
        {
          mx::engine::checkpoint_file c;
          std::string                 error;
          if (mx::engine::load_checkpoint_cai(e.file, c, error))
            m_flight.restore_cai(m, m_file, c, m_datarefs);
          else
            m_note = "Could not read the checkpoint: " + error;
        }
        ImGui::PopID();
      }
    }
  }

  if (!m_note.empty())
    ui_wrapped_text_cai(m_note);
  ImGui::EndChild();

  // step 4: buttons
  if (ui_button_cai(ICON_FA_PLANE " Move the plane to the start", big_cai(230)))
  {
    // fix4: already there (k_start_close_m or closer): no move
    const auto   plane    = m_sim.plane_cai();
    const double distance = mx::engine::distance_m_cai({ plane.lat, plane.lon }, { m.start.lat, m.start.lon });
    auto&        board    = mx::util::status_board_instance_cai();
    if (distance <= k_start_close_m)
    {
      m_note = fmt::format("The plane is already at the start ({:.0f} m away): not moved.", distance);
      board.info_cai(m_note);
      LOG_INFO("mission: start: the plane is {:.1f} m from the start: not moved", distance);
    }
    else
    {
      std::optional<double> elev;
      if (m.start.elev_ft)
        elev = *m.start.elev_ft * 0.3048;
      bool ok = m_sim.place_plane_cai(m.start.lat, m.start.lon, elev, m.start.heading_deg.value_or(0.0), elev ? 60.0 : 0.0);
      if (!ok && m.start.icao)
        ok = m_sim.place_at_airport_cai(*m.start.icao);
      m_note = ok ? "The plane was moved to the start." : "Could not move the plane there (the scenery is not loaded): fly closer or set the start's elevation.";
      board.post_cai(ok ? mx::util::status_kind::info : mx::util::status_kind::warning, fmt::format("{} ({:.1f} km away)", m_note, distance / 1000.0));
      LOG_INFO("mission: start: move the plane {:.0f} m: {}", distance, ok ? "done" : "failed");
    }
  }
  ImGui::SameLine();
  const bool can_start = !report.has_errors() && m_sim.is_ready_cai();   // not before X-Plane loaded the world
  if (ui_color_button_cai(ICON_FA_PLAY " Start the mission", big_cai(200), theme::k_saved, can_start))
  {
    if (before_mission_use)
      before_mission_use();
    m_flight.start_cai(m, mx::mission::io::pack_folder_cai(m_file), false, m_file);
    mx::util::status_board_instance_cai().info_cai(fmt::format("Mission started: {}", m.info.title));   // fix4
  }
  if (!can_start)
  {
    ImGui::SameLine();
    ImGui::TextColored(theme::k_error_text, "Errors: open it in the Designer.");
  }
}

void user_panel_cai::ui_flying_cai()
{
  auto* r = m_flight.runner_cai();
  if (r == nullptr)
    return;
  ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase + 5.0f);
  ImGui::TextWrapped("%s", r->mission_cai().info.title.c_str());
  ImGui::PopFont();
  if (const auto* ls = r->active_leg_cai())
  {
    const mm::leg* def = nullptr;
    for (const auto& l : r->mission_cai().flight_plan.legs)
      if (l.id == ls->id)
        def = &l;
    ImGui::Text("Now: %s", def != nullptr && def->title ? def->title->c_str() : ls->id.c_str());
    int done = 0;
    for (const auto& ts : ls->tasks)
      done += ts.state == mx::engine::task_state::done ? 1 : 0;
    ImGui::Text("%d of %zu tasks done", done, ls->tasks.size());
  }
  ui_wrapped_text_cai("Tasks and messages are in the Mission window.");
  if (ui_color_button_cai(ICON_FA_STOP " Stop the mission", big_cai(180), theme::k_error))
    m_flight.stop_cai();
}

void user_panel_cai::ui_end_cai()
{
  auto* r = m_flight.runner_cai();
  if (r == nullptr)
    return;
  const bool ok = r->state_cai() == mx::engine::run_state::success;
  ui_status_strip_cai(ok ? ICON_FA_CHECK "  Mission complete" : ICON_FA_TIMES "  Mission " + std::string(mx::engine::run_state_name_cai(r->state_cai())),
                      ok ? theme::k_saved : theme::k_error, theme::k_text_on_color);

  const auto& em = r->mission_cai().end_mission;
  if (em)
  {
    const auto& screen = ok ? em->success : em->fail;
    if (screen && screen->text)
    {
      ImGui::PushFont(nullptr, theme::help_font_size_cai());
      ui_wrapped_text_cai(text_of_cai(*screen->text));
      ImGui::PopFont();
    }
  }
  ImGui::Text("Time: %d min %d s", static_cast<int>(r->elapsed_sec_cai()) / 60, static_cast<int>(r->elapsed_sec_cai()) % 60);
  if (r->score_cai().used)
    ImGui::Text("Score: %.0f%%", r->score_cai().percent);

  if (ui_button_cai(ICON_FA_ARROW_LEFT " Back to the missions", big_cai(200)))
  {
    m_flight.clear_cai();
    m_page = page::missions;
  }
}


} // namespace mx::ui
