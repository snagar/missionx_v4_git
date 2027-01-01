// =====================================================================================
// ui/user/user_panel.cpp
// Developer: Snagar.Dev
//
// Role:
//   The pilot's window (see user_panel.hpp).
// =====================================================================================

#include "core/mission/io/paths.hpp"
#include "ui/flight/flight_panel.hpp"
#include "ui/user/user_panel.hpp"

#include <ctime>

#include "core/flightplan/plan_advanced.hpp"
#include "ui/common/advanced_panel.hpp"
#include "core/flightplan/plan_mission.hpp"
#include "ui/user/flight_plan_page.hpp"

#include "core/engine/plane_move.hpp"
#include "core/map/map_cues.hpp"

#include <algorithm>
#include <memory>
#include <numbers>
#include <set>
#include <chrono>
#include <cfloat>
#include <cmath>
#include <cctype>
#include <string_view>

#include "core/db/xp_db_service.hpp"

#include <fstream>
#include <sstream>

#include <IconsFontAwesome5.h>
#include <fmt/format.h>
#include <random>
#include <imgui.h>
#include <imgui_internal.h>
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
#include "ui/common/designer_access.hpp"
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
  const auto started = std::chrono::steady_clock::now();
  m_list             = mx::designer::list_missions_cai(missions_folder_cai());
  m_listed           = true;
  // build 90: the "Saved" flag: a checkpoint of the mission is in the saves folder
  if (!m_saves_folder.empty())
  {
    std::set<std::string> saved;
    for (const auto& checkpoint : mx::engine::list_checkpoints_cai(m_saves_folder, ""))
      saved.insert(checkpoint.mission_id);
    for (auto& entry : m_list)
      entry.has_save = saved.count(entry.id) > 0;
  }
  // build 93: the mission just generated first (marked "new" for this visit)
  if (!m_new_mission_file.empty())
  {
    const auto found = std::find_if(m_list.begin(), m_list.end(), [&](const auto& entry) { return entry.file == m_new_mission_file; });
    if (found != m_list.end())
      std::rotate(m_list.begin(), found, std::next(found));
  }
  if (!m_file.empty())   // the open mission's row again (a checkpoint may have been saved)
    m_entry = mx::designer::read_mission_entry_cai(m_file);
  LOG_INFO("user: {} missions read from {} in {:.0f} ms", m_list.size(), mx::util::to_utf8_cai(missions_folder_cai()),
           std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count());
}

void user_panel_cai::open_cai(const std::filesystem::path& file)
{
  m_file   = file;
  m_loaded = mx::mission::io::load_mission_cai(file, m_checker, m_finder);
  m_entry  = mx::designer::read_mission_entry_cai(file);   // build 90: the route and picture
  m_open_tile.clear();
  m_show_route = false;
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
constexpr float k_rail_running_outline_px = 1.5f;
// build 102: the room between the clock and Settings / About
float font_spacer_cai()
{
  return ImGui::GetFontSize() * 0.9f;
}

// build 102: the header's timer chip: its icon and time on its colour (the words in the tooltip)
void ui_timer_chip_cai(const mx::engine::mission_runner_cai::running_timer& timer)
{
  const std::string label = fmt::format("{} {}##header_timer", timer_icon_cai(timer.kind), timer_clock_cai(timer));
  ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
  ui_color_button_cai(label.c_str(), ImVec2(0, 0), timer_colour_cai(timer));
  ImGui::PopStyleColor();
  if (ImGui::IsItemHovered())
    ui_tooltip_cai(timer_text_cai(timer).c_str());
}

constexpr double k_save_delete_arm_sec = 4.0;   // 102 fix1: a checkpoint's Delete needs a second click within this
constexpr const char* k_cheat_word = "shadow";   // build 101: the cheat code (About: the "X")
constexpr float k_header_pad_part        = 0.6f;   // 98 fix1: the header's buttons: this part of the normal vertical padding
constexpr float k_header_title_plus_px   = 2.0f;   // 98 fix1: the page title, larger than the text by this   // 97 fix9: "Flight" outlined in green while a mission runs
constexpr float k_rail_narrow_below_em = 64.0f;   // 108 fix8: a window narrower than this: icons only (was 30)
constexpr float k_rail_narrow_height_em = 36.0f;  // 108 fix8: a rail shorter than this (a short window): icons only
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

// build 86 fix3: a square button (the frame height) with its icon exactly in the middle
bool ui_centered_icon_button_cai(const char* id, const char* icon)
{
  const float side    = ImGui::GetFrameHeight();
  const bool  clicked = ImGui::Button(id, ImVec2(side, side));
  const ImVec2 rect_min = ImGui::GetItemRectMin();
  const ImVec2 rect_max = ImGui::GetItemRectMax();
  const ImVec2 glyph    = ImGui::CalcTextSize(icon);
  ImGui::GetWindowDrawList()->AddText(ImVec2(std::floor((rect_min.x + rect_max.x - glyph.x) * 0.5f), std::floor((rect_min.y + rect_max.y - glyph.y) * 0.5f)),
                                      ImGui::GetColorU32(theme::k_text_on_color), icon);   // 102 fix1: white on the button colour
  return clicked;
}

// a big tile: a coloured card with an icon, a title and a line of text; true when clicked
// build 88: the tile's parts, measured (the title may wrap; the text goes below it)
constexpr float k_tile_icon_em  = 1.5f;
constexpr float k_tile_title_em = 1.1f;
constexpr float k_tile_text_em  = 0.85f;
constexpr float k_tile_pad_em   = 0.8f;
constexpr float k_tile_gap_em   = 0.35f;
constexpr float k_locked_alpha  = 0.38f;   // build 88: a locked tile is faded and shows a lock

float tile_height_cai(const char* title, const char* text, float width, bool icon_beside = false)
{
  const float font  = ImGui::GetFontSize();
  const float pad   = font * k_tile_pad_em;
  const float inner = std::max(font * 4.0f, width - pad * 2.0f - (icon_beside ? font * (k_tile_icon_em + 0.8f) : 0.0f));
  const float title_h = ImGui::GetFont()->CalcTextSizeA(font * k_tile_title_em, FLT_MAX, inner, title).y;
  const float text_h  = text != nullptr && *text != 0 ? ImGui::GetFont()->CalcTextSizeA(font * k_tile_text_em, FLT_MAX, inner, text).y : 0.0f;
  const float icon_h  = icon_beside ? 0.0f : font * k_tile_icon_em + font * k_tile_gap_em;
  return pad * 2.0f + icon_h + title_h + font * k_tile_gap_em + text_h;
}

bool ui_tile_cai(const char* id, const char* icon, const char* title, const char* text, const ImVec4& bg, const ImVec4& fg, ImVec2 size,
                 bool dashed = false, bool locked = false, bool icon_beside = false)
{
  const ImVec2 at      = ImGui::GetCursorScreenPos();
  const bool   clicked = ImGui::InvisibleButton(id, size);
  const bool   hovered = ImGui::IsItemHovered() && !locked;
  ImDrawList*  draw    = ImGui::GetWindowDrawList();
  const float  font    = ImGui::GetFontSize();
  const float  pad     = font * k_tile_pad_em;
  ImVec4       fill    = bg;
  if (hovered)
    fill = ImVec4(std::min(1.0f, bg.x + 0.06f), std::min(1.0f, bg.y + 0.06f), std::min(1.0f, bg.z + 0.06f), bg.w);
  if (locked)
    fill.w *= k_locked_alpha;
  const ImVec2 end(at.x + size.x, at.y + size.y);
  if (dashed || locked)
    draw->AddRect(at, end, ImGui::GetColorU32(theme::k_button_off), font * 0.6f, 0, 1.5f);
  if (!dashed)
    draw->AddRectFilled(at, end, ImGui::GetColorU32(fill), font * 0.6f);
  ImVec4 ink_colour = fg;
  if (locked)
    ink_colour.w *= 0.55f;
  const ImU32 ink = ImGui::GetColorU32(ink_colour);
  // build 86 fix1: everything stays inside the tile; build 88: the text follows the title's height
  draw->PushClipRect(at, end, true);
  const float text_x = at.x + pad + (icon_beside ? font * (k_tile_icon_em + 0.8f) : 0.0f);
  const float inner  = std::max(font * 4.0f, end.x - pad - text_x);
  float       line_y = at.y + pad;
  draw->AddText(ImGui::GetFont(), font * k_tile_icon_em, ImVec2(at.x + pad, at.y + pad), ink, icon);
  if (!icon_beside)
    line_y += font * k_tile_icon_em + font * k_tile_gap_em;
  draw->AddText(ImGui::GetFont(), font * k_tile_title_em, ImVec2(text_x, line_y), ink, title, nullptr, inner);
  line_y += ImGui::GetFont()->CalcTextSizeA(font * k_tile_title_em, FLT_MAX, inner, title).y + font * k_tile_gap_em;
  if (text != nullptr)
    draw->AddText(ImGui::GetFont(), font * k_tile_text_em, ImVec2(text_x, line_y), ink, text, nullptr, inner);
  // build 88: a lock at the top right of a locked tile
  if (locked)
  {
    const ImVec2 lock_dim = ImGui::GetFont()->CalcTextSizeA(font * 1.1f, FLT_MAX, 0.0f, ICON_FA_LOCK);
    draw->AddText(ImGui::GetFont(), font * 1.1f, ImVec2(end.x - pad - lock_dim.x, at.y + pad), ImGui::GetColorU32(fg), ICON_FA_LOCK);
  }
  draw->PopClipRect();
  return clicked && !locked;
}
// build 89: a file's path inside the missions folder ("random/mission/generated.json"); the full
// path when it is elsewhere
std::string in_missions_text_cai(const std::filesystem::path& file, const std::filesystem::path& missions)
{
  std::error_code error;
  const auto      inside = std::filesystem::relative(file, missions, error);
  if (error || inside.empty() || *inside.begin() == std::filesystem::path(".."))
    return mx::util::to_utf8_cai(file);
  return mx::util::to_utf8_cai(inside);
}
} // namespace

ImVec2 user_panel_cai::default_pixels_cai(ImVec2 screen, float scale) const
{
  return window_pixels_cai(screen, scale, m_settings.main_window_size == "smaller");
}

ImVec2 user_panel_cai::window_pixels_cai(ImVec2 screen, float scale, bool smaller) const
{
  // a part of the screen, within the limits (never the whole screen), x the text scale
  const float width  = std::clamp(screen.x * k_main_screen_part_x, k_main_min_width * scale, std::max(k_main_min_width * scale, std::min(k_main_max_width * scale, screen.x * 0.95f)));
  const float height = std::clamp(screen.y * k_main_screen_part_y, k_main_min_height * scale, std::max(k_main_min_height * scale, std::min(k_main_max_height * scale, screen.y * 0.95f)));
  if (smaller)
    return ImVec2(std::max(min_size_cai().x * scale, width * k_main_smaller_part), std::max(min_size_cai().y * scale, height * k_main_smaller_part));
  return ImVec2(width, height);
}

bool user_panel_cai::locked_cai(nav target) const
{
  const auto* runner = m_flight.runner_cai();
  if (runner == nullptr || runner->is_finished_cai())
    return false;
  // 103: the Flight plan page stays open in flight (it locks its own New / Load / Save)
  return target == nav::missions || target == nav::generate || target == nav::approaches;
}

