// =====================================================================================
// ui/flight/flight_panel.cpp
// Developer: Snagar.Dev
//
// Role:
//   Draws the Mission window (see flight_panel.hpp).
// =====================================================================================

#include "ui/flight/flight_panel.hpp"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <map>
#include <string>

#include <IconsFontAwesome5.h>
#include <fmt/format.h>
#include <imgui.h>

#include "core/log/log.hpp"
#include "core/util/status_board.hpp"
#include "ui/common/label_colors.hpp"
#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"

namespace mx::ui
{
namespace
{

using namespace mx::engine;

// "mm:ss".
std::string clock_text_cai(double seconds)
{
  const int s = static_cast<int>(seconds);
  return fmt::format("{:02}:{:02}", s / 60, s % 60);
}

ImVec4 state_color_cai(run_state s)
{
  switch (s)
  {
    case run_state::running: return theme::k_button;
    case run_state::success: return theme::k_saved;
    case run_state::fail:    return theme::k_error;
    case run_state::ended_early: return theme::k_changed;   // build 86
    default:                 return theme::k_button_off;
  }
}

} // namespace


std::size_t flight_panel_cai::activity_signature_cai() const
{
  const auto* runner = m_flight.runner_cai();
  if (runner == nullptr)
    return 0;
  std::size_t signature = std::hash<const void*>{}(runner);
  auto lmbda_mix = [&signature](std::size_t value) { signature ^= value + 0x9e3779b97f4a7c15ULL + (signature << 6) + (signature >> 2); };
  if (const auto& message = runner->message_cai())
    lmbda_mix(std::hash<std::string>{}(message->text));
  lmbda_mix(runner->queued_messages_cai());
  if (const auto* leg = runner->active_leg_cai())
  {
    lmbda_mix(std::hash<std::string>{}(leg->id));
    std::size_t done = 0;
    for (const auto& task : leg->tasks)
      done += task.state == task_state::done ? 1 : 0;
    lmbda_mix(done);
  }
  lmbda_mix(static_cast<std::size_t>(runner->state_cai()));
  lmbda_mix(runner->waiting_for_leg_cai() ? 1u : 0u);   // build 85: waiting for a generated leg
  lmbda_mix(runner->mission_cai().flight_plan.legs.size());
  return signature;
}

void flight_panel_cai::set_main_open_cai(bool open)
{
  if (m_main_open && !open)
    m_main_closed_now = true;
  m_main_open = open;
}

std::optional<bool> flight_panel_cai::visibility_request_cai(bool visible)
{
  const double now       = ui_clock_now_cai();
  const auto*  runner    = m_flight.runner_cai();
  if (runner == nullptr || m_in_vr || m_main_open)
  {
    m_main_closed_now = false;
    return visible ? std::optional<bool>(false) : std::nullopt;
  }
  if (m_main_closed_now)   // fix1: the Mission-X window closed during a flight: the small deck takes over
  {
    m_main_closed_now = false;
    m_signature       = activity_signature_cai();
    m_activity_at     = now;
    if (!visible)
      return true;
  }
  const std::size_t signature = activity_signature_cai();
  if (signature != m_signature)
  {
    m_signature   = signature;
    m_activity_at = now;
    if (!visible)
    {
      LOG_DEBUG("ui: deck: shown (something new)");
      return true;
    }
  }
  if (!visible || !m_settings.deck_auto_hide)
    return std::nullopt;
  // a message waits for Next, the mission ended, or Details is open: it stays
  if (runner->message_cai() || runner->is_finished_cai() || m_details)
    return std::nullopt;
  if (now - std::max(m_activity_at, m_hover_at) > k_deck_hide_sec)
  {
    LOG_DEBUG("ui: deck: hidden after {:.0f} s with nothing new", k_deck_hide_sec);
    return false;
  }
  return std::nullopt;
}

void flight_panel_cai::ui_draw_cai()
{
  // the deck's own colours over the whole window
  const auto&  pal = theme::palette_cai();
  const ImVec2 at  = ImGui::GetWindowPos();
  const ImVec2 dim = ImGui::GetWindowSize();
  ImGui::GetWindowDrawList()->AddRectFilled(at, ImVec2(at.x + dim.x, at.y + dim.y), ImGui::GetColorU32(pal.deck_bg));
  if (ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem))
    m_hover_at = ui_clock_now_cai();
  ImGui::PushStyleColor(ImGuiCol_Text, pal.deck_text);
  ImGui::PushStyleColor(ImGuiCol_TextDisabled, pal.deck_dim);
  ui_deck_body_cai(false);
  ImGui::PopStyleColor(2);
}

