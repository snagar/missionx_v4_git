// =====================================================================================
// ui/flight/flight_panel.cpp
// Developer: Snagar.Dev
//
// Role:
//   Draws the Mission window (see flight_panel.hpp).
// =====================================================================================

#include "ui/flight/flight_panel.hpp"

#include <cstdio>
#include <map>

#include <IconsFontAwesome5.h>
#include <fmt/format.h>
#include <imgui.h>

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
    default:                 return theme::k_button_off;
  }
}

} // namespace

ImVec4 label_color_cai(const std::string& text)
{
  static const std::map<std::string, ImVec4> k_names{
    { "red", { 0.78f, 0.18f, 0.18f, 1 } },   { "green", { 0.18f, 0.62f, 0.27f, 1 } }, { "blue", theme::k_button },
    { "yellow", theme::k_warn_yellow },       { "orange", theme::k_changed },         { "white", { 1, 1, 1, 1 } },
    { "black", { 0, 0, 0, 1 } },              { "grey", theme::k_button_off },        { "gray", theme::k_button_off } };
  if (text.size() == 7 && text[0] == '#')
  {
    unsigned r = 0, g = 0, b = 0;
    if (std::sscanf(text.c_str() + 1, "%02x%02x%02x", &r, &g, &b) == 3)
      return ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, 1.0f);
  }
  const auto it = k_names.find(text);
  return it != k_names.end() ? it->second : theme::k_button;
}