void user_panel_cai::go_cai(nav target)
{
  // 88 fix2: the missions are read again each time "Missions" is opened (also when it is open)
  if (target == nav::missions && !locked_cai(target))
    m_listed = false;
  if (target == m_nav || locked_cai(target))
    return;
  m_back.push_back(m_nav);
  if (static_cast<int>(m_back.size()) > k_back_history_max)
    m_back.erase(m_back.begin());
  m_nav            = target;
  m_nav_by_button  = true;   // build 94 (Esc rule B): a button on a page; the rail and a started mission set it false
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
  {
    go_cai(nav::flight);   // a mission started: its page
    m_nav_by_button = false;   // build 94: a top-level page (Esc hides)
  }
  if (!running && m_nav == nav::flight)
    m_nav = nav::home;
  m_was_running = running;
  if (locked_cai(m_nav))
    m_nav = nav::flight;
  follow_database_cai();

  // build 93: Esc takes one step back (esc_cai): X-Plane's key sniffer calls it (the key never
  // reaches ImGui, so a text field keeps what was typed); a host without one (the test app):
  // Esc seen here while the window has the keyboard. The step runs here, inside the frame.
  if (!esc_from_host && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && ImGui::IsKeyPressed(ImGuiKey_Escape, false))
  {
    // ImGui has already ended the typing (and closed a popup) for this key: nothing more then
    if (!m_text_active && !m_popup_open && esc_cai() == esc_result::hide && hide_window)
      hide_window();
  }
  switch (m_esc_pending)
  {
    case esc_step::end_typing: ImGui::ClearActiveID(); break;   // the field keeps its text (ImGui never saw the Esc)
    case esc_step::close_popup:
    {
      ImGuiContext& context = *ImGui::GetCurrentContext();
      if (context.OpenPopupStack.Size > 0)
        ImGui::ClosePopupToLevel(context.OpenPopupStack.Size - 1, true);
      break;
    }
    case esc_step::none: break;
  }
  m_esc_pending   = esc_step::none;
  m_text_active   = ImGui::GetIO().WantTextInput;
  m_popup_open    = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
  m_keyboard_busy = m_text_active || m_popup_open;

  // step 2: the status bar's height, then the rail and the page above it
  auto&             board   = mx::util::status_board_instance_cai();
  const auto        view    = board.view_cai();
  const std::string idle    = fmt::format("Ready - Mission-X {}", mx::info::short_version_text_cai());   // build 84: the build is always visible
  const float       bar_h   = status_bar_height_cai(view, true);
  const float       body_h  = std::max(ImGui::GetFrameHeight() * 4.0f, ImGui::GetContentRegionAvail().y - bar_h - ImGui::GetStyle().ItemSpacing.y);
  // build 81 fix1: Map focus: the rail folds to a thin edge (rest the mouse there or click: it
  // shows over the map) and the header is one thin line
  const bool  focus  = m_map_focus && m_nav == nav::map;
  // 105: the Flight plan page's full screen map folds the rail too (the header stays)
  const bool  fold   = focus || (m_nav == nav::flight_plan && m_flight_plan_page != nullptr && m_flight_plan_page->full_screen_cai());
  const float font   = ImGui::GetFontSize();
  ImVec2      rail_at = ImGui::GetCursorScreenPos();
  if (fold)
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
        if (m_flight_plan_page != nullptr && draw_map)
          ui_map_plan_row_cai();   // 104: Route planning on / off
        if (m_flight_plan_page != nullptr && m_settings.plan_on_map_page)
        {
          if (ImGui::BeginChild("##map_plan", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
            m_flight_plan_page->ui_draw_map_only_cai();
          ImGui::EndChild();
        }
        else if (draw_map)
          draw_map();
        else
          ui_wrapped_text_cai("The map is not available here.");
        break;
      case nav::home: ui_home_cai(); break;
      case nav::missions: ui_missions_cai(); break;   // build 90: it picks one or two panes
      case nav::generate: ui_generate_cai(); break;   // build 85
      case nav::flight_plan:   // 103
        if (m_flight_plan_page != nullptr)
          m_flight_plan_page->ui_draw_cai();
        else
          ui_coming_cai("Flight plan", "Make your flight plan (or fetch it from SimBrief) and build a mission from it.");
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
  if (fold && m_rail_peek)
  {
    ui_rail_cai(body_h, rail_at);
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const float  width = font * k_rail_width_em;
    if (mouse.x > rail_at.x + width + font || mouse.y < rail_at.y || mouse.y > rail_at.y + body_h)
      m_rail_peek = false;
  }
  ui_status_bar_cai(view, idle, board);
  ui_get_ready_cai();   // 112: over everything while a start runs
}

// 112: "Get ready": a card over the window while the start's steps run (at least
// k_start_card_min_sec); the icon by the mission's plane (animations later)
void user_panel_cai::ui_get_ready_cai()
{
  if (!m_starting)
    return;
  namespace md          = mx::designer;
  const float  font     = ImGui::GetFontSize();
  const ImVec2 win_at   = ImGui::GetWindowPos();
  const ImVec2 win_size = ImGui::GetWindowSize();
  ImDrawList*  draw     = ImGui::GetForegroundDrawList();
  const auto&  pal      = theme::palette_cai();
  draw->AddRectFilled(win_at, ImVec2(win_at.x + win_size.x, win_at.y + win_size.y), IM_COL32(0, 0, 0, 110));
  const char* icon = ICON_FA_PLANE;
  switch (m_starting->category)
  {
    case md::mission_category::helicopter: icon = ICON_FA_HELICOPTER; break;
    case md::mission_category::jet:        icon = ICON_FA_PLANE_DEPARTURE; break;
    case md::mission_category::ga:         icon = ICON_FA_PAPER_PLANE; break;
    default:                               break;
  }
  // the card: designed for the smallest window first
  const float  card_w = std::min(font * 20.0f, win_size.x - font * 2.0f);
  const float  card_h = font * 7.0f;
  const ImVec2 card_at(win_at.x + (win_size.x - card_w) * 0.5f, win_at.y + (win_size.y - card_h) * 0.5f);
  const ImVec2 card_end(card_at.x + card_w, card_at.y + card_h);
  draw->AddRectFilled(card_at, card_end, ImGui::GetColorU32(pal.end_card_bg), font * 0.6f);
  draw->AddRect(card_at, card_end, ImGui::GetColorU32(pal.end_card_line), font * 0.6f, 0, 1.5f);
  const double since = mx::util::os_clock_sec_cai() - m_starting->began_at;
  const float  pulse = 1.0f + 0.08f * static_cast<float>(std::sin(since * 5.0));
  const float  icon_size = font * 2.2f * pulse;
  const ImVec2 icon_dim  = ImGui::GetFont()->CalcTextSizeA(icon_size, FLT_MAX, 0.0f, icon);
  draw->AddText(ImGui::GetFont(), icon_size, ImVec2(card_at.x + (card_w - icon_dim.x) * 0.5f, card_at.y + font * 0.6f), ImGui::GetColorU32(theme::k_button), icon);
  const std::string title = ui_fit_text_cai(m_starting->m.info.title, card_w - font * 1.5f);
  const ImVec2      title_dim = ImGui::CalcTextSize(title.c_str());
  draw->AddText(ImVec2(card_at.x + (card_w - title_dim.x) * 0.5f, card_at.y + font * 3.4f), ImGui::GetColorU32(ImGuiCol_Text), title.c_str());
  const char*  ready     = m_sim.settling_cai() ? "Waiting for X-Plane to settle..." : "Get ready...";   // 113
  const ImVec2 ready_dim = ImGui::CalcTextSize(ready);
  draw->AddText(ImVec2(card_at.x + (card_w - ready_dim.x) * 0.5f, card_at.y + font * 4.7f), ImGui::GetColorU32(theme::k_text_dim), ready);
  // a thin line that fills over the least time
  const float part   = static_cast<float>(std::clamp(since / k_start_card_min_sec, 0.0, 1.0));
  const float line_y = card_end.y - font * 0.9f;
  draw->AddRectFilled(ImVec2(card_at.x + font, line_y), ImVec2(card_end.x - font, line_y + font * 0.2f), ImGui::GetColorU32(pal.end_card_line), font * 0.1f);
  draw->AddRectFilled(ImVec2(card_at.x + font, line_y), ImVec2(card_at.x + font + (card_w - font * 2.0f) * part, line_y + font * 0.2f),
                      ImGui::GetColorU32(theme::k_button), font * 0.1f);
}

void user_panel_cai::ui_rail_cai(float height, std::optional<ImVec2> floating_at)
{
  const auto&  pal    = theme::palette_cai();
  const float  font   = ImGui::GetFontSize();
  // 108 fix8: every small window (narrow or short): icons only; hovering shows the name
  const bool   narrow = !floating_at && (ImGui::GetContentRegionAvail().x < font * k_rail_narrow_below_em || height < font * k_rail_narrow_height_em);
  const float  width  = font * (narrow ? k_rail_narrow_width_em : k_rail_width_em);
  // build 102: Flight, Settings and About are on the header's tool row (on every page)
  std::vector<rail_item> items;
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
      // 97 fix9: a mission is running: a thin green outline around "Flight" (also when chosen)
      if (std::string_view(label) == "Flight" && m_flight.runner_cai() != nullptr &&
          m_flight.runner_cai()->state_cai() == mx::engine::run_state::running)
        draw->AddRect(ImVec2(at.x + 1.0f, at.y + 1.0f), ImVec2(end.x - 1.0f, end.y - 1.0f), ImGui::GetColorU32(theme::k_saved), font * 0.5f, 0,
                      k_rail_running_outline_px);
      const ImU32  ink       = ImGui::GetColorU32(active ? pal.rail_active_text : locked ? pal.rail_off : pal.rail_text);
      const float  icon_size = font * 1.15f;
      const ImVec2 icon_dim  = ImGui::GetFont()->CalcTextSizeA(icon_size, FLT_MAX, 0.0f, icon);
      const float  icon_y    = narrow ? at.y + (item_h - icon_dim.y) * 0.5f : at.y + font * 0.35f;
      draw->AddText(ImGui::GetFont(), icon_size, ImVec2(at.x + (item_w - icon_dim.x) * 0.5f, icon_y), ink, icon);
      if (locked)   // build 88: a small lock on a locked item
      {
        const float lock_size = font * 0.7f;
        draw->AddText(ImGui::GetFont(), lock_size, ImVec2(at.x + item_w - lock_size - font * 0.25f, at.y + font * 0.2f), ImGui::GetColorU32(pal.rail_text), ICON_FA_LOCK);
      }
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
        m_nav_by_button = false;   // build 94 (Esc rule B): opened from the rail: top-level
        m_rail_peek     = false;
      }
    // build 93: Notes moved to the window's header (next to the clock)

    // build 84: the running build at the rail's foot (small; the full text in the tooltip)
    {
      const float  small_size = font * k_rail_version_scale;
      // 102 fix21: the stage too ("alpha"; "a" on the narrow rail)
      const std::string_view stage = mx::info::k_stage;
      const std::string lines = narrow ? fmt::format("b{}{}{}", mx::info::k_build, mx::info::k_fix > 0 ? fmt::format(".{}", mx::info::k_fix) : std::string{},
                                                     stage.empty() ? std::string{} : std::string(1, stage.front()))
                                       : fmt::format("v{}{}\nbuild {}{}", mx::info::k_version, stage.empty() ? std::string{} : fmt::format("\n{}", stage),
                                                     mx::info::k_build, mx::info::k_fix > 0 ? fmt::format("\nfix {}", mx::info::k_fix) : std::string{});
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
  // 98 fix1: a thinner header: less padding above and below the buttons (their width stays)
  const ImVec2 pad = ImGui::GetStyle().FramePadding;
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(pad.x, pad.y * k_header_pad_part));
  ui_page_header_row_cai();
  ImGui::PopStyleVar();
}

void user_panel_cai::ui_page_header_row_cai()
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
      step_back_cai(false);   // build 93: the same steps as Esc (see step_back_cai)
    ImGui::SameLine();
  }
  ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase + k_header_title_plus_px);   // 98 fix1: was +4
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(nav_title_cai(m_nav));
  ImGui::PopFont();
  // build 102: Flight (while a mission runs or shows its result) and the soonest timer
  const auto* runner = m_flight.runner_cai();
  if (runner != nullptr && runner->state_cai() != mx::engine::run_state::not_started)
  {
    ImGui::SameLine(0.0f, ImGui::GetStyle().ItemSpacing.x * 2.0f);
    const bool here = m_nav == nav::flight;
    if (here ? ui_color_button_cai(ICON_FA_PLANE " Flight##header_flight", ImVec2(0, 0), theme::k_button)
             : ui_button_cai(ICON_FA_PLANE " Flight##header_flight"))
      if (!here)
        go_cai(nav::flight);
    if (runner->state_cai() == mx::engine::run_state::running)   // the green outline: a mission runs
      ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), ImGui::GetColorU32(theme::k_saved),
                                          ImGui::GetStyle().FrameRounding, 0, k_rail_running_outline_px);
    if (ImGui::IsItemHovered())
      ui_tooltip_cai(here ? "The flight (this page)" : "The flight: the deck, its map and the mission's progress");
    if (const auto timers = runner->running_timers_cai(); !timers.empty())
    {
      ImGui::SameLine();
      ui_timer_chip_cai(timers.front());
    }
  }
  // fix1: the clock and Reset keep the minimize button's corner free (ui_top_right_reserve_cai)
  // fix4: SameLine(x) counts from the group's start (after the rail): place it with SetCursorPosX
  // (window-local) on the same line, from the window's own right edge
  set_clock_parts_cai(m_settings.header_show_fps, m_settings.header_show_pc_time, m_settings.header_show_sim_time);   // 100 fix1
  float       clock_w = ui_clock_text_cai(true);
  const float spacing = ImGui::GetStyle().ItemSpacing.x;
  const float reset_w = reset_window ? ImGui::GetFrameHeight() + spacing : 0.0f;
  // build 93: Notes in the header (was on the rail), left of the clock
  const float notes_w = ImGui::CalcTextSize(ICON_FA_STICKY_NOTE).x + ImGui::GetStyle().FramePadding.x * 2.0f + spacing * 2.0f;
  // build 102: a spacer, Settings and About (the rightmost tool), right of the clock
  const float tools_w = font_spacer_cai() + (ImGui::GetFrameHeight() + spacing) * 2.0f;
  const float right   = ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x;
  ImGui::SameLine();
  // a narrow window: the clock gives way first (the buttons always stay)
  if (ImGui::GetCursorPosX() > right - notes_w - clock_w - tools_w - reset_w - ui_top_right_reserve_cai())
    clock_w = 0.0f;
  ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), right - notes_w - clock_w - tools_w - reset_w - ui_top_right_reserve_cai()));
  notes_cai().ui_toggle_button_cai(id_cai(), true);
  if (clock_w > 0.0f)   // 100 fix1: all three parts can be off
  {
    ImGui::SameLine(0.0f, spacing * 2.0f);
    ImGui::AlignTextToFramePadding();
    ui_clock_text_cai();
  }
  // build 102: Settings and About, lit on their page
  ImGui::SameLine(0.0f, font_spacer_cai());
  auto lmbda_tool = [&](const char* id, const char* icon, nav target_page, const char* tip) {
    const bool here = m_nav == target_page;
    if (here)
      ImGui::PushStyleColor(ImGuiCol_Button, theme::k_saved);
    if (ui_centered_icon_button_cai(id, icon) && !here)
      go_cai(target_page);
    if (here)
      ImGui::PopStyleColor();
    if (ImGui::IsItemHovered())
      ui_tooltip_cai(tip);
  };
  if (m_settings_page != nullptr)
  {
    lmbda_tool("##header_settings", ICON_FA_COG, nav::settings, "Settings");
    ImGui::SameLine();
  }
  lmbda_tool("##header_about", ICON_FA_INFO_CIRCLE, nav::about, "About Mission-X (Designer access, Donate, the libraries, the log)");
  if (reset_window)
  {
    ImGui::SameLine();
    // build 81: the button switches between the two sizes (Normal and Smaller, Settings >
    // Appearance) and puts the window there, centred; the icon shows where it goes
    // 102 fix12: the state comes from the window's real width (X-Plane restores the last size; a
    // window resized by hand too), so the icon, the colour and the click always agree
    {
      float  width_now = 0.0f;
      ImVec2 screen;
      float  scale = 1.0f;
      if (window_width && window_width(width_now, screen, scale) && width_now > 0.0f)
      {
        const bool        real_smaller = window_is_smaller_cai(width_now, window_pixels_cai(screen, scale, false).x, window_pixels_cai(screen, scale, true).x);
        const std::string real_size    = real_smaller ? "smaller" : "normal";
        if (m_settings.main_window_size != real_size)
        {
          LOG_INFO("ui: Mission-X window: {:.0f} px wide: {}", width_now, real_size);
          m_settings.main_window_size = real_size;
        }
      }
    }
    const bool smaller = m_settings.main_window_size == "smaller";
    // build 86 fix3: plain expand / compress arrows, drawn in the middle of a square button
    // (the "arrows-alt" glyphs sat off centre). 102 fix1: lit (amber) while smaller
    if (smaller)
      ImGui::PushStyleColor(ImGuiCol_Button, theme::k_changed);
    const bool size_clicked = ui_centered_icon_button_cai("##size_toggle", smaller ? ICON_FA_EXPAND : ICON_FA_COMPRESS);
    if (smaller)
      ImGui::PopStyleColor();
    if (size_clicked)
    {
      m_settings.main_window_size = smaller ? "normal" : "smaller";
      LOG_INFO("ui: Mission-X window size: {}", m_settings.main_window_size);
      reset_window();
    }
    if (ImGui::IsItemHovered())
      ui_tooltip_cai(smaller ? "Smaller size. Click: the normal size" : "Normal size. Click: smaller (two thirds)");
  }
  // 98 fix1: no extra space under the row (the separator follows)
}

// build 93: one step back (the header's Back, and Esc). Generate's steps (the review -> the
// choices -> the mission types; the result stays), the details -> the list (one page at a time),
// About and Settings -> the page before. Back (not Esc) also leaves any other page; Esc there
// gives false: the window hides.
bool user_panel_cai::step_back_cai(bool from_esc)
{
  namespace mg            = mx::generate;
  const auto gen_phase    = m_generate != nullptr ? m_generate->phase_cai() : mg::generate_phase::idle;
  const bool gen_ready    = gen_phase == mg::generate_phase::ready;
  if (m_map_focus && from_esc)   // the map's focus view first
  {
    m_map_focus = false;
    return true;
  }
  if (from_esc && m_nav == nav::flight_plan && m_flight_plan_page != nullptr && m_flight_plan_page->leave_full_screen_cai())   // 105
    return true;
  if (m_nav == nav::missions && !m_two_pane && m_page == page::briefing)
  {
    m_page = page::missions;
    return true;
  }
  if (m_nav == nav::generate && m_generate != nullptr)
  {
    if (gen_ready && !m_gen_show_choices)
    {
      m_gen_show_choices = true;   // back to the choices; the result stays (step 4)
      m_gen_on_advanced  = true;   // 110: the step before the result: Advanced
      return true;
    }
    if (m_gen_on_advanced && m_gen_type_chosen)
    {
      m_gen_on_advanced = false;   // 110: Advanced -> Settings
      return true;
    }
    if ((gen_ready || gen_phase == mg::generate_phase::idle || gen_phase == mg::generate_phase::failed) && m_gen_type_chosen)
    {
      m_gen_type_chosen = false;   // back to the mission types
      return true;
    }
  }
  // build 94 (Esc rule B): About, Settings, and a page reached by a button on another page
  // ("Open in missions", the Continue banner ...) are steps; a page opened from the rail is top-level
  const bool leaf = m_nav == nav::about || m_nav == nav::settings || (m_nav_by_button && !m_back.empty());
  if (m_nav == nav::home || (from_esc && !leaf))
    return false;
  nav target = nav::home;
  while (!m_back.empty())
  {
    target = m_back.back();
    m_back.pop_back();
    if (!locked_cai(target) && target != m_nav && (target != nav::flight || m_flight.runner_cai() != nullptr))
      break;
    target = nav::home;
  }
  m_nav           = target;
  m_nav_by_button = false;   // back on a page: as top-level (one more Esc hides)
  return true;
}