void flight_panel_cai::ui_deck_body_cai(bool big, bool in_main)
{
  const auto& pal    = theme::palette_cai();
  auto*       runner = m_flight.runner_cai();
  if (runner == nullptr)
  {
    ui_wrapped_text_cai("No mission is being flown.");
    return;
  }
  const auto&  mission = runner->mission_cai();
  const float  font    = ImGui::GetFontSize();
  const ImVec2 button(0.0f, big ? ImGui::GetFrameHeight() * 1.8f : 0.0f);

  // step 1: the header
  {
    int leg_number = 0;
    if (const auto* leg = runner->active_leg_cai())
      for (std::size_t index = 0; index < mission.flight_plan.legs.size(); ++index)
        if (mission.flight_plan.legs[index].id == leg->id)
          leg_number = static_cast<int>(index) + 1;
    const std::string chip   = leg_number > 0 ? fmt::format("Leg {} of {}", leg_number, mission.flight_plan.legs.size()) : std::string(run_state_name_cai(runner->state_cai()));
    float             right  = chip_width_cai(chip.c_str()) + ImGui::GetStyle().ItemSpacing.x;
    if (!big && !in_main)
      right += (ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x) * 2.0f;
    ImGui::AlignTextToFramePadding();
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase + (big ? 6.0f : 1.0f));
    ui_text_ellipsis_cai(mission.info.title, std::max(font * 4.0f, ImGui::GetContentRegionAvail().x - right));
    ImGui::PopFont();
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetContentRegionMax().x - right + ImGui::GetStyle().ItemSpacing.x));
    ui_chip_cai(chip.c_str(), m_flight.is_test_cai() ? theme::k_changed : state_color_cai(runner->state_cai()));
    if (!big && !in_main)
    {
      ImGui::SameLine();
      bool pinned = !m_settings.deck_auto_hide;
      if (ui_icon_toggle_cai("##deck_pin", ICON_FA_THUMBTACK, pinned))
      {
        m_settings.deck_auto_hide = !pinned;
        LOG_INFO("ui: deck: auto-hide {}", m_settings.deck_auto_hide ? "on" : "off");
      }
      if (ImGui::IsItemHovered())
        ui_tooltip_cai(pinned ? "Pinned: the deck stays open (click: hide it when nothing is new)"
                              : "The deck hides itself and comes back when something needs you (click: keep it open)");
      ImGui::SameLine();
      if (ImGui::Button(ICON_FA_EXPAND_ALT "##deck_main", ImVec2(ImGui::GetFrameHeight(), 0.0f)) && show_main)
        show_main();
      if (ImGui::IsItemHovered())
        ui_tooltip_cai("Open the Mission-X window");
    }
  }

  // step 2: the end, a message, or what to do now
  if (runner->is_finished_cai())
  {
    const bool ok    = runner->state_cai() == run_state::success;
    const bool early = runner->state_cai() == run_state::ended_early;   // build 86
    ui_status_strip_cai(ok      ? std::string(ICON_FA_CHECK "  Mission complete")
                        : early ? std::string(ICON_FA_FLAG_CHECKERED "  Mission ended early")
                                : ICON_FA_TIMES "  Mission ended: " + std::string(run_state_name_cai(runner->state_cai())),
                        ok ? theme::k_saved : early ? theme::k_changed : theme::k_error, early ? theme::k_text_on_warn : theme::k_text_on_color);
    ImGui::Text(ICON_FA_CLOCK " %s", clock_text_cai(runner->elapsed_sec_cai()).c_str());
    if (runner->score_cai().used)
    {
      ImGui::SameLine();
      ImGui::Text("Score: %.0f%%", runner->score_cai().percent);
    }
    if (ui_button_cai(ICON_FA_TIMES " Close", button))
      m_flight.clear_cai();
    return;
  }
  ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.deck_panel);
  if (const auto& message = runner->message_cai())
  {
    if (ImGui::BeginChild("##deck_message", ImVec2(0, 0), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding))
    {
      if (!message->label.empty())
      {
        const auto badge = label_color_cai(message->label_color);
        ui_badge_cai(message->label.c_str(), badge, label_text_color_cai(badge));
        ImGui::SameLine();
      }
      ImGui::PushFont(nullptr, theme::help_font_size_cai() + (big ? 4.0f : 0.0f));
      ImGui::TextWrapped("%s", message->text.c_str());
      ImGui::PopFont();
      if (ui_button_cai(ICON_FA_FORWARD " Next", ImVec2(font * 6.0f, button.y)))
        runner->skip_message_cai();
      if (runner->queued_messages_cai() > 0)
      {
        ImGui::SameLine();
        ImGui::TextDisabled("%zu more", runner->queued_messages_cai());
      }
    }
    ImGui::EndChild();
  }
  else if (const auto* leg = runner->active_leg_cai())
  {
    const mx::mission::leg* definition = nullptr;
    for (const auto& item : mission.flight_plan.legs)
      if (item.id == leg->id)
        definition = &item;
    ImGui::TextDisabled("NOW");
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase + (big ? 10.0f : 3.0f));
    ImGui::TextWrapped("%s", definition != nullptr && definition->title ? definition->title->c_str() : leg->id.c_str());
    ImGui::PopFont();
    if (const auto left = runner->leg_time_left_sec_cai())
      ImGui::TextColored(*left < 60 ? theme::k_error_text : pal.deck_text, ICON_FA_HOURGLASS_HALF " %s left", clock_text_cai(*left).c_str());
  }
  else if (const std::string waiting = waiting_text ? waiting_text() : std::string{}; !waiting.empty())
  {
    // build 85: a generated mission: the next leg is being built and the pilot waits for it
    ImGui::TextDisabled("NEXT");
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase + (big ? 6.0f : 2.0f));
    ImGui::TextWrapped(ICON_FA_SPINNER " %s", waiting.c_str());
    ImGui::PopFont();
    ImGui::TextDisabled("\"End now\" ends the mission here (ended early).");
  }
  ImGui::PopStyleColor();

  // step 3: the buttons
  ImGui::Spacing();
  if (show_map)
  {
    if (ui_button_cai(ICON_FA_MAP " Map", button))
      show_map();
    ImGui::SameLine();
  }
  if (show_notes)
  {
    if (ui_button_cai(ICON_FA_STICKY_NOTE " Notes", button))
      show_notes();
    ImGui::SameLine();
  }
  if (auto* scene = m_flight.scene_ptr_cai())
  {
    bool markers = scene->markers_visible_cai();
    if (ui_icon_toggle_cai("##deck_markers", ICON_FA_MAP_MARKER_ALT, markers))
      scene->set_markers_visible_cai(markers);
    if (ImGui::IsItemHovered())
      ui_tooltip_cai(markers ? "Markers are shown (click: hide them, for the challenge)" : "Markers are hidden (click: show them)");
    ImGui::SameLine();
  }
  if (!m_saves_folder.empty() && !m_flight.is_test_cai())
  {
    if (ui_button_cai(ICON_FA_SAVE "##deck_save", button))
    {
      std::string error;
      const auto  file = m_flight.save_checkpoint_cai(m_saves_folder, m_datarefs, error);
      m_saved_note     = file.empty() ? "Not saved: " + error : "Checkpoint saved: " + file.filename().string();
      mx::util::status_board_instance_cai().post_cai(file.empty() ? mx::util::status_kind::warning : mx::util::status_kind::info, m_saved_note);
    }
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("Save a checkpoint (load it later from Load a mission)");
    ImGui::SameLine();
  }
  if (ui_icon_toggle_cai("##deck_details", ICON_FA_LIST, m_details))
    LOG_DEBUG("ui: deck: details {}", m_details ? "open" : "closed");
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Details: tasks, 3D objects, what happened");
  ImGui::SameLine();
  // build 86: "End now" (a generated mission): the mission ends here as "ended early" (click twice)
  if (can_end_now && end_now && can_end_now())
  {
    const bool end_armed = ui_clock_now_cai() - m_end_armed_at < k_deck_stop_arm_sec;
    if (ui_color_button_cai(end_armed ? ICON_FA_FLAG_CHECKERED " End now? click again" : ICON_FA_FLAG_CHECKERED " End now", button, theme::k_changed))
    {
      if (end_armed)
      {
        end_now();
        m_end_armed_at = -100.0;
      }
      else
        m_end_armed_at = ui_clock_now_cai();
    }
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("End the mission here: no more legs; the result is \"ended early\" (click twice)");
    ImGui::SameLine();
  }
  const bool armed = ui_clock_now_cai() - m_stop_armed_at < k_deck_stop_arm_sec;
  if (ui_color_button_cai(armed ? ICON_FA_STOP " Stop? click again" : ICON_FA_STOP "##deck_stop", button, theme::k_error))
  {
    if (armed)
    {
      m_flight.stop_cai();
      m_stop_armed_at = -100.0;
    }
    else
      m_stop_armed_at = ui_clock_now_cai();
  }
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Stop the mission (click twice)");

  // step 4: the footer
  if (!big && !in_main)
  {
    if (!m_saved_note.empty())
      ImGui::TextDisabled("%s", m_saved_note.c_str());
    else
      ImGui::TextDisabled("%s", m_settings.deck_auto_hide ? "Hides when nothing is new · comes back when something needs you" : "Pinned open");
  }
  if (m_details)
    ui_details_cai();
}