void flight_panel_cai::ui_draw_cai()
{
  auto* r = m_flight.runner_cai();
  if (r == nullptr)
  {
    ui_wrapped_text_cai("No mission is being flown.");
    return;
  }
  const auto& m = r->mission_cai();

  // step 1: title, state, time
  ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase + 3.0f);
  ImGui::TextUnformatted(m.info.title.c_str());
  ImGui::PopFont();
  ui_chip_cai(run_state_name_cai(r->state_cai()), state_color_cai(r->state_cai()));
  ImGui::SameLine();
  ImGui::Text(ICON_FA_CLOCK " %s", clock_text_cai(r->elapsed_sec_cai()).c_str());
  if (m_flight.is_test_cai())
  {
    ImGui::SameLine();
    ui_chip_cai("test fly", theme::k_changed);
  }
  if (r->score_cai().used && r->score_cai().samples > 0)
  {
    ImGui::SameLine();
    ImGui::Text("score %.0f%%", r->score_cai().percent);
  }

  // step 2: the message
  if (const auto& msg = r->message_cai())
  {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, theme::k_input_bg);
    ImGui::BeginChild("##msg", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
    if (!msg->label.empty())
    {
      ui_chip_cai(msg->label.c_str(), label_color_cai(msg->label_color));
      ImGui::SameLine();
    }
    ImGui::PushFont(nullptr, theme::help_font_size_cai());
    ImGui::TextWrapped("%s", msg->text.c_str());
    ImGui::PopFont();
    if (ui_button_cai(ICON_FA_FORWARD " Next", ImVec2(110, 0)))
      r->skip_message_cai();
    if (r->queued_messages_cai() > 0)
    {
      ImGui::SameLine();
      ImGui::TextColored(theme::k_text_dim, "%zu more", r->queued_messages_cai());
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
  }

  // step 3: the active leg and its tasks
  if (const auto* ls = r->active_leg_cai())
  {
    const mx::mission::leg* def = nullptr;
    for (const auto& l : m.flight_plan.legs)
      if (l.id == ls->id)
        def = &l;
    ui_separator_help_cai(def != nullptr && def->title ? def->title->c_str() : ls->id.c_str(), nullptr, true);
    if (def != nullptr && def->description)
    {
      std::string text;
      for (std::size_t i = 0; i < def->description->lines.size(); ++i)
        text += (i ? "\n" : "") + def->description->lines[i];
      ui_wrapped_text_cai(text);
    }
    if (const auto left = r->leg_time_left_sec_cai())
      ImGui::TextColored(*left < 60 ? theme::k_error_text : theme::k_text, ICON_FA_HOURGLASS_HALF " %s left", clock_text_cai(*left).c_str());
    for (const auto& ts : ls->tasks)
    {
      const char* icon  = ts.state == task_state::done ? ICON_FA_CHECK_CIRCLE : ts.state == task_state::holding ? ICON_FA_HOURGLASS_HALF : ICON_FA_CIRCLE;
      const auto  color = ts.state == task_state::done ? theme::k_saved_text : ts.state == task_state::waiting ? theme::k_text_dim : theme::k_text;
      ImGui::TextColored(color, "%s  %s", icon, ts.id.c_str());
      if (ts.state == task_state::waiting)
      {
        ImGui::SameLine();
        ImGui::TextColored(theme::k_text_dim, "(waits for other tasks)");
      }
    }
  }
  else if (r->is_finished_cai())
  {
    const bool ok = r->state_cai() == run_state::success;
    ImGui::Spacing();
    ui_status_strip_cai(ok ? ICON_FA_CHECK "  Mission complete" : ICON_FA_TIMES "  Mission ended: " + std::string(run_state_name_cai(r->state_cai())),
                        ok ? theme::k_saved : theme::k_error, theme::k_text_on_color);
    if (r->score_cai().used)
      ImGui::Text("Score: %.0f%% (%d samples)", r->score_cai().percent, r->score_cai().samples);
  }

  // step 4: buttons (big for VR)
  ImGui::Spacing();
  if (!r->is_finished_cai())
  {
    if (ui_color_button_cai(ICON_FA_STOP " Stop", ImVec2(110, 0), theme::k_error))
      m_flight.stop_cai();
    if (!m_saves_folder.empty() && !m_flight.is_test_cai())
    {
      ImGui::SameLine();
      if (ui_button_cai(ICON_FA_SAVE " Save checkpoint", ImVec2(150, 0)))
      {
        std::string error;
        const auto  file = m_flight.save_checkpoint_cai(m_saves_folder, m_datarefs, error);
        m_saved_note     = file.empty() ? "Not saved: " + error : "Saved: " + file.filename().string();
      }
    }
  }
  else if (ui_button_cai(ICON_FA_TIMES " Close", ImVec2(110, 0)))
  {
    m_flight.clear_cai();
    return;
  }

  // markers on / off, and the 3D objects' state
  if (auto* scene = m_flight.scene_ptr_cai())
  {
    ImGui::SameLine();
    bool markers = scene->markers_visible_cai();
    if (ui_icon_toggle_cai("##markers", ICON_FA_FLAG, markers))
      scene->set_markers_visible_cai(markers);
    ImGui::SameLine();
    ImGui::TextColored(theme::k_text_dim, "%s  3D: %d shown%s", markers ? "markers on" : "markers off", scene->shown_count_cai(),
                       scene->waiting_count_cai() > 0 ? fmt::format(", {} loading", scene->waiting_count_cai()).c_str() : "");
    for (const auto& p : scene->problems_cai())
      ImGui::TextColored(theme::k_warn_text, ICON_FA_EXCLAMATION_TRIANGLE " %s", p.c_str());
  }

  if (!m_saved_note.empty())
    ImGui::TextColored(theme::k_text_dim, "%s", m_saved_note.c_str());

  if (auto* player = m_flight.sound_ptr_cai())
    for (const auto& p : player->problems_cai())
      ImGui::TextColored(theme::k_warn_text, ICON_FA_VOLUME_MUTE " %s", p.c_str());

  // step 5: what happened
  if (ImGui::CollapsingHeader(fmt::format("What happened ({})###events", r->events_cai().size()).c_str()))
  {
    ImGui::BeginChild("##events", ImVec2(0, ImGui::GetTextLineHeightWithSpacing() * 8), ImGuiChildFlags_Borders);
    for (const auto& e : r->events_cai())
      ImGui::TextColored(theme::k_text_dim, "%s  %s", clock_text_cai(e.time_sec).c_str(), e.text.c_str());
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY())
      ImGui::SetScrollHereY(1.0f);
    ImGui::EndChild();
  }
}

} // namespace mx::ui