user_panel_cai::esc_result user_panel_cai::esc_cai()
{
  // the state of the last frame decides; the step itself runs at the start of the next frame
  if (m_text_active)
  {
    m_esc_pending = esc_step::end_typing;
    LOG_INFO("ui: Esc: stop typing (the text stays)");
    return esc_result::handled;
  }
  if (m_popup_open)
  {
    m_esc_pending = esc_step::close_popup;
    LOG_INFO("ui: Esc: close the popup");
    return esc_result::handled;
  }
  if (step_back_cai(true))
  {
    LOG_INFO("ui: Esc: one step back ({})", nav_title_cai(m_nav));
    return esc_result::handled;
  }
  LOG_INFO("ui: Esc: the Mission-X window is hidden");
  return esc_result::hide;
}

void user_panel_cai::ui_home_cai()
{
  const auto& pal  = theme::palette_cai();
  const float font = ImGui::GetFontSize();
  // the running mission: a banner back to it
  if (const auto* runner = m_flight.runner_cai())
  {
    const std::string title = fmt::format("Continue: {}", runner->mission_cai().info.title);
    // build 88: the leg being flown too; the banner is as tall as its text
    std::string line = runner->is_finished_cai() ? std::string("The mission ended: see the result") : std::string("A mission is running");
    if (const auto* active = runner->active_leg_cai(); active != nullptr && !runner->is_finished_cai())
    {
      const auto& legs = runner->mission_cai().flight_plan.legs;
      for (std::size_t index = 0; index < legs.size(); ++index)
        if (legs[index].id == active->id)
          line = fmt::format("Leg {} of {}: {}", index + 1, legs.size(), legs[index].title ? *legs[index].title : legs[index].id);
    }
    const float banner_w = ImGui::GetContentRegionAvail().x;
    if (ui_tile_cai("##continue", ICON_FA_PLAY, title.c_str(), line.c_str(), pal.banner_bg, pal.banner_text,
                    ImVec2(banner_w, tile_height_cai(title.c_str(), line.c_str(), banner_w, true)), false, false, true))
      go_cai(nav::flight);
    ImGui::Spacing();
  }
  if (!m_listed)
    refresh_cai();
  const int   columns = ImGui::GetContentRegionAvail().x > font * 34.0f ? 3 : 2;
  const float gap     = ImGui::GetStyle().ItemSpacing.x;
  const float tile_w  = (ImGui::GetContentRegionAvail().x - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns);
  // build 88: every tile as tall as the tallest text needs (at least the usual height)
  float tile_h = font * k_tile_height_em;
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
    { "##t_generate", ICON_FA_MAGIC, "Generate a mission", "Medevac, or GA: explore the airports around you", nav::generate, true, false },
    { "##t_missions", ICON_FA_IMAGES, "Load a mission", missions, nav::missions, false, false },
    { "##t_plan", ICON_FA_ROUTE, "Flight plan", "Plan your flight (SimBrief: coming)", nav::flight_plan, false, false },
    { "##t_approaches", ICON_FA_PLANE_ARRIVAL, "Practice approaches", "ILS and VFR near you (coming)", nav::approaches, false, false },
    { "##t_stats", ICON_FA_CHART_BAR, "Stats", "Scores and landings (coming)", nav::stats, false, false },
    { "##t_templates", ICON_FA_COPY, "Templates", "Shared mission templates: later", nav::home, false, true },
  };
  for (const auto& item : tiles)
    tile_h = std::max(tile_h, tile_height_cai(item.title, item.text.c_str(), tile_w));
  const ImVec2 size(tile_w, tile_h);
  int column = 0;
  for (const auto& item : tiles)
  {
    if (column > 0)
      ImGui::SameLine();
    const bool   locked = locked_cai(item.target);
    const ImVec4 bg     = item.primary ? pal.primary_tile : pal.card_bg;
    const ImVec4 fg     = item.later ? theme::k_text_dim : item.primary ? pal.primary_tile_text : pal.card_text;
    if (ui_tile_cai(item.id, item.icon, item.title, item.text.c_str(), bg, fg, size, item.later, locked) && !item.later)
      go_cai(item.target);
    if (locked && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
      ui_tooltip_cai("Locked while a mission runs: finish or stop it first");
    column = (column + 1) % columns;
  }
  // build 100: Donate on Home too, while the Designer screens are closed (with access: About only)
  if (!mx::activation::designer_open_cai())
  {
    ImGui::Spacing();
    ui_donate_button_cai("home", ImVec2(font * 8.5f, 0.0f));
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(theme::k_text_dim, "Mission-X is free. A donation helps, and opens the Designer screens (see About).");
    // 102 fix21: a test build says so
    if (!std::string_view(mx::info::k_stage).empty())
      ui_wrapped_text_cai(fmt::format("{} build: features and file formats may still change. Please report problems (About > Copy for a bug "
                                      "report).",
                                      std::string(1, static_cast<char>(std::toupper(static_cast<unsigned char>(mx::info::k_stage[0])))) + (mx::info::k_stage + 1)),
                          &theme::k_warn_text);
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
  // 98 fix2: the nav bar under the header (folded: the map shows a chip)
  ui_nav_bar_cai(nav_readout_cai(*runner), m_settings.nav_bar_folded, m_settings.nav_arrow_turn);   // 111 fix3
  // build 80 fix1: the deck lives here while this window is open (monitor and VR); the small
  // deck window takes over when this window is closed
  ImGui::BeginChild("##flight_body", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None, ImGuiWindowFlags_None);   // 108 fix9: scrolls when short
  const auto& pal = theme::palette_cai();
  ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.deck_bg);
  ImGui::PushStyleColor(ImGuiCol_Text, pal.deck_text);
  ImGui::PushStyleColor(ImGuiCol_TextDisabled, pal.deck_dim);
  // build 97: the deck as tall as it needs; the map under it fills the rest. 108 fix9: the map is
  // never lower than k_flight_map_keep_em: a short window scrolls the page instead
  const bool  with_map = static_cast<bool>(draw_map);
  const float font     = ImGui::GetFontSize();
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(font * 0.5f, font * 0.35f));   // 108 fix9: tighter
  if (ImGui::BeginChild("##deck_page", ImVec2(0.0f, 0.0f),
                        ImGuiChildFlags_AlwaysUseWindowPadding | (with_map ? ImGuiChildFlags_AutoResizeY : ImGuiChildFlags_None)))
    draw_deck(ui_in_vr_cai());
  ImGui::EndChild();
  ImGui::PopStyleVar();
  ImGui::PopStyleColor(3);
  if (with_map)
  {
    ImGui::Separator();   // 98 fix1: between the deck and the map
    const float map_h = std::max(ImGui::GetContentRegionAvail().y, font * k_flight_map_keep_em);
    // 97 fix1: the map centres and zooms on the plane by itself when a mission starts
    if (ImGui::BeginChild("##flight_map", ImVec2(0.0f, map_h), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
    {
      if (draw_flight_page_map)
        draw_flight_page_map();
      else
        draw_map();
    }
    ImGui::EndChild();
  }
  ImGui::EndChild();
}

// 104: the Map page's "Route planning": the map then works as the Flight plan page's map (the
// airport card's From / To / Alternate / + Route, "Add a point here", the route line)
void user_panel_cai::ui_map_plan_row_cai()
{
  const bool on = m_settings.plan_on_map_page;
  if (on ? ui_color_button_cai(ICON_FA_ROUTE " Route planning  " ICON_FA_CHECK "##map_plan", ImVec2(0, 0), theme::k_button)
         : ui_button_cai(ICON_FA_ROUTE " Route planning##map_plan"))
    m_settings.plan_on_map_page = !on;
  if (ImGui::IsItemHovered())
    ui_tooltip_cai(on ? "Back to the plain map" : "Set your flight plan's route here: click airports and navaids, or right-click the map");
  if (!m_settings.plan_on_map_page)
    return;
  ImGui::SameLine();
  ImGui::AlignTextToFramePadding();
  ImGui::TextColored(theme::k_text_dim, "%s", m_flight_plan_page->summary_cai().c_str());
  ImGui::SameLine();
  if (ui_button_cai(ICON_FA_EDIT " Open the plan##map_plan_open"))
    go_cai(nav::flight_plan);
}

void user_panel_cai::set_flight_plan_page_cai(flight_plan_page_cai* plan_page)
{
  if (m_flight_plan_page != nullptr && m_flight_plan_page != plan_page)
    m_flight_plan_page->set_open_mission_cai(nullptr);
  m_flight_plan_page = plan_page;
  // 108: "Build a mission": its briefing (Back returns to the plan)
  if (m_flight_plan_page != nullptr)
    m_flight_plan_page->set_open_mission_cai([this](const std::filesystem::path& file) {
      open_cai(file);
      m_listed = false;   // the Missions list shows it
      go_cai(nav::missions);
    });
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
    // build 101: the hidden cheat: a click on the "X" (no highlight, no tooltip) opens the code card
    {
      const ImVec2 start = ImGui::GetItemRectMin();
      const ImVec2 x_min(start.x + ImGui::CalcTextSize("Mission-").x, start.y);
      const ImVec2 x_max(ImGui::GetItemRectMax().x, ImGui::GetItemRectMax().y);
      if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(x_min, x_max) && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
      {
        m_cheat_input.clear();
        ImGui::OpenPopup("##cheat_card");
      }
    }
    ImGui::PopFont();
    ImGui::TextUnformatted(mx::info::version_text_cai().c_str());
    ImGui::TextUnformatted("by Snagar.Dev");
    if (ImGui::BeginPopup("##cheat_card"))
    {
      ImGui::PopStyleColor(2);   // the card in the normal colours
      ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9.0f);
      if (ImGui::IsWindowAppearing())
        ImGui::SetKeyboardFocusHere();
      const bool entered = ImGui::InputText("##cheat_code", &m_cheat_input, ImGuiInputTextFlags_Password | ImGuiInputTextFlags_EnterReturnsTrue);
      if (entered)
      {
        if (m_cheat_input == k_cheat_word)
        {
          const bool on = !mx::map::cheat_reveal_cai();
          mx::map::set_cheat_reveal_cai(on);
          LOG_INFO("ui: cheat: {} (this run)", on ? "on" : "off");
          mx::util::status_board_instance_cai().info_cai(on ? "X marks the spot" : "The X is hidden again");
        }
        m_cheat_input.clear();
        ImGui::CloseCurrentPopup();
      }
      ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.banner_bg);
      ImGui::PushStyleColor(ImGuiCol_Text, pal.banner_text);
      ImGui::EndPopup();
    }
  }
  ImGui::EndChild();
  ImGui::PopStyleColor(2);

  const std::string internet = mx::about::internet_text_cai();
  const std::string log_file = mx::util::to_utf8_cai(mx::log::log_file_path_cai());
  // build 100: "Designer: open / closed" (no Free / Pro words)
  const bool        designer = mx::activation::has_feature_cai(mx::activation::feature::designer);
  // build 101: "Internet: curl ..." is in the libraries list now (still in the bug report text)
  ImGui::TextWrapped("Log file: %s", log_file.c_str());
  if (ui_button_cai(ICON_FA_COPY " Copy for a bug report"))
  {
    const std::string report = fmt::format("{}\nDesigner screens: {}\nInternet: {}\nTheme: {}\n", mx::info::version_text_cai(), designer ? "open" : "closed",
                                           internet, theme::theme_key_cai());
    copy_cai(report);
    mx::util::status_board_instance_cai().info_cai("Copied the version details for a bug report");
  }

  // build 100: access to the Designer screens, then Donate: both before the libraries
  ImGui::Spacing();
  ImGui::Separator();
  ImGui::Spacing();
  ui_designer_access_cai(m_settings);
  ImGui::Spacing();
  ImGui::Separator();
  ImGui::Spacing();
  ImGui::TextUnformatted("Designed by Snagar.Dev");
  ui_donate_button_cai("about", ImVec2(ImGui::GetFontSize() * 8.5f, 0.0f));
  ImGui::SameLine();
  ImGui::AlignTextToFramePadding();
  ImGui::TextColored(theme::k_text_dim, "%s", mx::activation::activated_cai() ? "Thank you for your support. It keeps Mission-X growing."
                                                                             : "Mission-X is free. If you enjoy it, a donation helps.");
  ImGui::Spacing();
  ImGui::Separator();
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

// build 90: the D1-D3 look: the list and the details side by side when the window is wide
// enough, else one page at a time (the list, then the details with "Missions" to go back)
void user_panel_cai::ui_missions_cai()
{
  if (!m_listed)
    refresh_cai();
  const float font     = ImGui::GetFontSize();
  const float avail    = ImGui::GetContentRegionAvail().x;
  // 108 fix7: always two panes; a small window makes both narrower (the list keeps its cards)
  m_two_pane         = true;
  const float list_w = std::clamp(avail * 0.36f, std::min(font * k_list_pane_min_em, avail * 0.42f), font * k_list_pane_max_em);
  ImGui::BeginChild("##list_pane", ImVec2(list_w, 0.0f), ImGuiChildFlags_None);
  ui_mission_list_cai();
  ImGui::EndChild();
  ImGui::SameLine();
  // a thin line between the two panes
  const ImVec2 line_at = ImGui::GetCursorScreenPos();
  ImGui::GetWindowDrawList()->AddLine(ImVec2(line_at.x - ImGui::GetStyle().ItemSpacing.x * 0.5f, line_at.y),
                                      ImVec2(line_at.x - ImGui::GetStyle().ItemSpacing.x * 0.5f, line_at.y + ImGui::GetContentRegionAvail().y),
                                      ImGui::GetColorU32(theme::k_list_row_line), 1.0f);
  ImGui::BeginChild("##details_pane", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None);
  if (m_loaded)
    ui_briefing_cai();
  else
  {
    ImGui::Dummy(ImVec2(0.0f, font * 4.0f));
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase + 4.0f);
    ui_wrapped_text_cai(ICON_FA_HAND_POINT_LEFT "  Pick a mission on the left.", &theme::k_text_dim);
    ImGui::PopFont();
    ui_wrapped_text_cai(fmt::format("The missions folder: {}", mx::util::to_utf8_cai(missions_folder_cai())), &theme::k_text_dim);
  }
  ImGui::EndChild();
}

