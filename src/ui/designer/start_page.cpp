// =====================================================================================
// ui/designer/start_page.cpp
// Developer: Snagar.Dev
//
// Role:
//   Draws the Designer's start page (see start_page.hpp).
// =====================================================================================

#include "ui/designer/start_page.hpp"

#include <algorithm>

#include "core/db/xp_db_service.hpp"
#include "ui/common/settings_panel.hpp"

#include <chrono>
#include <ctime>

#include <IconsFontAwesome5.h>
#include <fmt/format.h>
#include <imgui.h>

#include "core/util/utf8_path.hpp"
#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"

namespace mx::ui
{
namespace
{

// "2026-12-16" for a file's last change ("" when unknown).
std::string file_date_cai(const std::filesystem::path& file)
{
  std::error_code ec;
  const auto      ft = std::filesystem::last_write_time(file, ec);
  if (ec)
    return {};
  // file_clock -> system_clock without clock_cast (not on every compiler yet)
  const auto sys = std::chrono::time_point_cast<std::chrono::system_clock::duration>(ft - std::filesystem::file_time_type::clock::now()
                                                                                       + std::chrono::system_clock::now());
  const std::time_t t = std::chrono::system_clock::to_time_t(sys);
  std::tm           tm{};
#if defined(_WIN32)
  localtime_s(&tm, &t);
#else
  localtime_r(&t, &tm);
#endif
  return fmt::format("{:04}-{:02}-{:02}", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
}

} // namespace

void start_page_cai::ui_draw_cai()
{
  // step 1: the recent list, read when the page appears
  const int frame = ImGui::GetFrameCount();
  if (frame - m_seen_frame > 1)
  {
    m_recent = mx::designer::recent_missions_cai(m_session.settings_cai().recent_missions, k_start_recent_count);
    m_dates.clear();
    for (const auto& e : m_recent)
      m_dates.push_back(file_date_cai(e.file));
  }
  m_seen_frame = frame;

  // step 2: what this is
  ImGui::Spacing();
  ImGui::PushFont(nullptr, ImGui::GetFontSize() * 1.25f);
  ImGui::TextUnformatted("Mission-X Designer");
  ImGui::PopFont();
  ui_wrapped_text_cai("Create a new mission that starts where your plane is now, or open a mission to keep working on it. "
                      "Nothing can be edited until a mission is open.",
                      &theme::k_text_dim);
  ImGui::Spacing();

  // step 3: New / Open (the toolbar's popups)
  const float w = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2.0f;
  if (ui_color_button_cai(ICON_FA_FILE " New mission", ImVec2(w, ImGui::GetFrameHeight() * 1.8f), theme::k_saved))
    m_session.request_new_cai();
  ImGui::SameLine();
  if (ui_button_cai(ICON_FA_FOLDER_OPEN " Open...", ImVec2(w, ImGui::GetFrameHeight() * 1.8f)))
    m_session.request_open_cai();
  ImGui::Spacing();

  // step 3b (M1a-2): the airport database, the same line as the Missions window
  if (m_session.database != nullptr)
  {
    const auto  stage = m_session.database->status_cai().stage;
    const auto& color = stage == mx::db::build_stage::failed ? theme::k_error_text : theme::k_text_dim;
    ui_wrapped_text_cai(database_status_line_cai(*m_session.database), &color);
    ImGui::Spacing();
  }

  // step 4: the recent missions
  ui_separator_help_cai("Recent missions", nullptr, true);
  if (m_recent.empty())
  {
    ImGui::TextColored(theme::k_text_dim, "No recent missions yet.");
    return;
  }
  const std::string last = m_session.settings_cai().last_mission;
  const float       line  = ImGui::GetTextLineHeight();
  const float       row_h = line * 2.0f + 12.0f;
  ImDrawList*       draw  = ImGui::GetWindowDrawList();
  for (std::size_t i = 0; i < m_recent.size(); ++i)
  {
    const auto&       e       = m_recent[i];
    const bool        is_last = !last.empty() && mx::util::from_utf8_cai(last) == e.file;
    const std::string title   = e.readable && !e.title.empty() ? e.title : e.name;
    const std::string sub     = fmt::format("{}   {}{}", e.name, m_dates[i], e.readable ? "" : "   (cannot be read)");

    // one row: a button the width of the page, the two lines drawn on it
    ImGui::PushID(static_cast<int>(i));
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const bool   clicked = ImGui::InvisibleButton("##recent", ImVec2(ImGui::GetContentRegionAvail().x, row_h));
    const bool   hovered = ImGui::IsItemHovered();
    const ImVec2 p1      = ImGui::GetItemRectMax();
    // build 37: the trash area is part of the row (no second item on top: ImGui gave the click to the row, FIXES D78)
    const float  side    = ImGui::GetFontSize() + 8.0f;
    const ImVec2 t0(p1.x - side - 8.0f, p0.y + (row_h - side) * 0.5f);
    const ImVec2 t1(t0.x + side, t0.y + side);
    const bool   on_trash = hovered && ImGui::IsMouseHoveringRect(t0, t1);
    draw->AddRectFilled(p0, p1, ImGui::GetColorU32(hovered ? ImGuiCol_HeaderHovered : ImGuiCol_FrameBg), 6.0f);
    draw->AddText(ImVec2(p0.x + 10.0f, p0.y + 5.0f), ImGui::GetColorU32(ImGuiCol_Text), title.c_str());
    if (is_last)
    {
      const float tx = p0.x + 10.0f + ImGui::CalcTextSize(title.c_str()).x + 10.0f;
      draw->AddText(ImVec2(tx, p0.y + 5.0f), ImGui::ColorConvertFloat4ToU32(theme::k_saved), "last open");
    }
    draw->AddText(ImVec2(p0.x + 10.0f, p0.y + 7.0f + line), ImGui::ColorConvertFloat4ToU32(theme::k_text_dim), sub.c_str());
    bool removed = false;
    if (hovered)
    {
      // remove it from the list (not the file), shown while the row is pointed at
      if (on_trash)
        draw->AddRectFilled(t0, t1, ImGui::GetColorU32(theme::k_error), 4.0f);
      const ImVec2 isz = ImGui::CalcTextSize(ICON_FA_TRASH);
      draw->AddText(ImVec2(t0.x + (side - isz.x) * 0.5f, t0.y + (side - isz.y) * 0.5f),
                    ImGui::GetColorU32(on_trash ? theme::k_text_on_color : theme::k_text), ICON_FA_TRASH);
      ui_tooltip_cai(on_trash ? "Remove from this list (the mission file stays where it is)" : mx::util::to_utf8_cai(e.file).c_str());
      if (clicked && on_trash)
      {
        auto&      list = m_session.settings_cai().recent_missions;
        const auto me   = mx::util::to_utf8_cai(e.file);
        list.erase(std::remove(list.begin(), list.end(), me), list.end());
        removed      = true;
        m_seen_frame = -10;   // read the list again
      }
    }
    if (clicked && !removed && !m_session.open_cai(e.file))
      m_seen_frame = -10;   // read the list again (the file may be gone)
    ImGui::PopID();
    if (removed)
      break;   // the list changed: draw it again next frame
  }
}

} // namespace mx::ui