void flight_panel_cai::ui_details_cai()
{
  auto* runner = m_flight.runner_cai();
  if (runner == nullptr)
    return;
  ImGui::Separator();
  if (const auto* leg = runner->active_leg_cai())
    for (const auto& task : leg->tasks)
    {
      const char* icon = task.state == task_state::done ? ICON_FA_CHECK_CIRCLE : task.state == task_state::holding ? ICON_FA_HOURGLASS_HALF : ICON_FA_CIRCLE;
      ImGui::Text("%s  %s%s", icon, task.id.c_str(), task.state == task_state::waiting ? "  (waits for other tasks)" : "");
    }
  if (auto* scene = m_flight.scene_ptr_cai())
  {
    std::string state = fmt::format("3D: {} shown", scene->shown_count_cai());
    if (const int count = scene->far_count_cai(); count > 0)
      state += fmt::format(", {} far away", count);
    if (const int count = scene->ground_wait_count_cai(); count > 0)
      state += fmt::format(", {} waiting for ground", count);
    if (const int count = scene->waiting_count_cai(); count > 0)
      state += fmt::format(", {} loading", count);
    ImGui::TextDisabled("%s", state.c_str());
    for (const auto& problem : scene->problems_cai())
      ImGui::TextColored(theme::k_warn_yellow, ICON_FA_EXCLAMATION_TRIANGLE " %s", problem.c_str());
  }
  if (auto* player = m_flight.sound_ptr_cai())
    for (const auto& problem : player->problems_cai())
      ImGui::TextColored(theme::k_warn_yellow, ICON_FA_VOLUME_MUTE " %s", problem.c_str());
  ImGui::TextDisabled("What happened (%zu)", runner->events_cai().size());
  ImGui::BeginChild("##deck_events", ImVec2(0, ImGui::GetTextLineHeightWithSpacing() * 6), ImGuiChildFlags_Borders);
  for (const auto& event : runner->events_cai())
    ImGui::TextDisabled("%s  %s", clock_text_cai(event.time_sec).c_str(), event.text.c_str());
  if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY())
    ImGui::SetScrollHereY(1.0f);
  ImGui::EndChild();
}

} // namespace mx::ui