// build 90: search, the category chips, the rows (D3)
void user_panel_cai::ui_mission_list_cai()
{
  namespace md     = mx::designer;
  const auto& colours = theme::palette_cai();
  const float font    = ImGui::GetFontSize();

  // step 1: search and Refresh
  const float refresh_w = ImGui::GetFrameHeight() * 1.4f;
  ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - refresh_w - ImGui::GetStyle().ItemSpacing.x);
  ImGui::InputTextWithHint("##search", ICON_FA_SEARCH "  Search missions", &m_search);
  ImGui::SameLine();
  if (ui_button_cai(ICON_FA_SYNC_ALT "##refresh", ImVec2(refresh_w, 0.0f)))
    refresh_cai();
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Read the missions folder again");

  // step 2: the chips: All, each category there is, Saved (a checkpoint)
  int counts[5] = { 0, 0, 0, 0, 0 };
  int saved     = 0;
  for (const auto& entry : m_list)
  {
    ++counts[static_cast<int>(entry.category)];
    saved += entry.has_save ? 1 : 0;
  }
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, font);
  auto lmbda_chip = [&](int filter, const std::string& text, const ImVec4* dot) {
    const bool   on    = m_filter == filter;
    const float  dot_w = dot != nullptr ? font * 0.8f : 0.0f;
    const ImVec2 size(ImGui::CalcTextSize(text.c_str()).x + ImGui::GetStyle().FramePadding.x * 2.0f + dot_w, 0.0f);
    if (ImGui::GetCursorPosX() > ImGui::GetStyle().WindowPadding.x && ImGui::GetContentRegionAvail().x < size.x)
      ImGui::NewLine();
    ImGui::PushStyleColor(ImGuiCol_Button, on ? colours.row_chosen : colours.soft_button);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, on ? colours.row_chosen : theme::k_button_hover);
    ImGui::PushStyleColor(ImGuiCol_Text, on ? colours.row_chosen_text : colours.soft_button_text);
    const std::string label = std::string(dot != nullptr ? "   " : "") + text + "##chip" + std::to_string(filter);
    if (ImGui::Button(label.c_str(), size))
      m_filter = on ? k_filter_all : filter;
    ImGui::PopStyleColor(3);
    if (dot != nullptr)
    {
      const ImVec2 at = ImGui::GetItemRectMin();
      ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(at.x + ImGui::GetStyle().FramePadding.x + font * 0.3f, (at.y + ImGui::GetItemRectMax().y) * 0.5f),
                                                  font * 0.3f, ImGui::GetColorU32(*dot));
    }
    ImGui::SameLine();
  };
  lmbda_chip(k_filter_all, fmt::format("All {}", m_list.size()), nullptr);
  for (int category = 0; category < 5; ++category)
    if (counts[category] > 0)
      lmbda_chip(category, md::category_label_cai(static_cast<md::mission_category>(category)),
                 &category_colour_cai(static_cast<md::mission_category>(category)));
  if (saved > 0)
    lmbda_chip(k_filter_saved, fmt::format(ICON_FA_SAVE " Saved {}", saved), nullptr);
  ImGui::PopStyleVar();
  ImGui::NewLine();

  // step 3: the rows that pass the search and the chip
  std::string needle = m_search;
  std::transform(needle.begin(), needle.end(), needle.begin(), [](unsigned char letter) { return static_cast<char>(std::tolower(letter)); });
  auto lmbda_passes = [&](const md::mission_entry& entry) {
    if (m_filter == k_filter_saved && !entry.has_save)
      return false;
    if (m_filter >= 0 && static_cast<int>(entry.category) != m_filter)
      return false;
    if (needle.empty())
      return true;
    std::string haystack = entry.title + " " + entry.name + " " + entry.start_icao + " " + entry.start_name + " " + entry.plane_type;
    std::transform(haystack.begin(), haystack.end(), haystack.begin(), [](unsigned char letter) { return static_cast<char>(std::tolower(letter)); });
    return haystack.find(needle) != std::string::npos;
  };
  ImGui::BeginChild("##rows", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None);
  if (m_list.empty())
    ui_wrapped_text_cai("No missions here yet. Missions are folders with mission/<folder name>.json in the missions folder (see Settings).",
                        &theme::k_text_dim);
  int shown = 0;
  for (const auto& entry : m_list)
  {
    if (!lmbda_passes(entry))
      continue;
    ++shown;
    ImGui::PushID(mx::util::to_utf8_cai(entry.file).c_str());
    // build 89 fix1: a generated mission can be deleted (never a hand-made one)
    const bool  generated = md::is_generated_entry_cai(entry);
    // 97 fix4: the delete button lies over the row (bottom right); the row keeps its full width
    const std::string row_key   = mx::util::to_utf8_cai(entry.file);
    const bool        row_armed = generated && m_delete_armed == row_key && ui_clock_now_cai() - m_delete_armed_at < k_delete_arm_sec;
    const bool  chosen    = m_loaded && !m_file.empty() && entry.file == m_file;
    if (generated)
      ImGui::SetNextItemAllowOverlap();   // 97 fix4: the delete button over it takes its own clicks
    if (ui_mission_row_cai(entry, chosen, m_pictures.get_cai(entry.image), 0.0f) && entry.readable)
      open_cai(entry.file);
    const ImVec2 row_min     = ImGui::GetItemRectMin();
    const ImVec2 row_max     = ImGui::GetItemRectMax();
    const bool   row_hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenOverlappedByItem);
    const ImVec2 after_row   = ImGui::GetCursorScreenPos();
    // build 93: a "NEW" pill on the row's corner; 111 fix2: else "Generated" (these can be deleted)
    const bool is_new = !m_new_mission_file.empty() && entry.file == m_new_mission_file;
    if (is_new || generated)
    {
      const char*  text     = is_new ? "NEW" : "Generated";
      const float  small    = font * 0.75f;
      const ImVec2 text_dim = ImGui::GetFont()->CalcTextSizeA(small, FLT_MAX, 0.0f, text);
      const ImVec2 pill_min(row_max.x - text_dim.x - font * 0.9f, row_min.y + font * 0.25f);
      const ImVec2 pill_max(row_max.x - font * 0.25f, pill_min.y + text_dim.y + font * 0.2f);
      ImDrawList*  draw = ImGui::GetWindowDrawList();
      draw->AddRectFilled(pill_min, pill_max, ImGui::GetColorU32(is_new ? theme::k_warn_yellow : theme::palette_cai().end_card_bg), font);
      draw->AddText(ImGui::GetFont(), small, ImVec2(pill_min.x + font * 0.32f, pill_min.y + font * 0.1f), IM_COL32(0x20, 0x20, 0x20, 0xff), text);
    }
    // 111 fix2: the bin on every card (the same place); greyed out, with the reason, where deleting
    // here is not allowed
    if (row_hovered || chosen || row_armed || ui_in_vr_cai())
    {
      const std::string why = !generated ? "Only missions made by Generate or Build a mission can be deleted here. Installed missions stay: remove their folder to delete one."
                              : m_flight.flies_from_cai(mx::mission::io::pack_folder_cai(entry.file)) ? "It is being flown: stop it first"
                                                                                                      : std::string{};
      const float       btn_w = row_armed ? ImGui::CalcTextSize(ICON_FA_TRASH " Delete? click again").x + ImGui::GetStyle().FramePadding.x * 2.0f
                                          : ImGui::GetFrameHeight() * 1.3f;
      const float       inset = font * 0.35f;
      ImGui::SetCursorScreenPos(ImVec2(row_max.x - btn_w - inset, row_max.y - ImGui::GetFrameHeight() - inset));
      if (ui_delete_button_cai(mx::util::to_utf8_cai(entry.file), m_delete_armed, m_delete_armed_at, why))
      {
        const auto done = md::delete_generated_cai(entry, missions_folder_cai());
        mx::util::status_board_instance_cai().post_cai(done.ok ? mx::util::status_kind::info : mx::util::status_kind::warning, done.text);
        if (chosen && done.ok)
        {
          m_loaded.reset();
          m_entry.reset();
          m_file.clear();
          m_page = page::missions;
        }
        m_listed = false;   // read again after this frame
      }
      // 97 fix5: back where the next row goes, with an empty item (ImGui asserts when the cursor is
      // moved with no item after it, at the list's end)
      ImGui::SetCursorScreenPos(after_row);
      ImGui::Dummy(ImVec2(0.0f, 0.0f));
    }
    ImGui::PopID();
  }
  if (!m_list.empty() && shown == 0)
    ui_wrapped_text_cai("No mission matches. Clear the search or pick \"All\".", &theme::k_text_dim);
  ImGui::EndChild();
}

// build 90: the header of the details: the picture, else the route, else the category's icon;
// "Picture / Route" switches when there is a picture
void user_panel_cai::ui_details_header_cai(const mx::designer::mission_entry& entry)
{
  const auto&  colours = theme::palette_cai();
  const float  font    = ImGui::GetFontSize();
  const float  width   = ImGui::GetContentRegionAvail().x;
  // 108 fix7: a short pane: a shorter header (about a quarter of the pane, never below k_header_min_em)
  const float  by_height = ImGui::GetContentRegionAvail().y * k_header_height_part;
  const float  height    = std::max(font * k_header_min_em, std::min(std::clamp(width * 5.0f / 16.0f, font * 6.5f, font * 11.0f), by_height));
  const ImVec2 min     = ImGui::GetCursorScreenPos();
  const ImVec2 max(min.x + width, min.y + height);
  ImDrawList*  draw    = ImGui::GetWindowDrawList();
  ImVec4       tint    = category_colour_cai(entry.category);
  tint.w               = 0.22f;
  draw->AddRectFilled(min, max, ImGui::GetColorU32(colours.card_bg), font * 0.6f);
  draw->AddRectFilled(min, max, ImGui::GetColorU32(tint), font * 0.6f);
  const gl_texture_cai* picture = m_pictures.get_cai(entry.image);
  bool                  drawn   = false;
  if (picture != nullptr && !m_show_route)
    drawn = draw_picture_fill_cai(draw, min, max, picture, font * 0.6f);
  if (!drawn)
  {
    draw->PushClipRect(min, max, true);
    drawn = entry.route.size() > 1 && draw_route_sketch_cai(draw, min, max, entry, colours.card_text, true);
    draw->PopClipRect();
  }
  if (!drawn)
  {
    const char*  icon = category_icon_cai(entry.category);
    const float  size = font * 3.0f;
    const ImVec2 dim  = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, icon);
    draw->AddText(ImGui::GetFont(), size, ImVec2((min.x + max.x - dim.x) * 0.5f, (min.y + max.y - dim.y) * 0.5f), ImGui::GetColorU32(colours.card_text), icon);
  }
  // what the header shows, and the switch
  const char* caption = picture != nullptr && !m_show_route ? nullptr
                        : entry.legs_to_come > 0             ? "Route: the legs are made on the way"
                        : drawn && entry.route.size() > 1     ? (picture == nullptr ? "Route (this mission has no picture)" : "Route")
                                                              : nullptr;
  if (caption != nullptr)
  {
    const float  size = font * 0.8f;
    const ImVec2 dim  = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, caption);
    const ImVec2 at(min.x + font * 0.6f, min.y + font * 0.5f);
    draw->AddRectFilled(ImVec2(at.x - font * 0.4f, at.y - 2.0f), ImVec2(at.x + dim.x + font * 0.4f, at.y + dim.y + 2.0f), ImGui::GetColorU32(colours.card_bg),
                        dim.y);
    draw->AddText(ImGui::GetFont(), size, at, ImGui::GetColorU32(colours.card_text), caption);
  }
  ImGui::Dummy(ImVec2(width, height));
  if (picture != nullptr && entry.route.size() > 1)
  {
    const ImVec2 after = ImGui::GetCursorScreenPos();
    const float  switch_w = font * 4.4f;
    ImGui::SetCursorScreenPos(ImVec2(max.x - switch_w * 2.0f - font * 0.6f, min.y + font * 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, font);
    for (int option = 0; option < 2; ++option)
    {
      const bool on = (option == 1) == m_show_route;
      ImGui::PushStyleColor(ImGuiCol_Button, on ? colours.row_chosen : colours.card_bg);
      ImGui::PushStyleColor(ImGuiCol_Text, on ? colours.row_chosen_text : colours.card_text);
      if (ImGui::Button(option == 0 ? "Picture##header" : "Route##header", ImVec2(switch_w, 0.0f)))
        m_show_route = option == 1;
      ImGui::PopStyleColor(2);
      if (option == 0)
        ImGui::SameLine(0.0f, 2.0f);
    }
    ImGui::PopStyleVar();
    ImGui::SetCursorScreenPos(after);
  }
}

void user_panel_cai::ui_briefing_cai()
{
  if (!m_loaded)
  {
    m_page = page::missions;
    return;
  }
  const auto& m       = m_loaded->data;
  const auto& report  = m_loaded->report;
  const auto& colours = theme::palette_cai();
  const float font    = ImGui::GetFontSize();
  if (!m_entry)
    m_entry = mx::designer::read_mission_entry_cai(m_file);
  const auto& entry = *m_entry;

  // one page at a time (a narrow window): the header's Back goes back to the list (one Back only)
  // build 90: the big buttons stay at the bottom; everything else scrolls above them
  // 108 fix7: the bar holds the start box (a checkbox and a note) and the button: side by side, or
  // one above the other in a narrow pane; its height comes from what it holds
  const auto& spacing  = ImGui::GetStyle().ItemSpacing;
  const bool  stacked  = ImGui::GetContentRegionAvail().x < font * k_bar_stack_below_em;
  const float box_h    = ImGui::GetFrameHeight() + ImGui::GetTextLineHeight() + spacing.y;
  const float button_h = font * k_start_button_em;
  const float bar_h    = (stacked ? box_h + spacing.y + button_h : std::max(box_h, button_h)) + spacing.y * 2.0f;
  ImGui::BeginChild("##brief", ImVec2(0, -bar_h), ImGuiChildFlags_None);

  // step 1: the header (picture, route or icon), the title, the difficulty, the author
  ui_details_header_cai(entry);
  ImGui::PushFont(fonts::font_or_regular_cai(fonts::bold), ImGui::GetStyle().FontSizeBase * 1.5f);
  ImGui::TextWrapped("%s", m.info.title.c_str());
  ImGui::PopFont();
  if (m.info.difficulty && !m.info.difficulty->empty())
  {
    // easy: the "done" green; hard: the error red; else the "next" orange
    std::string difficulty = *m.info.difficulty;
    std::transform(difficulty.begin(), difficulty.end(), difficulty.begin(), [](unsigned char letter) { return static_cast<char>(std::tolower(letter)); });
    const ImVec4 badge = difficulty.find("easy") != std::string::npos ? theme::k_saved
                         : difficulty.find("hard") != std::string::npos || difficulty.find("expert") != std::string::npos ? theme::k_error
                                                                                                                             : theme::k_changed;
    ImGui::SameLine();
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, font);
    ImGui::PushStyleColor(ImGuiCol_Button, badge);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, badge);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, badge);
    ImGui::PushStyleColor(ImGuiCol_Text, theme::k_text_on_color);
    ImGui::SmallButton(m.info.difficulty->c_str());
    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar();
  }
  // 108: a mission built from the Flight plan page: back to the plan
  if (m.info.id == mx::flightplan::k_plan_mission_id && m_flight_plan_page != nullptr)
  {
    if (ImGui::SmallButton(ICON_FA_ARROW_LEFT " Back to the flight plan##brief_plan"))
      go_cai(nav::flight_plan);
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("Change the plan and build the mission again");
  }
  if (m.info.written_by && !m.info.written_by->empty())
  {
    const std::string by = "by " + *m.info.written_by;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetContentRegionMax().x - ImGui::CalcTextSize(by.c_str()).x));
    ImGui::TextColored(theme::k_text_dim, "%s", by.c_str());
  }

  // step 2: the fact tiles (only those with something to say); a long one opens below
  {
    std::vector<std::pair<std::string, std::string>> tiles;
    std::string start = m.start.icao.value_or("");
    if (m.start.name)
      start += (start.empty() ? "" : " ") + *m.start.name;
    if (start.empty())
      start = fmt::format("{:.4f}, {:.4f}", m.start.lat, m.start.lon);
    tiles.emplace_back("Start", start);
    if (m.info.plane_type && !m.info.plane_type->empty())
      tiles.emplace_back("Plane", *m.info.plane_type);
    tiles.emplace_back("Legs", entry.legs_to_come > 0 ? fmt::format("{}, {} more made on the way", m.flight_plan.legs.size(), entry.legs_to_come)
                                                      : std::to_string(m.flight_plan.legs.size()));
    if (m.info.estimate_time && !m.info.estimate_time->empty())
      tiles.emplace_back("Time", *m.info.estimate_time);
    if (m.info.weather_notes && !m.info.weather_notes->empty())
      tiles.emplace_back("Weather", *m.info.weather_notes);
    if (m.info.scenery_notes && !m.info.scenery_notes->empty())
      tiles.emplace_back("Scenery", *m.info.scenery_notes);
    if (m.start.cold_and_dark)
      tiles.emplace_back("Start state", *m.start.cold_and_dark ? "Cold and dark" : "Engines running");
    const float avail   = ImGui::GetContentRegionAvail().x;
    // 108 fix7: a narrow pane: the facts on one line of text instead of tiles
    if (avail < font * k_tiles_min_em)
    {
      std::string line;
      for (const auto& [label, value] : tiles)
        if (label == "Start" || label == "Plane" || label == "Legs")
          line += (line.empty() ? "" : "  \xC2\xB7  ") + (label == "Legs" && value.find_first_not_of("0123456789") == std::string::npos ? value + (value == "1" ? " leg" : " legs") : value);
      ui_wrapped_text_cai(line, &theme::k_text_dim);
      tiles.erase(std::remove_if(tiles.begin(), tiles.end(), [](const auto& tile) { return tile.first == "Start" || tile.first == "Plane" || tile.first == "Legs"; }),
                  tiles.end());
    }
    const int   columns = avail > font * 40.0f ? 4 : (avail > font * 24.0f ? 3 : 2);
    const float gap     = ImGui::GetStyle().ItemSpacing.x;
    const float tile_w  = (avail - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns);
    for (std::size_t index = 0; index < tiles.size(); ++index)
    {
      if (index % static_cast<std::size_t>(columns) != 0)
        ImGui::SameLine();
      const std::string id = "##tile" + std::to_string(index);
      if (ui_fact_tile_cai(id.c_str(), tiles[index].first.c_str(), tiles[index].second, tile_w, m_open_tile == tiles[index].first))
        m_open_tile = m_open_tile == tiles[index].first ? std::string{} : tiles[index].first;
    }
    for (const auto& [label, value] : tiles)
      if (label == m_open_tile)
      {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, colours.tile_bg);
        ImGui::PushStyleColor(ImGuiCol_Border, theme::k_button);
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, font * 0.4f);
        if (ImGui::BeginChild("##open_tile", ImVec2(0.0f, 0.0f), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding))
        {
          ImGui::TextColored(colours.tile_label, "%s", label.c_str());
          ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::GetFrameHeight());
          if (ImGui::SmallButton(ICON_FA_TIMES "##close_tile"))
            m_open_tile.clear();
          ImGui::PushTextWrapPos(0.0f);
          ImGui::TextUnformatted(value.c_str());
          ImGui::PopTextWrapPos();
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(2);
      }
  }

  // step 3: the briefing, on its own card (the Designer's "Write the briefing here." is no briefing)
  {
    std::string text = m.briefer ? text_of_cai(m.briefer->text) : std::string{};
    if (text.find_first_not_of(" \t\r\n") == std::string::npos || text == k_briefing_placeholder)
      text.clear();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, colours.card_bg);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, font * 0.5f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(font * 0.9f, font * 0.7f));
    if (ImGui::BeginChild("##briefing_card", ImVec2(0.0f, 0.0f), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding))
    {
      ImGui::PushStyleColor(ImGuiCol_Text, colours.card_text);
      ImGui::PushFont(nullptr, theme::help_font_size_cai());
      if (text.empty())
        ui_wrapped_text_cai("No briefing for this mission.", &theme::k_text_dim);
      else
        ui_wrapped_text_cai(text);
      ImGui::PopFont();
      ImGui::PopStyleColor();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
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
        ImGui::Text("#%d   %s   %d min   %s", e.slot, e.saved_at.c_str(), static_cast<int>(e.elapsed_sec / 60), e.active_leg.c_str());   // 102 fix4: its slot
        ImGui::SameLine();
        if (ui_button_cai(ICON_FA_PLAY " Go on from here", ImVec2(0, 0), !report.has_errors()))
        {
          mx::engine::checkpoint_file c;
          std::string                 error;
          if (mx::engine::load_checkpoint_cai(e.file, c, error))
          {
            m_flight.restore_cai(m, m_file, c, m_datarefs);
            if (m_generate != nullptr && m_flight.runner_cai() != nullptr)   // build 85: a generated mission goes on building
              m_generate->resume_cai(m_file, *m_flight.runner_cai());
          }
          else
            m_note = "Could not read the checkpoint: " + error;
        }
        // 102 fix1: delete this checkpoint (two clicks: the first arms it). Inside this row's
        // PushID (its file), so every row's button has its own ID.
        ImGui::SameLine();
        const std::string key   = mx::util::to_utf8_cai(e.file);
        const bool        armed = m_save_delete_file == key && ImGui::GetTime() - m_save_delete_at < k_save_delete_arm_sec;
        if (armed ? ui_color_button_cai(ICON_FA_TRASH " Delete?##delete_save", ImVec2(0, 0), theme::k_error)
                  : ui_button_cai(ICON_FA_TRASH "##delete_save"))
        {
          if (armed)
          {
            const auto done = mx::designer::delete_checkpoint_cai(e.file, m_saves_folder);   // 102 fix4: with the slot's copy
            mx::util::status_board_instance_cai().post_cai(done.ok ? mx::util::status_kind::info : mx::util::status_kind::warning, done.text);
            m_save_delete_file.clear();
            m_saves_listed = false;   // listed again next frame
          }
          else
          {
            m_save_delete_file = key;
            m_save_delete_at   = ImGui::GetTime();
          }
        }
        if (ImGui::IsItemHovered())
          ui_tooltip_cai(armed ? "Click again to delete this checkpoint" : "Delete this checkpoint (click twice)");
        ImGui::PopID();
        if (!m_saves_listed)
          break;   // the list changed: drawn again next frame
      }
    }
  }

  if (!m_note.empty())
    ui_wrapped_text_cai(m_note);
  ImGui::EndChild();

  // step 4: the big buttons (build 90: the quiet one and the main one, side by side)
  const float buttons_w = ImGui::GetContentRegionAvail().x - (stacked ? 0.0f : spacing.x);
  const ImVec2 move_size(stacked ? buttons_w : buttons_w * 0.42f, button_h);
  const ImVec2 start_size(stacked ? buttons_w : buttons_w - move_size.x, button_h);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, font * 0.5f);
  // build 96: Start moves the plane to the start when needed (v3's rule); this box keeps it where it is
  {
    const auto   plane    = m_sim.plane_cai();
    const bool   tied     = mx::engine::mission_tied_to_place_cai(m);   // 112 fix1
    const bool   needs    = mx::engine::start_needs_move_cai(plane, m.start, tied);
    const double distance = mx::engine::distance_m_cai({ plane.lat, plane.lon }, { m.start.lat, m.start.lon });
    ImGui::BeginGroup();
    ImGui::Dummy(ImVec2(move_size.x, 0.0f));
    ImGui::Checkbox("Start where the plane is", &m_start_where_plane_is);
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("Do not move the plane to the mission's start (it is not saved: each start asks again).");
    if (!m.start.heading_deg && !tied)   // 112 fix1: say why (the mission, not the box)
      ImGui::TextDisabled("%s", m.info.id.rfind("generated_", 0) == 0 ? "Made in the air (or away from an airport): it starts wherever the plane is."
                                                                      : "This mission starts wherever the plane is.");
    else if (!needs)
      ImGui::TextDisabled("The plane is at the start.");
    else
      ImGui::TextDisabled("%s", m_start_where_plane_is ? "The plane stays where it is." : fmt::format("Start moves the plane ({:.1f} km).", distance / 1000.0).c_str());
    ImGui::EndGroup();
  }
  if (!stacked)
    ImGui::SameLine();
  const bool can_start = !report.has_errors() && m_sim.is_ready_cai();   // not before X-Plane loaded the world
  ImGui::PushStyleColor(ImGuiCol_Text, colours.primary_tile_text);
  ImGui::PushFont(fonts::font_or_regular_cai(fonts::bold), ImGui::GetStyle().FontSizeBase * 1.1f);
  const bool start_clicked = ui_color_button_cai(ICON_FA_PLAY " Start the mission", start_size, colours.primary_tile, can_start);
  ImGui::PopFont();
  ImGui::PopStyleColor();
  ImGui::PopStyleVar();
  if (start_clicked)
    start_mission_cai(m, m_file);   // build 96: the one start
  if (!can_start)
  {
    ImGui::SameLine();
    ImGui::TextColored(theme::k_error_text, "Errors: open it in the Designer.");
  }
}

// ---- Generate (build 85; fix1 of 86: two steps and a fixed bar) ---------------------------

namespace
{
// build 86 fix1: the mission types (more come later: the step 1 grid grows)
struct generate_type_tile
{
  mx::generate::mission_type type;
  const char*                icon;
  const char*                title;
  const char*                text;
};
constexpr generate_type_tile k_generate_types[] = {
  { mx::generate::mission_type::medevac, ICON_FA_AMBULANCE, "Medevac", "Helicopter: pick up the injured and fly them to a hospital" },
  { mx::generate::mission_type::ga_explore, ICON_FA_PLANE, "GA: explore nearby airports", "Small planes: land at airfields around you" },
};
constexpr float k_generate_bar_button_em = 9.0f;   // the bar's buttons (x the font size)
constexpr float k_generate_bar_narrow_em = 40.0f;  // 111: narrower than this: the buttons as wide as their text
} // namespace

void user_panel_cai::ui_generate_cai()
{
  namespace mg = mx::generate;
  if (m_generate == nullptr)
  {
    ui_wrapped_text_cai("Generate is not available here.");
    return;
  }
  // 102 fix10: the last Generate's choices (kept in the settings) come back after a restart
  if (!m_gen_choices_restored)
  {
    m_gen_choices_restored = true;
    if (!m_settings.generate_last_choices.empty())
    {
      const auto saved = nlohmann::json::parse(m_settings.generate_last_choices, nullptr, false);
      if (saved.is_object())
      {
        m_gen_choices      = mg::choices_from_json_cai(saved);
        m_gen_choices.seed = 0;
        if (const auto kind = mg::start_kind_from_key_cai(saved.value("start_kind", std::string{})))
          m_gen_start_kind = *kind;
        m_gen_icao = saved.value("start_icao", std::string{});
        // 102 fix11: the distance step picked last (for the same mission / plane type)
        m_gen_step_for = saved.value("step_for", std::string{});
        m_gen_step_nm  = saved.value("step_nm", m_settings.generate_step_nm);
        LOG_INFO("ui: generate: the last choices are back ({}, legs {}{})", mg::mission_type_key_cai(m_gen_choices.type),
                 mg::legs_plan_key_cai(m_gen_choices.legs), m_gen_choices.reveal_one_at_a_time ? ", one at a time" : "");
      }
    }
  }
  const float font  = ImGui::GetFontSize();
  const auto  phase = m_generate->phase_cai();
  // build 93: a new result: show it, and mark its mission "new" in the Missions list
  if (static_cast<int>(phase) != m_gen_last_phase)
  {
    if (phase == mg::generate_phase::ready)
    {
      m_gen_show_choices = false;
      m_new_mission_file = m_generate->mission_file_cai();
      m_listed           = false;   // the list is read again (the new mission first)
    }
    m_gen_last_phase = static_cast<int>(phase);
  }
  const bool  viewing_steps = phase == mg::generate_phase::ready && m_gen_show_choices;
  // the body scrolls; the bar under it never does
  const float bar_h = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y * 3.0f;
  if (phase != mg::generate_phase::building_first && phase != mg::generate_phase::flying)
    ui_generate_steps_cai();
  if (ImGui::BeginChild("##gen_body", ImVec2(0.0f, -bar_h)))
  {
    switch (viewing_steps ? mg::generate_phase::idle : phase)
    {
      case mg::generate_phase::building_first:
        ImGui::Spacing();
        ImGui::TextUnformatted((ICON_FA_SPINNER " " + m_generate->building_text_cai()).c_str());   // leg by leg
        ui_wrapped_text_cai("Looking for places around you (the status bar shows each step). Searching OpenStreetMap on the web can take a few seconds.");
        break;
      case mg::generate_phase::ready: ui_generate_review_cai(); break;
      case mg::generate_phase::flying: ui_wrapped_text_cai("A generated mission is being flown: its legs are built as you chose."); break;
      default:
        if (m_gen_type_chosen && m_gen_on_advanced)
          ui_generate_advanced_cai();   // 110: step 3
        else if (m_gen_type_chosen)
          ui_generate_choices_cai();
        else
          ui_generate_types_cai();
        break;
    }
  }
  ImGui::EndChild();

  // the bar
  ImGui::Separator();
  // 111: a narrow window: the bar's buttons as wide as their text
  const ImVec2 button(ImGui::GetContentRegionAvail().x < font * k_generate_bar_narrow_em ? 0.0f : font * k_generate_bar_button_em, 0.0f);
  const bool   free_to_fly = m_sim.is_ready_cai() && m_flight.runner_cai() == nullptr;
  switch (viewing_steps ? mg::generate_phase::idle : phase)
  {
    case mg::generate_phase::building_first:
      if (ui_button_cai(ICON_FA_TIMES " Cancel", button))
        m_generate->cancel_cai();
      break;
    case mg::generate_phase::ready:
      if (ui_color_button_cai(ICON_FA_PLAY " Fly this mission", button, theme::k_saved, free_to_fly))
        fly_generated_cai();
      ImGui::SameLine();
      // build 93: the mission in the Missions list (its details, Start from there)
      if (ui_button_cai(ICON_FA_LIST " Open in missions", ImVec2(0.0f, 0.0f)))
      {
        m_listed = false;
        go_cai(nav::missions);
        if (!m_generate->mission_file_cai().empty())
          open_cai(m_generate->mission_file_cai());
      }
      ImGui::SameLine();
      ImGui::AlignTextToFramePadding();
      ImGui::TextDisabled("Back: the settings (this result stays)");   // fix2: the header's Back goes one step back
      break;
    case mg::generate_phase::flying:
      if (ui_button_cai(ICON_FA_PLANE " To the flight", button))
        go_cai(nav::flight);
      break;
    default:
      if (!m_gen_type_chosen)
      {
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("Pick what to fly.");
        break;
      }
      // 110: step 2 goes on to step 3 (Advanced); Generate works from both steps
      if (m_gen_on_advanced)
      {
        if (ui_button_cai(ICON_FA_ARROW_LEFT " Back##gen_adv_back"))
          m_gen_on_advanced = false;
        ImGui::SameLine();
        if (ui_button_cai(ICON_FA_UNDO " All off##gen_adv_reset"))
        {
          m_gen_advanced = mx::flightplan::advanced_options{};
          m_gen_adv_state.clear_texts_cai();
          m_settings.generate_advanced = mx::flightplan::advanced_to_json_cai(m_gen_advanced);
        }
        if (ImGui::IsItemHovered())
          ui_tooltip_cai("Back to X-Plane's own time, weight and weather");
        ImGui::SameLine();
      }
      else
      {
        if (ui_button_cai("Next: Advanced " ICON_FA_ARROW_RIGHT "##gen_adv_next"))
          m_gen_on_advanced = true;
        if (ImGui::IsItemHovered())
          ui_tooltip_cai("The date and time, the weight and the weather (all optional)");
        ImGui::SameLine();
      }
      if (ui_color_button_cai(viewing_steps ? ICON_FA_MAGIC " Generate again" : ICON_FA_MAGIC " Generate", button, theme::k_saved, free_to_fly))
      {
        if (viewing_steps)
          m_generate->clear_cai();   // build 93: the result is replaced only now
        start_generate_cai();
      }
      ImGui::SameLine();
      ImGui::AlignTextToFramePadding();
      if (!free_to_fly)
        ui_text_ellipsis_cai(m_flight.runner_cai() != nullptr ? "A mission is being flown." : "Waiting for X-Plane to load the world.", ImGui::GetContentRegionAvail().x,
                             &theme::k_text_dim);   // 111: cut at the end in a narrow bar
      else if (!m_gen_note.empty())
        ui_text_ellipsis_cai(m_gen_note, ImGui::GetContentRegionAvail().x, &theme::k_error_text);   // 111
      break;
  }
}

// build 93: the step bar: 1 What to fly, 2 Settings, 3 Result (each a button when it can be shown)
void user_panel_cai::ui_generate_steps_cai()
{
  namespace mg        = mx::generate;
  const auto& colours = theme::palette_cai();
  const float font    = ImGui::GetFontSize();
  const bool  ready   = m_generate->phase_cai() == mg::generate_phase::ready;
  const int   current = ready && !m_gen_show_choices ? 4 : m_gen_type_chosen ? (m_gen_on_advanced ? 3 : 2) : 1;   // 110: 3 = Advanced
  struct step_item
  {
    int         number;
    const char* label;
    bool        can;
  };
  const step_item steps[] = { { 1, "What to fly", true }, { 2, "Settings", m_gen_type_chosen }, { 3, "Advanced", m_gen_type_chosen }, { 4, "Result", ready } };
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, font);
  // 111: a narrow window: only the current step keeps its name (the others: their number, the
  // name in the tooltip)
  float full_w = 0.0f;
  for (const auto& item : steps)
    full_w += ImGui::CalcTextSize(fmt::format("{} {}", item.number, item.label).c_str()).x + ImGui::GetStyle().FramePadding.x * 2.0f + font * 1.6f;
  const bool short_names = full_w > ImGui::GetContentRegionAvail().x;
  for (const auto& item : steps)
  {
    if (item.number > 1)
    {
      ImGui::SameLine();
      ImGui::AlignTextToFramePadding();
      ImGui::TextDisabled(ICON_FA_CHEVRON_RIGHT);
      ImGui::SameLine();
    }
    const bool on = item.number == current;
    ImGui::PushStyleColor(ImGuiCol_Button, on ? colours.row_chosen : colours.soft_button);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, on ? colours.row_chosen : theme::k_button_hover);
    ImGui::PushStyleColor(ImGuiCol_Text, on ? colours.row_chosen_text : colours.soft_button_text);
    ImGui::BeginDisabled(!item.can);
    const bool named   = !short_names || on;
    const bool clicked = ImGui::Button(named ? fmt::format("{} {}##gen_step{}", item.number, item.label, item.number).c_str()
                                             : fmt::format("{}##gen_step{}", item.number, item.number).c_str());
    if (!named && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
      ui_tooltip_cai(item.label);
    if (clicked && !on)
    {
      if (item.number == 1)
      {
        m_gen_type_chosen  = false;
        m_gen_show_choices = true;
      }
      else if (item.number == 2 || item.number == 3)
      {
        m_gen_show_choices = true;
        m_gen_on_advanced  = item.number == 3;   // 110
      }
      else
        m_gen_show_choices = false;
    }
    ImGui::EndDisabled();
    ImGui::PopStyleColor(3);
  }
  ImGui::PopStyleVar();
  if (ready && m_gen_show_choices && !short_names)
  {
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("The result stays until you generate again.");
  }
}

// 110: Generate's step 3: the Advanced settings (the shared tabs; no flight plan: its departure
// and SimBrief's weights are greyed out)
const mx::flightplan::advanced_options& user_panel_cai::gen_advanced_cai()
{
  if (!m_gen_advanced_read)
  {
    m_gen_advanced      = mx::flightplan::advanced_from_json_cai(m_settings.generate_advanced);
    m_gen_advanced_read = true;
  }
  return m_gen_advanced;
}

void user_panel_cai::ui_generate_advanced_cai()
{
  gen_advanced_cai();
  ui_separator_help_cai("Advanced settings (optional)", "When the mission starts, what the plane carries, the weather. Generate works without them.", true);
  if (ui_advanced_tabs_cai("gen_adv", m_gen_advanced, nullptr, m_gen_adv_state))
    m_settings.generate_advanced = mx::flightplan::advanced_to_json_cai(m_gen_advanced);
  ImGui::Spacing();
  ui_wrapped_text_cai(mx::flightplan::advanced_summary_cai(m_gen_advanced), &theme::k_text_dim);
}

void user_panel_cai::ui_generate_types_cai()
{
  const auto& pal  = theme::palette_cai();
  const float font = ImGui::GetFontSize();
  if (!m_generate->failure_cai().empty())
    ui_wrapped_text_cai(m_generate->failure_cai(), &theme::k_error_text);
  ui_separator_help_cai("What to fly", nullptr, true);
  const int   columns = ImGui::GetContentRegionAvail().x > font * 34.0f ? 3 : 2;
  const float gap     = ImGui::GetStyle().ItemSpacing.x;
  const float tile_w  = (ImGui::GetContentRegionAvail().x - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns);
  int         column  = 0;
  float       tile_h  = font * k_tile_height_em;   // build 88: as tall as the longest text needs
  for (const auto& item : k_generate_types)
    tile_h = std::max(tile_h, tile_height_cai(item.title, item.text, tile_w));
  for (const auto& item : k_generate_types)
  {
    if (column > 0)
      ImGui::SameLine();
    ImGui::PushID(static_cast<int>(item.type));
    if (ui_tile_cai("##gen_type", item.icon, item.title, item.text, pal.card_bg, pal.card_text, ImVec2(tile_w, tile_h)))
    {
      m_gen_choices.type = item.type;
      m_gen_type_chosen  = true;
      m_gen_show_choices = true;   // build 93: with a result: its step 2 (step 3 stays)
      m_gen_on_advanced  = false;  // 110
      if (item.type == mx::generate::mission_type::ga_explore)
      {
        // build 96: a number of landings picked now (by the weights), so the pilot knows; "Random" stays
        const auto my_plane   = mx::db::plane_category_from_text_cai(m_sim.plane_type_guess_cai());
        const bool small_one  = !my_plane || *my_plane == mx::db::plane_category::props || m_gen_any_airfield;
        const auto range      = mx::generate::ga_landings_range_cai(small_one ? std::optional<mx::db::plane_category>(mx::db::plane_category::props) : my_plane);
        m_gen_choices.ga_landings = mx::generate::draw_landings_cai(range, std::random_device{}());
        m_gen_landings_random     = false;
        LOG_INFO("ui: generate: {} landings picked for the pilot", m_gen_choices.ga_landings);
      }
      m_gen_note.clear();
    }
    ImGui::PopID();
    column = (column + 1) % columns;
  }
  ImGui::TextDisabled("More mission types come later (cargo, oil rig, scenarios).");
  ui_generated_saves_cai();
}

namespace
{
// build 94: what an airport must have for a plane type (the database's rule)
std::string airport_rule_text_cai(mx::db::plane_category plane)
{
  using pc = mx::db::plane_category;
  switch (plane)
  {
    case pc::helos:          return "any airport or heliport";
    case pc::props:          return fmt::format("a runway of {} m or more", mx::db::k_need_props_rw_m);
    case pc::prop_floats:    return "a water runway";
    case pc::turboprops:     return fmt::format("a runway of {} m or more", mx::db::k_need_turboprops_rw_m);
    case pc::jets:           return fmt::format("a hard runway of {} m or more", mx::db::k_need_jets_rw_m);
    case pc::airliner:       return fmt::format("a hard runway of {} m or more and jet or terminal ramps", mx::db::k_need_airliner_rw_m);
    case pc::heavy_airliner: return fmt::format("a hard runway of {} m or more, wide enough, and E / F ramps", mx::db::k_need_heavy_rw_m);
  }
  return "";
}
} // namespace

// build 94: a distance range with - / + buttons (VR) and a step: "From [-] 30 nm [+]  To [-] 62 nm [+]";
// the values can still be dragged or typed (Ctrl+click). True when a value changed.
bool user_panel_cai::ui_range_steps_cai(const char* id, double& low, double& high, double lowest, double highest, double gap)
{
  const float font    = ImGui::GetFontSize();
  const float step    = static_cast<float>(m_gen_step_nm);
  bool        changed = false;
  ImGui::PushID(id);
  auto lmbda_value = [&](const char* label, double& value, double min_value, double max_value) {
    ImGui::PushID(label);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    ImGui::SameLine();
    const ImVec2 square(ImGui::GetFrameHeight() * 1.3f, 0.0f);
    if (ui_button_cai(ICON_FA_MINUS "##less", square))
    {
      value   = std::max(min_value, value - step);
      changed = true;
    }
    ImGui::SameLine(0.0f, font * 0.2f);
    float shown = static_cast<float>(value);
    ImGui::SetNextItemWidth(font * 5.5f);
    if (ImGui::DragFloat("##value", &shown, 0.5f, static_cast<float>(min_value), static_cast<float>(max_value), "%.0f nm", ImGuiSliderFlags_AlwaysClamp))
    {
      value   = shown;
      changed = true;
    }
    ImGui::SameLine(0.0f, font * 0.2f);
    if (ui_button_cai(ICON_FA_PLUS "##more", square))
    {
      value   = std::min(max_value, value + step);
      changed = true;
    }
    ImGui::PopID();
  };
  lmbda_value("From", low, lowest, highest - gap);
  ImGui::SameLine(0.0f, font);
  lmbda_value("To", high, lowest + gap, highest);
  ImGui::SameLine(0.0f, font);
  // the step (by plane: 5 GA, 50 jets, 100 airliners; 1 for Medevac calls; the pilot's pick stays
  // until the plane type changes)
  ImGui::AlignTextToFramePadding();
  ImGui::TextDisabled("Step");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(font * 6.0f);
  if (ImGui::BeginCombo("##step", fmt::format("{} nm", m_gen_step_nm).c_str()))
  {
    for (const int option : k_gen_step_choices_nm)
      if (ImGui::Selectable(fmt::format("{} nm", option).c_str(), option == m_gen_step_nm))
        m_gen_step_nm = option;
    ImGui::EndCombo();
  }
  ImGui::PopID();
  if (changed)
  {
    // the order stays: "to" at least "gap" above "from"
    high = std::clamp(high, lowest + gap, highest);
    low  = std::clamp(low, lowest, high - gap);
  }
  return changed;
}

void user_panel_cai::ui_generate_choices_cai()
{
  namespace mg      = mx::generate;
  // build 94: the - / + step until the pilot picks one; a new mission or plane type brings the
  // default back. 102 fix11: the default is the setting (5 nm), for every type; the pick is kept
  // with the last choices (a restart keeps it)
  auto lmbda_step_for = [this](const std::string& kind, int /*type_default_nm*/) {
    if (kind != m_gen_step_for)
    {
      m_gen_step_for = kind;
      m_gen_step_nm  = m_settings.generate_step_nm;
    }
  };
  const float font  = ImGui::GetFontSize();
  auto&       choices = m_gen_choices;
  const bool  medevac = choices.type == mg::mission_type::medevac;
  if (!m_generate->failure_cai().empty())
    ui_wrapped_text_cai(m_generate->failure_cai(), &theme::k_error_text);
  for (const auto& item : k_generate_types)
    if (item.type == choices.type)
    {
      ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase + 3.0f);
      ImGui::Text("%s %s", item.icon, item.title);
      ImGui::PopFont();
    }

  // step 1: the mission type's own choices
  const std::string plane = m_sim.plane_type_guess_cai();
  if (medevac)
  {
    ui_separator_help_cai("The call", nullptr, true);
    // the scenario: one of v3's, or any by weight (chosen again for each call)
    std::string preview = "Any (random, by weight)";
    std::string story;
    if (m_generate_data != nullptr)
      for (const auto& item : m_generate_data->scenarios)
        if (item.id == choices.scenario_id)
        {
          preview = item.title;
          story   = item.story;
        }
    ImGui::SetNextItemWidth(font * 18.0f);
    if (ImGui::BeginCombo("Scenario", preview.c_str()))
    {
      if (ImGui::Selectable("Any (random, by weight)", choices.scenario_id == mg::k_scenario_any))
        choices.scenario_id = mg::k_scenario_any;
      if (m_generate_data != nullptr)
        for (const auto& item : m_generate_data->scenarios)
          if (ImGui::Selectable(item.title.c_str(), choices.scenario_id == item.id))
            choices.scenario_id = item.id;
      ImGui::EndCombo();
    }
    // fix2: read the scenarios again (custom_medevac.json first), e.g. after editing it
    if (reload_generate_data)
    {
      ImGui::SameLine();
      if (ImGui::SmallButton(ICON_FA_SYNC_ALT "##gen_reload"))
      {
        reload_generate_data();
        if (m_generate_data == nullptr ||
            std::none_of(m_generate_data->scenarios.begin(), m_generate_data->scenarios.end(), [&](const auto& item) { return item.id == choices.scenario_id; }))
          choices.scenario_id = mg::k_scenario_any;
      }
      if (ImGui::IsItemHovered())
        ui_tooltip_cai(fmt::format("Read the scenarios again ({}). A custom_medevac.json next to medevac.json wins over it.",
                                   m_generate_data != nullptr ? m_generate_data->source_name : std::string("not found"))
                         .c_str());
    }
    if (m_generate_data != nullptr && m_generate_data->source_name.rfind(mg::k_custom_data_prefix, 0) == 0)
    {
      ImGui::SameLine();
      ImGui::AlignTextToFramePadding();
      ImGui::TextDisabled("(%s)", m_generate_data->source_name.c_str());
    }
    if (!story.empty())
      ui_wrapped_text_cai(story, &theme::k_text_dim);
    if (m_generate_data == nullptr)
      ui_wrapped_text_cai("The Medevac data (assets/templates/medevac.json) was not found: plain pick-ups, no accident scenes.", &theme::k_warn_text);
    // build 89: how far the calls are (from the base, then from the last hospital); build 94: - / +
    {
      lmbda_step_for("medevac", 1);
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted("Distance to the calls");
      ui_range_steps_cai("calls", choices.call_min_nm, choices.call_max_nm, mg::k_medevac_call_lowest_nm - 1.0, mg::k_medevac_call_highest_nm,
                         mg::k_range_min_gap_nm);
      ImGui::SameLine();
      ui_help_marker_cai("How far each call is from where you are then (the base, or the last hospital). Drag, or Ctrl+click to type. "
                         "The hospital is always the nearest one, up to 40 nm.");
    }
    // build 95: the exact spot of each call is not known: search for the scene
    ImGui::Checkbox("Unknown exact location (search for the scene)", &choices.unknown_location);
    ImGui::SameLine();
    ui_help_marker_cai("Each call's scene has no marker and no rings: a \"?\" marker is placed about half a mile away, and the maps "
                       "and the deck point at it. Search around it for the scene. A short hint comes 2 nm before the scene.");
    ImGui::TextDisabled("Landing places for helicopters.");
    choices.plane_type.clear();   // Medevac: always helicopters
  }
  else
  {
    ui_separator_help_cai("The flights", nullptr, true);
    // build 94: the airports follow the plane flown now (opt-out: any GA airfield)
    const auto my_plane  = mx::db::plane_category_from_text_cai(plane);
    const bool small_one = !my_plane || *my_plane == mx::db::plane_category::props;
    choices.plane_type   = (m_gen_any_airfield || small_one) ? std::string{} : plane;
    const auto flown      = choices.plane_type.empty() ? std::optional<mx::db::plane_category>(mx::db::plane_category::props) : my_plane;
    lmbda_step_for(mx::db::plane_category_text_cai(*flown), flown == mx::db::plane_category::jets ? 50
                                                         : (flown == mx::db::plane_category::airliner || flown == mx::db::plane_category::heavy_airliner) ? 100
                                                                                                                                                     : 5);
    // the landings: drawn by weight for the plane (or a number within its range)
    const auto range = mg::ga_landings_range_cai(flown);
    choices.ga_landings = std::clamp(choices.ga_landings, range.lowest, range.highest);
    const std::string random_label = range.highest > 2 ? "Random (mostly 1 or 2)" : "Random (mostly 1)";
    // build 96: radio buttons (each number, then Random); a number is picked for you when you choose GA
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Landings");
    for (int count = range.lowest; count <= range.highest; ++count)
    {
      ImGui::SameLine();
      if (ImGui::RadioButton(fmt::format("{}##landings", count).c_str(), !m_gen_landings_random && count == choices.ga_landings))
      {
        m_gen_landings_random = false;
        choices.ga_landings   = count;
      }
    }
    ImGui::SameLine();
    if (ImGui::RadioButton(random_label.c_str(), m_gen_landings_random))
      m_gen_landings_random = true;
    choices.ga_landings_random = m_gen_landings_random;
    ImGui::SameLine();
    ui_help_marker_cai(range.highest > 2 ? "Random: 1 or 2 most of the time (40% each), 3 sometimes (15%), 4 rarely (5%). The Result step shows the number."
                                         : "Jets and bigger: 1 or 2 landings. Random: 1 most of the time (80%), 2 sometimes (20%).");
    // build 89: the leg length, from / to; build 94: - / + and a step; jets fly farther
    const double highest = mg::ga_highest_leg_nm_cai(flown);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Leg length");
    ImGui::SameLine();
    ui_help_marker_cai("Each leg is between these distances (- / +, drag, or Ctrl+click to type). A wider range finds airports more easily.");
    choices.ga_max_leg_nm = std::clamp(choices.ga_max_leg_nm, mg::k_ga_min_max_leg_nm, highest);
    ui_range_steps_cai("legs", choices.ga_min_leg_nm, choices.ga_max_leg_nm, mg::k_ga_lowest_leg_nm, highest, mg::k_range_min_gap_nm);
    const auto ring = mg::ga_leg_range_cai(mg::leg_step{}, choices.ga_min_leg_nm, choices.ga_max_leg_nm, highest);
    ImGui::TextDisabled("Flight area: %.0f to %.0f nm per leg.", ring.min_nm, ring.max_nm);
    // the airports' rule
    ui_wrapped_text_cai(fmt::format("Airports for {}: {}. Mostly {}.", choices.plane_type.empty() ? std::string("GA planes") : "your plane (" + plane + ")",
                                    airport_rule_text_cai(*flown), (flown == mx::db::plane_category::jets || flown == mx::db::plane_category::airliner ||
                                                                   flown == mx::db::plane_category::heavy_airliner)
                                                                    ? "medium and large airports"
                                                                    : "small airfields, some medium, large ones rarely"),
                        &theme::k_text_dim);
    if (!small_one)
      ImGui::Checkbox("Any GA airfield (ignore my plane)", &m_gen_any_airfield);

    // build 93: the route's shape (kept in the settings)
    auto& shape_key = m_settings.generate_route_shape;
    auto& weights   = m_settings.generate_route_weights;
    if (weights.size() != 3)
      weights = { 25, 70, 5 };
    mg::route_shape shape = mg::route_shape_from_key_cai(shape_key).value_or(mg::k_default_route_shape);
    ImGui::SetNextItemWidth(font * 16.0f);
    if (ImGui::BeginCombo("Route shape", mg::route_shape_label_cai(shape)))
    {
      for (const auto option : { mg::route_shape::wander, mg::route_shape::straight_on, mg::route_shape::loop, mg::route_shape::custom })
        if (ImGui::Selectable(mg::route_shape_label_cai(option), option == shape))
        {
          shape     = option;
          shape_key = mg::route_shape_key_cai(option);
          LOG_INFO("ui: generate: route shape {}", shape_key);
        }
      ImGui::EndCombo();
    }
    ImGui::SameLine();
    ui_help_marker_cai("How likely each direction is from one airport to the next, measured from the way you flew in: "
                       "straight on (within 30\xC2\xB0), a turn (left or right), or back (within 60\xC2\xB0 of the way back). "
                       "A later airport is never close to an earlier stop when another one can be found.");
    if (shape == mg::route_shape::custom)
    {
      ImGui::SetNextItemWidth(font * 10.0f);
      ImGui::SliderInt("Straight on", &weights[0], 0, 100, "%d");
      ImGui::SetNextItemWidth(font * 10.0f);
      ImGui::SliderInt("Turns", &weights[1], 0, 100, "%d");
      ImGui::SetNextItemWidth(font * 10.0f);
      ImGui::SliderInt("Back", &weights[2], 0, 100, "%d");
    }
    const mg::route_weights custom{ weights[0], weights[1], weights[2] };
    const auto              used  = mg::route_weights_for_cai(shape, custom);
    const int               total = std::max(1, used.straight + used.turn + used.back);
    ImGui::TextDisabled("Each next airport: straight on %d%%, a turn %d%%, back %d%%%s.", used.straight * 100 / total, used.turn * 100 / total,
                        used.back * 100 / total, shape == mg::route_shape::loop ? " (turns go one way)" : "");
    choices.shape          = shape;
    choices.custom_weights = custom;
  }

  // step 2: the flight plan: how the legs are made and when they are shown
  ui_separator_help_cai("Flight plan", nullptr, true);
  ui_wrapped_text_cai("How the legs (waypoints) of your flight are made, and when you see them.", &theme::k_text_dim);
  int plan_choice = 0;
  if (choices.legs == mg::legs_plan::full)
    plan_choice = choices.reveal_one_at_a_time ? 1 : 0;
  else
    plan_choice = choices.legs == mg::legs_plan::on_the_way ? 2 : 3;
  ImGui::RadioButton("All legs made now: the whole route is shown", &plan_choice, 0);
  ImGui::RadioButton("All legs made now: each leg is shown when it starts", &plan_choice, 1);
  ImGui::RadioButton("Leg by leg: each one made on the way (about 5 nm before the target)", &plan_choice, 2);
  ImGui::RadioButton("Leg by leg: each one made after you finish the one before", &plan_choice, 3);
  choices.legs                 = plan_choice <= 1 ? mg::legs_plan::full : plan_choice == 2 ? mg::legs_plan::on_the_way : mg::legs_plan::after_each;
  choices.reveal_one_at_a_time = plan_choice == 1;

  // step 3: where it starts (build 86)
  ui_separator_help_cai("The start", nullptr, true);
  const auto plane_at = m_sim.plane_cai();
  int        start    = static_cast<int>(m_gen_start_kind);
  ImGui::RadioButton(plane_at.on_ground ? "Where the plane is" : "Where the plane is (in the air: the first leg starts as you fly)", &start,
                     static_cast<int>(mg::start_kind::plane_position));
  ImGui::RadioButton("A ramp for my plane at this airport (or the nearest one)", &start, static_cast<int>(mg::start_kind::ramp_here));
  ImGui::RadioButton("A ramp at this airport:", &start, static_cast<int>(mg::start_kind::chosen_airport));
  ImGui::SameLine();
  char icao[16] = {};
  m_gen_icao.copy(icao, sizeof(icao) - 1);
  ImGui::SetNextItemWidth(font * 6.0f);
  if (ImGui::InputTextWithHint("##gen_icao", "ICAO", icao, sizeof(icao), ImGuiInputTextFlags_CharsUppercase))
  {
    m_gen_icao = icao;
    start      = static_cast<int>(mg::start_kind::chosen_airport);
  }
  m_gen_start_kind = static_cast<mg::start_kind>(start);
  if (m_gen_start_kind != mg::start_kind::plane_position)
    ImGui::TextDisabled("The plane is moved to the ramp when you press \"Fly this mission\".");
}

void user_panel_cai::start_generate_cai()
{
  namespace mg = mx::generate;
  auto& choices = m_gen_choices;
  m_gen_note.clear();
  choices.seed = 0;   // a new one each time
  mx::db::xp_queries_cai queries;
  if (m_database != nullptr)
    queries.open_reader_cai(m_database->db_file_cai());
  std::mt19937 rng(std::random_device{}());
  // the ramp suits the mission type's plane (GA: the pilot's plane when they opted in)
  std::optional<mx::db::plane_category> category = mg::recipe_for_cai(choices.type).plane;
  if (choices.type != mg::mission_type::medevac && !choices.plane_type.empty())
    if (const auto chosen = mx::db::plane_category_from_text_cai(choices.plane_type))
      category = chosen;
  const auto found = mg::find_start_cai(queries, m_gen_start_kind, m_sim.plane_cai(), category, m_gen_icao, rng);
  if (!found.start)
  {
    m_gen_note = found.error;
    return;
  }
  m_gen_start_text = found.text;
  m_gen_air        = found.air;
  // 110: the Advanced settings, resolved now (a random time is picked now)
  {
    const auto&                options = gen_advanced_cai();
    const mx::flightplan::flight_plan none;
    std::tm                    now_local{};
    const std::time_t          now = std::time(nullptr);
    if (const std::tm* local = std::localtime(&now))
      now_local = *local;
    choices.start_time = mx::flightplan::pick_start_time_cai(options, none, found.start->lon, now_local, static_cast<std::uint32_t>(rng()));
    choices.payload_kg = mx::flightplan::start_payload_kg_cai(options, none);
    choices.fuel_kg    = mx::flightplan::start_fuel_kg_cai(options, none);
    // 114: the weather (a set picked now, or X-Plane's read now)
    const mx::weather::dataref_values current = options.weather == mx::weather::weather_choice::store ? m_sim.read_weather_cai() : mx::weather::dataref_values{};
    choices.weather = mx::flightplan::pick_mission_weather_cai(options, static_cast<std::uint32_t>(rng()), &current);
  }
  m_gen_pack_note.clear();
  // fix4: one slot in the missions folder, as v3 (random/mission/generated.json)
  m_generate->set_output_folder_cai(missions_folder_cai() / mx::util::from_utf8_cai(mg::k_generated_folder));
  // 102 fix10: these choices are the next session's too (without the seed)
  {
    auto kept = mg::choices_to_json_cai(choices);
    kept.erase("seed");
    kept.erase("start_time");   // 110: resolved each time
    kept.erase("payload_kg");
    kept.erase("fuel_kg");
    kept["start_kind"]               = mg::start_kind_key_cai(m_gen_start_kind);
    kept["start_icao"]               = m_gen_icao;
    kept["step_nm"]                  = m_gen_step_nm;    // 102 fix11
    kept["step_for"]                 = m_gen_step_for;
    m_settings.generate_last_choices = kept.dump();
  }
  if (m_generate->begin_cai(choices, *found.start, found.air))
    mx::util::status_board_instance_cai().info_cai(fmt::format("Generate: {} from {}", mg::recipe_for_cai(choices.type).title, found.text));
}

void user_panel_cai::set_world_loader_cai(mx::map::world_data_loader_cai* loader)
{
  m_world_loader = loader;
  m_result_map   = loader != nullptr ? std::make_unique<world_map_view_cai>(*loader) : nullptr;
  if (m_result_map)
  {
    m_result_map->show_clock      = false;
    m_result_map->show_status_bar = false;
    m_result_map->add_extra_tools = [this](tool_row_cai& row) {   // 114 fix1
      if (show_on_map)
        row.add_cai({ "open_big_map", 1, "Open on the big map",
                      [] { return tool_row_cai::text_button_width_cai(ICON_FA_EXPAND_ARROWS_ALT " Open on the big map"); },
                      [this](bool in_menu) {
                        if (in_menu ? tool_row_cai::menu_item_cai(ICON_FA_EXPAND_ARROWS_ALT, "Open on the big map")
                                    : ui_button_cai(ICON_FA_EXPAND_ARROWS_ALT " Open on the big map"))
                        {
                          show_on_map(m_result_points);
                          go_cai(nav::map);
                        }
                      },
                      true });
    };
    m_result_map->draw_layers = [this](ImDrawList* draw, bool /*hovered*/) {
      if (!m_result_sketch || !m_result_map)
        return;
      // a marker pen: the main stroke, then a lighter second pass
      auto lmbda_stroke = [&](const std::vector<mx::engine::geo_point>& line, ImU32 colour, float thickness) {
        std::vector<ImVec2> screen;
        screen.reserve(line.size());
        for (const auto& point : line)
          screen.push_back(m_result_map->to_screen_cai(point.lat, point.lon));
        if (screen.size() >= 2)
          draw->AddPolyline(screen.data(), static_cast<int>(screen.size()), colour, ImDrawFlags_None, thickness);
      };
      const float font = ImGui::GetFontSize();
      lmbda_stroke(m_result_sketch->stroke, IM_COL32(214, 48, 36, 220), std::max(2.0f, font * 0.18f));
      lmbda_stroke(m_result_sketch->stroke2, IM_COL32(214, 48, 36, 110), std::max(1.2f, font * 0.1f));
    };
  }
}

// build 95: the Result step's map: the start, and what may be seen: GA: the stops and the route
// (the legs shown now), else the leg distance ring; Medevac: the first call's search area, drawn
// by hand (never the spot itself), else the call distance ring around the base
void user_panel_cai::ui_result_map_cai()
{
  namespace mg = mx::generate;
  if (!m_result_map)
    return;
  const auto& plan    = m_generate->plan_cai();
  const auto  key     = fmt::format("{}#{}#{}", plan.mission_id, plan.reroll, plan.targets.size());
  const float font    = ImGui::GetFontSize();
  const float height  = std::clamp(ImGui::GetContentRegionAvail().x * 0.42f, font * 9.0f, font * 16.0f);
  if (key != m_result_key)
  {
    m_result_key = key;
    m_result_sketch.reset();
    m_result_points.clear();
    std::vector<map_overlay_item> items;
    map_overlay_item start;
    start.kind  = map_overlay_kind::plane;
    start.points.emplace_back(plan.start.lat, plan.start.lon);
    start.color = IM_COL32(40, 110, 220, 255);
    items.push_back(start);
    m_result_points.emplace_back(plan.start.lat, plan.start.lon);
    auto lmbda_ring = [&](double radius_nm) {
      map_overlay_item ring;
      ring.kind  = map_overlay_kind::ring;
      ring.color = IM_COL32(40, 110, 220, 150);
      for (const auto& point : mx::map::circle_points_cai({ plan.start.lat, plan.start.lon }, radius_nm * mx::engine::k_m_per_nm))
      {
        ring.points.emplace_back(point.lat, point.lon);
        m_result_points.emplace_back(point.lat, point.lon);
      }
      items.push_back(ring);
    };
    const bool shown = plan.choices.legs == mg::legs_plan::full && !plan.choices.reveal_one_at_a_time;
    if (plan.choices.type == mg::mission_type::medevac)
    {
      if (!plan.targets.empty())
      {
        m_result_sketch = mx::map::make_search_sketch_cai({ plan.targets.front().lat, plan.targets.front().lon }, plan.choices.seed + plan.reroll);
        for (const auto& point : m_result_sketch->stroke)
          m_result_points.emplace_back(point.lat, point.lon);
      }
      else
        lmbda_ring(plan.choices.call_max_nm);
    }
    else if (shown && !plan.targets.empty())
    {
      map_overlay_item route;
      route.kind  = map_overlay_kind::line;
      route.color = IM_COL32(40, 110, 220, 200);
      route.points.emplace_back(plan.start.lat, plan.start.lon);
      for (std::size_t index = 0; index < plan.targets.size(); ++index)
      {
        const auto& stop = plan.targets[index];
        route.points.emplace_back(stop.lat, stop.lon);
        m_result_points.emplace_back(stop.lat, stop.lon);
        map_overlay_item star;
        star.kind  = map_overlay_kind::star_big;
        star.label = fmt::format("{} {}", index + 1, stop.icao.empty() ? stop.name : stop.icao);
        star.points.emplace_back(stop.lat, stop.lon);
        items.push_back(star);
      }
      items.insert(items.begin(), route);
    }
    else
      lmbda_ring(plan.choices.ga_max_leg_nm);
    m_result_map->set_overlay_cai(std::move(items));
    // fit: the box of the points, with a margin
    double south = 90.0, north = -90.0, west = 180.0, east = -180.0;
    for (const auto& [lat, lon] : m_result_points)
    {
      south = std::min(south, lat);
      north = std::max(north, lat);
      west  = std::min(west, lon);
      east  = std::max(east, lon);
    }
    const double centre_lat = (south + north) * 0.5;
    const double span_lat   = std::max(0.05, north - south) * 1.3;
    const double span_lon   = std::max(0.05, (east - west) * std::cos(centre_lat * std::numbers::pi / 180.0)) * 1.3;
    const double width      = std::max(1.0, static_cast<double>(ImGui::GetContentRegionAvail().x));
    const float  ppd        = static_cast<float>(std::min(width / span_lon, static_cast<double>(height) / span_lat));
    m_result_map->center_on_cai(centre_lat, (west + east) * 0.5, ppd);
  }
  m_result_map->ui_draw_cai("##result_map", ImVec2(0.0f, height));
  if (m_result_sketch)
    ImGui::TextDisabled("The first call is somewhere in the marked area%s.", plan.choices.unknown_location ? " (search for the scene there)" : "");
}

void user_panel_cai::ui_generate_review_cai()
{
  const auto* generated = m_generate->mission_cai();
  if (generated == nullptr)
    return;
  const auto& plan = m_generate->plan_cai();
  ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase + 3.0f);
  ImGui::TextWrapped("%s", generated->info.title.c_str());
  ImGui::PopFont();
  if (generated->briefer)
    ui_wrapped_text_cai(text_of_cai(generated->briefer->text));
  ui_result_map_cai();   // build 95
  ui_separator_help_cai("The legs", "Build again from a leg: that leg and the legs after it are made again (Overpass is asked again).", true);
  int rebuild_from = -1;   // build 88
  for (std::size_t index = 0; index < generated->flight_plan.legs.size() && index < plan.targets.size(); ++index)
  {
    const auto& leg    = generated->flight_plan.legs[index];
    const auto& target = plan.targets[index];
    ImGui::PushID(static_cast<int>(index));
    ImGui::BulletText("Leg %zu: %s", index + 1, leg.title ? leg.title->c_str() : leg.id.c_str());
    if (!target.detail.empty() || !target.source.empty())
    {
      ImGui::SameLine();
      ImGui::TextDisabled("(%s%s%s)", target.detail.c_str(), target.detail.empty() || target.source.empty() ? "" : ", ", target.source.c_str());
    }
    // build 88: where the place came from when it is not the one wanted (Overpass did not answer)
    const std::string note = index < plan.notes.size() ? plan.notes[index] : std::string{};
    ImGui::BeginDisabled(!m_generate->can_rebuild_cai());
    if (!note.empty())
    {
      ImGui::Indent();
      ui_wrapped_text_cai(std::string(ICON_FA_EXCLAMATION_TRIANGLE " ") + note, &theme::k_warn_text);
      if (ImGui::SmallButton(ICON_FA_REDO " Build again from this leg"))
        rebuild_from = static_cast<int>(index);
      ImGui::Unindent();
    }
    else
    {
      ImGui::SameLine();
      if (ImGui::SmallButton(ICON_FA_REDO))
        rebuild_from = static_cast<int>(index);
      if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ui_tooltip_cai("Build again from this leg (a new place; the legs after it too)");
    }
    ImGui::EndDisabled();
    ImGui::PopID();
  }
  if (rebuild_from >= 0 && m_generate->rebuild_from_cai(rebuild_from))
    mx::util::status_board_instance_cai().info_cai(fmt::format("Generate: building again from leg {}", rebuild_from + 1));
  if (plan.more_steps_cai())
    ImGui::TextDisabled("The next legs are made while you fly.");
  else if (plan.choices.reveal_one_at_a_time)
    ImGui::TextDisabled("Each leg is shown when it starts.");
  // legs that found no place
  for (const auto& line : plan.skipped)
    ui_wrapped_text_cai(line, &theme::k_warn_text);
  // where it starts, and whether the plane is moved there
  ImGui::Spacing();
  ImGui::Text(ICON_FA_PLANE_DEPARTURE " Starts: %s", m_gen_start_text.empty() ? plan.start.name.c_str() : m_gen_start_text.c_str());
  // 110: what the Advanced settings set when the mission starts
  {
    std::string set;
    if (plan.choices.start_time)
      set += "Start: " + mx::flightplan::start_time_text_cai(*plan.choices.start_time);
    if (plan.choices.weather)   // 114
      set += std::string(set.empty() ? "" : " \xC2\xB7 ") + "Weather: " + mx::flightplan::weather_text_cai(*plan.choices.weather);
    if (plan.choices.payload_kg)
      set += (set.empty() ? "" : "  \xC2\xB7  ") + std::string("Payload ") + mx::flightplan::weight_text_cai(*plan.choices.payload_kg);
    if (plan.choices.fuel_kg)
      set += (set.empty() ? "" : "  \xC2\xB7  ") + std::string("Fuel ") + mx::flightplan::weight_text_cai(*plan.choices.fuel_kg);
    if (!set.empty())
      ui_wrapped_text_cai(ICON_FA_SLIDERS_H " " + set, &theme::k_text_dim);
  }
  if (mx::generate::plane_needs_move_cai(m_sim.plane_cai(), plan.start, plan.air_start))
    ImGui::TextColored(theme::k_warn_text, "The plane will be moved there (%.1f km away).",
                       mx::engine::distance_m_cai({ m_sim.plane_cai().lat, m_sim.plane_cai().lon }, { plan.start.lat, plan.start.lon }) / 1000.0);
  // fix4: where it is saved; an opt-in copy as its own mission pack
  ImGui::Spacing();
  // build 89: say plainly that this is the missions folder (Custom Scenery/missionx_v4), not the plugin's
  ui_wrapped_text_cai(fmt::format("Saved in your missions folder ({}) as {} (the next Generate replaces it).", mx::util::to_utf8_cai(missions_folder_cai()),
                                  in_missions_text_cai(m_generate->mission_file_cai(), missions_folder_cai())),
                      &theme::k_text_dim);
  if (ImGui::SmallButton(ICON_FA_SAVE " Keep it as its own mission pack"))
  {
    std::string error;
    const auto  file = m_generate->save_as_pack_cai(missions_folder_cai(), error);
    m_gen_pack_note  = file.empty() ? error
                                    : fmt::format("Saved in your missions folder as {}",
                                                  in_missions_text_cai(file, missions_folder_cai()));
    m_listed         = false;   // the Missions list shows it
    mx::util::status_board_instance_cai().post_cai(file.empty() ? mx::util::status_kind::warning : mx::util::status_kind::info, m_gen_pack_note);
  }
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("A copy in your missions folder, in a folder of its own (never replaced): fly it again from Load a mission, or open it in the Designer");
  if (!m_gen_pack_note.empty())
    ui_wrapped_text_cai(m_gen_pack_note, &theme::k_text_dim);
}

void user_panel_cai::fly_generated_cai()
{
  const auto* generated = m_generate->mission_cai();
  if (generated == nullptr)
    return;
  start_mission_cai(*generated, m_generate->mission_file_cai());   // build 96: the one start
  m_gen_saves_listed = false;
}

// build 96: the one start for every screen (Generate, Missions): the plane moved to the start when
// needed (v3's rule; "Start where the plane is" keeps it), then the flight, and Generate follows a
// generated mission from anywhere (its plan next to the file: legs made on the way); the pauses
// between legs are in the mission file ("wait_after")
// 112: Start: a "Get ready" card while the start runs over the next ticks of the logic loop
// (outside any window's drawing): step 1 moves the plane; step 2, once X-Plane has it at the
// start (or after k_start_move_wait_sec), starts the flight (the time is set there, after the
// move). The card stays at least k_start_card_min_sec.
void user_panel_cai::start_mission_cai(const mx::mission::mission& m, const std::filesystem::path& file)
{
  if (m_starting)
    return;   // one start at a time
  if (before_mission_use)
    before_mission_use();
  m_starting.emplace();
  m_starting->m        = m;
  m_starting->file     = file;
  m_starting->began_at = mx::util::os_clock_sec_cai();   // 113: the os clock (the card is the pilot's)
  m_starting->category = mx::designer::category_for_cai(m.info.plane_type.value_or(""), m.info.id);
  const bool stay      = m_start_where_plane_is;
  m_start_where_plane_is = false;   // each start asks again
  // 113: the first step waits while X-Plane settles after a load (at most the give-up limit)
  m_after.when_cai("start: move", mx::util::os_clock_sec_cai(), [this]() { return !m_sim.settling_cai(); }, [this, stay]() {
    if (!m_starting)
      return;
    auto& board = mx::util::status_board_instance_cai();
    const auto& start = m_starting->m.start;
    bool moved = false;
    if (!stay && mx::engine::start_needs_move_cai(m_sim.plane_cai(), start, mx::engine::mission_tied_to_place_cai(m_starting->m)))
    {
      std::string note;
      moved = mx::engine::move_to_start_cai(m_sim, start, note);
      board.post_cai(moved ? mx::util::status_kind::info : mx::util::status_kind::warning, note);
      // 114 fix1: a long move loads scenery inside the call (and X-Plane goes on loading after
      // it): settle again from now, on the sim clock (it stands still while X-Plane loads)
      if (moved)
        m_sim.loaded_cai();
    }
    else
      LOG_INFO("mission: start: the plane is not moved ({})", stay ? "the pilot's choice" : !start.heading_deg ? "the start is where the plane is" : "at the start");
    // step 2: once X-Plane has settled and reports the plane at the start (its local time follows
    // the place). 114 fix1: the wait counts X-Plane seconds after the settle (the computer's
    // clock ran on while X-Plane loaded scenery, and gave up too early); the os clock only as the
    // last limit
    const double target_lat = start.lat;
    const double target_lon = start.lon;
    auto         settled_at = std::make_shared<double>(-1.0);
    m_after.when_cai(
        "start: the flight", mx::util::os_clock_sec_cai(),
        [this, moved, target_lat, target_lon, settled_at]() {
          if (!moved)
            return true;
          if (m_sim.settling_cai())
            return false;
          const double sim_now = m_sim.sim_time_sec_cai();
          if (*settled_at < 0.0)
            *settled_at = sim_now;
          const auto plane = m_sim.plane_cai();
          if (mx::engine::distance_m_cai({ plane.lat, plane.lon }, { target_lat, target_lon }) < k_start_near_m)
            return true;
          if (sim_now - *settled_at >= k_start_move_wait_sec)
          {
            LOG_WARN("mission: start: X-Plane did not report the plane at the start {} X-Plane seconds after it settled; starting anyway", k_start_move_wait_sec);
            return true;
          }
          return false;
        },
        [this]() { start_flight_now_cai(); }, mx::util::k_settle_give_up_sec * 2.0, [this]() {
          LOG_WARN("mission: start: X-Plane was busy for {} s; starting anyway", mx::util::k_settle_give_up_sec * 2.0);
          start_flight_now_cai();
        });
  }, mx::util::k_settle_give_up_sec * 2.0);   // the settle gate itself ends by k_settle_give_up_sec
}

// 112: one logic-loop tick (the plugin's loop, the test app's loop)
void user_panel_cai::tick_cai()
{
  m_after.run_cai(mx::util::os_clock_sec_cai());   // 113: give-up limits on the os clock
  if (m_starting && m_starting->flight_started && mx::util::os_clock_sec_cai() - m_starting->began_at >= k_start_card_min_sec)
    m_starting.reset();   // the card closes
}

bool user_panel_cai::wants_fast_ticks_cai() const
{
  return m_starting.has_value() || !m_after.empty_cai();
}

// 112: the start's second step (the rest of the old start_mission_cai)
void user_panel_cai::start_flight_now_cai()
{
  if (!m_starting)
    return;
  const mx::mission::mission      m    = m_starting->m;
  const std::filesystem::path     file = m_starting->file;
  m_starting->flight_started           = true;
  auto& board                          = mx::util::status_board_instance_cai();
  m_flight.start_cai(m, mx::mission::io::pack_folder_cai(file), false, file);
  // 108: the mission's route into X-Plane's GPS / FMS (opt-in: gps.auto_load_to_fms + fms_file)
  if (m.flight_plan.gps && m.flight_plan.gps->auto_load_to_fms.value_or(false) && m.flight_plan.gps->fms_file)
  {
    std::ifstream     in(file.parent_path() / mx::util::from_utf8_cai(*m.flight_plan.gps->fms_file), std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const bool        loaded = !text.empty() && m_sim.load_fms_cai(text);
    LOG_INFO("mission: the route {} into the GPS ({})", loaded ? "was loaded" : "could not be loaded", *m.flight_plan.gps->fms_file);
    if (loaded)
      board.info_cai("The route is in the GPS. Add-on FMCs may need it loaded by hand.");
    else
      board.warn_cai("The route could not be loaded into the GPS.");
  }
  if (auto* runner = m_flight.runner_cai(); runner != nullptr && m_generate != nullptr)
  {
    // Generate's current result: it follows as it is; another generated mission: its plan is read
    const bool current = m_generate->phase_cai() == mx::generate::generate_phase::ready && m_generate->mission_file_cai() == file;
    if (current)
      m_generate->flight_started_cai(*runner);
    else if (m_generate->resume_cai(file, *runner))
      LOG_INFO("generate: follows {} (its plan was next to the mission)", mx::util::to_utf8_cai(file));
  }
  board.info_cai(fmt::format("Mission started: {}", m.info.title));   // fix4
}

void user_panel_cai::ui_generated_saves_cai()
{
  if (m_saves_folder.empty())
    return;
  if (!m_gen_saves_listed)
  {
    m_gen_saves.clear();
    for (auto& entry : mx::engine::list_checkpoints_cai(m_saves_folder, ""))
      if (entry.mission_id.rfind("generated_", 0) == 0)
        m_gen_saves.push_back(std::move(entry));
    m_gen_saves_listed = true;
  }
  if (m_gen_saves.empty())
    return;
  ui_separator_help_cai("Go on with a generated mission", nullptr, true);
  for (const auto& entry : m_gen_saves)
  {
    ImGui::PushID(mx::util::to_utf8_cai(entry.file).c_str());
    ImGui::AlignTextToFramePadding();
    ImGui::Text("%s   #%d   %s   %d min   %s", entry.mission_title.c_str(), entry.slot, entry.saved_at.c_str(), static_cast<int>(entry.elapsed_sec / 60),
                entry.active_leg.c_str());
    ImGui::SameLine();
    // build 89 fix1: delete this checkpoint and its own copy of the mission
    {
      const auto        copy = entry.file.parent_path() / entry.file.stem();   // 102 fix4: the slot's copy
      const std::string why  = m_flight.flies_from_cai(copy) ? "It is being flown: stop it first" : std::string{};
      if (ui_delete_button_cai(mx::util::to_utf8_cai(entry.file), m_delete_armed, m_delete_armed_at, why))
      {
        const auto done = mx::designer::delete_checkpoint_cai(entry.file, m_saves_folder);
        mx::util::status_board_instance_cai().post_cai(done.ok ? mx::util::status_kind::info : mx::util::status_kind::warning, done.text);
        m_gen_saves_listed = false;
      }
      ImGui::SameLine();
    }
    if (ui_button_cai(ICON_FA_PLAY " Go on", ImVec2(0, 0), m_flight.runner_cai() == nullptr && m_sim.is_ready_cai()))
    {
      mx::engine::checkpoint_file checkpoint;
      std::string                 error;
      if (!mx::engine::load_checkpoint_cai(entry.file, checkpoint, error))
        m_gen_note = "Could not read the checkpoint: " + error;
      else
      {
        const auto file   = mx::util::from_utf8_cai(checkpoint.mission_file);
        const auto loaded = mx::mission::io::load_mission_cai(file, m_checker, m_finder);
        if (!loaded.parsed || loaded.report.has_errors())
          m_gen_note = "The generated mission file could not be read: " + checkpoint.mission_file;
        else
        {
          if (before_mission_use)
            before_mission_use();
          m_flight.restore_cai(loaded.data, file, checkpoint, m_datarefs);
          if (auto* runner = m_flight.runner_cai())
            m_generate->resume_cai(file, *runner);
          go_cai(nav::flight);
        }
      }
    }
    ImGui::PopID();
  }
  if (!m_gen_note.empty())
    ui_wrapped_text_cai(m_gen_note, &theme::k_error_text);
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
  const bool ok    = r->state_cai() == mx::engine::run_state::success;
  const bool early = r->state_cai() == mx::engine::run_state::ended_early;   // build 86: "End now"
  ui_status_strip_cai(ok      ? std::string(ICON_FA_CHECK "  Mission complete")
                      : early ? std::string(ICON_FA_FLAG_CHECKERED "  Mission ended early")
                              : ICON_FA_TIMES "  Mission " + std::string(mx::engine::run_state_name_cai(r->state_cai())),
                      ok ? theme::k_saved : early ? theme::k_changed : theme::k_error, early ? theme::k_text_on_warn : theme::k_text_on_color);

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
