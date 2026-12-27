// =====================================================================================
// ui/flight/flight_panel.cpp
// Developer: Snagar.Dev
//
// Role:
//   Draws the Mission window (see flight_panel.hpp).
// =====================================================================================

#include "ui/flight/flight_panel.hpp"
#include "core/map/search_sketch.hpp"
#include "core/nav/proc_path.hpp"

#include <algorithm>
#include <cmath>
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
  // build 88: a question about the next leg, a countdown: the deck comes back
  if (question)
    if (const auto asked = question())
      lmbda_mix(std::hash<std::string>{}(asked->text));
  lmbda_mix(runner->countdown_cai() ? 7u : 0u);
  lmbda_mix(runner->choosing_finish_cai() ? 11u : 0u);   // build 92: the last stop: the deck comes back
  return signature;
}

void flight_panel_cai::set_main_open_cai(bool open)
{
  if (m_main_open && !open)
    m_main_closed_now = true;
  m_main_open = open;
}

void flight_panel_cai::preview_cai()
{
  m_preview_until = ui_clock_now_cai() + k_deck_preview_sec;
}

std::optional<bool> flight_panel_cai::visibility_request_cai(bool visible)
{
  const double now       = ui_clock_now_cai();
  const auto*  runner    = m_flight.runner_cai();
  // 88 fix2: the opacity is being changed: show the deck now, even over the Mission-X window
  if (runner != nullptr && !m_in_vr && now < m_preview_until)
  {
    m_activity_at = now;
    return visible ? std::nullopt : std::optional<bool>(true);
  }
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
  // build 88: light, with the pilot's opacity (the window's own background is off)
  ImVec4 background = pal.deck_bg;
  background.w      = static_cast<float>(m_settings.deck_opacity) / 100.0f;
  ImGui::GetWindowDrawList()->AddRectFilled(at, ImVec2(at.x + dim.x, at.y + dim.y), ImGui::GetColorU32(background), ImGui::GetStyle().WindowRounding);
  if (ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem))
    m_hover_at = ui_clock_now_cai();
  ImGui::PushStyleColor(ImGuiCol_Text, pal.deck_text);
  ImGui::PushStyleColor(ImGuiCol_TextDisabled, pal.deck_dim);
  ui_deck_body_cai(false);
  ImGui::PopStyleColor(2);
  // build 88: the content's height (the window fits it)
  m_content_height = std::ceil(ImGui::GetCursorPosY() - ImGui::GetStyle().ItemSpacing.y + ImGui::GetStyle().WindowPadding.y);
}

// build 90: "Fly to KSFO San Francisco Intl": the leg's target name, else its title, else its id
std::string flight_panel_cai::now_text_cai(const mx::mission::leg* definition, const std::string& leg_id)
{
  if (definition == nullptr)
    return leg_id;
  if (definition->target.name && !definition->target.name->empty())
  {
    std::string where = *definition->target.name;
    if (definition->target.icao && !definition->target.icao->empty() && where.find(*definition->target.icao) == std::string::npos)
      where = *definition->target.icao + " " + where;
    return "Fly to " + where;
  }
  if (definition->title && !definition->title->empty())
    return *definition->title;
  return leg_id;
}

// build 90: one segment per leg: done (green), failed (red), now (the button colour), to come
void flight_panel_cai::ui_leg_strip_cai(const mx::engine::mission_runner_cai& runner)
{
  const auto&  legs  = runner.legs_cai();
  if (legs.empty())
    return;
  const auto&  colours = theme::palette_cai();
  const float  font  = ImGui::GetFontSize();
  const float  gap   = font * 0.25f;
  const float  width = ImGui::GetContentRegionAvail().x;
  const float  piece = (width - gap * static_cast<float>(legs.size() - 1)) / static_cast<float>(legs.size());
  const ImVec2 at    = ImGui::GetCursorScreenPos();
  ImDrawList*  draw  = ImGui::GetWindowDrawList();
  for (std::size_t index = 0; index < legs.size(); ++index)
  {
    const auto   state  = legs[index].state;
    const ImVec4 colour = state == mx::engine::leg_state::success ? theme::k_saved
                          : state == mx::engine::leg_state::fail  ? theme::k_error
                          : state == mx::engine::leg_state::active ? theme::k_button
                                                                   : colours.soft_button;
    const float  left   = at.x + (piece + gap) * static_cast<float>(index);
    draw->AddRectFilled(ImVec2(left, at.y), ImVec2(left + piece, at.y + font * 0.4f), ImGui::GetColorU32(colour), font * 0.2f);
  }
  ImGui::Dummy(ImVec2(width, font * 0.4f));
}

// build 90: distance, bearing, ETA and time left as tiles, with a small sketch (the plane at
// the middle, nose up; the target where it is from here)
void flight_panel_cai::ui_readouts_cai(const mx::engine::mission_runner_cai& runner, const std::string& leg_id)
{
  auto       target  = runner.shown_target_cai(leg_id);   // build 95: the search marker when the spot is not known
  const bool unknown = runner.leg_is_unknown_cai(leg_id);   // build 98: rough, then no help
  const auto plane  = runner.sim_cai().plane_cai();
  const auto& colours = theme::palette_cai();
  const float font    = ImGui::GetFontSize();
  std::vector<std::pair<const char*, std::string>> tiles;
  double distance_nm = 0.0;
  double bearing     = 0.0;
  if (target)
  {
    distance_nm = mx::engine::distance_m_cai({ plane.lat, plane.lon }, *target) / k_metres_per_nm;
    bearing     = mx::engine::bearing_deg_cai({ plane.lat, plane.lon }, *target);
    // 97 fix10: shown magnetic (as the compass and the GPS); the sketch below stays true (with the heading)
    const double variation = runner.sim_cai().magnetic_variation_cai(plane.lat, plane.lon).value_or(mx::nav::k_default_mag_var_deg);
    const double shown_brg = mx::engine::magnetic_bearing_cai(bearing, variation);
    const auto   rough     = mx::map::search_readout_cai(distance_nm, shown_brg);
    if (unknown && !rough.assist)   // build 98: close in: eyes only
    {
      tiles.emplace_back("Navigation", "Assistance is inactive");
      target.reset();   // no sketch
    }
    else if (unknown)   // build 98: far: rounded, like a dispatcher ("about 090, 12 nm")
    {
      tiles.emplace_back("Distance", fmt::format("~{:.0f} nm", rough.distance_nm));
      tiles.emplace_back("Bearing", fmt::format("~{:03.0f}\u00b0", rough.bearing_deg));
      bearing = mx::engine::magnetic_bearing_cai(rough.bearing_deg, -variation);   // the sketch: the rounded one (true)
    }
    else
    {
      tiles.emplace_back("Distance", distance_nm < 10.0 ? fmt::format("{:.1f} nm", distance_nm) : fmt::format("{:.0f} nm", distance_nm));
      tiles.emplace_back("Bearing", fmt::format("{:03.0f}\u00b0", shown_brg < 0.5 ? 360.0 : shown_brg));
    }
    if (!unknown && plane.ground_speed_mps > k_eta_min_speed_mps)   // build 98: no ETA to a rough place
      tiles.emplace_back("ETA", clock_text_cai(distance_nm * k_metres_per_nm / plane.ground_speed_mps));
    else if (!unknown)
      tiles.emplace_back("ETA", "-");
  }
  if (const auto left = runner.leg_time_left_sec_cai())
    tiles.emplace_back("Time left", clock_text_cai(*left));
  if (tiles.empty())
    return;
  const float sketch = font * 5.2f;
  const float avail  = ImGui::GetContentRegionAvail().x - (target ? sketch + ImGui::GetStyle().ItemSpacing.x : 0.0f);
  const float gap    = ImGui::GetStyle().ItemSpacing.x;
  const float tile_w = std::max(font * 4.0f, (avail - gap * static_cast<float>(tiles.size() - 1)) / static_cast<float>(tiles.size()));
  const float tile_h = font * 2.7f;
  ImDrawList* draw   = ImGui::GetWindowDrawList();
  const ImVec2 start = ImGui::GetCursorScreenPos();
  ImFont*     bold   = fonts::font_or_regular_cai(fonts::bold);
  for (std::size_t index = 0; index < tiles.size(); ++index)
  {
    const ImVec2 min(start.x + (tile_w + gap) * static_cast<float>(index), start.y);
    const ImVec2 max(min.x + tile_w, min.y + tile_h);
    draw->AddRectFilled(min, max, ImGui::GetColorU32(colours.tile_bg), font * 0.4f);
    draw->AddRect(min, max, ImGui::GetColorU32(theme::k_list_row_line), font * 0.4f);
    draw->AddText(ImGui::GetFont(), font * 0.78f, ImVec2(min.x + font * 0.5f, min.y + font * 0.3f), ImGui::GetColorU32(colours.tile_label), tiles[index].first);
    draw->AddText(bold, font * 1.15f, ImVec2(min.x + font * 0.5f, min.y + font * 1.2f), ImGui::GetColorU32(colours.card_text), tiles[index].second.c_str());
  }
  if (target)
  {
    // the small sketch: a ring, the plane nose up, the target's direction from the nose
    const ImVec2 min(start.x + (tile_w + gap) * static_cast<float>(tiles.size()), start.y - (sketch - tile_h) * 0.5f);
    const ImVec2 centre(min.x + sketch * 0.5f, min.y + sketch * 0.5f);
    const float  radius = sketch * 0.46f;
    draw->AddCircleFilled(centre, radius, ImGui::GetColorU32(colours.tile_bg), 32);
    draw->AddCircle(centre, radius, ImGui::GetColorU32(theme::k_list_row_line), 32, 1.5f);
    const double relative = (bearing - plane.heading_deg) * 3.14159265358979323846 / 180.0;
    const float  reach    = static_cast<float>(std::min(1.0, distance_nm / k_sketch_range_nm)) * (radius - font * 0.4f);
    const ImVec2 dot(centre.x + static_cast<float>(std::sin(relative)) * reach, centre.y - static_cast<float>(std::cos(relative)) * reach);
    draw->AddLine(centre, dot, ImGui::GetColorU32(theme::k_button), 2.0f);
    draw->AddCircleFilled(dot, font * 0.3f, ImGui::GetColorU32(theme::k_changed));
    draw->AddTriangleFilled(ImVec2(centre.x, centre.y - font * 0.45f), ImVec2(centre.x - font * 0.3f, centre.y + font * 0.3f),
                            ImVec2(centre.x + font * 0.3f, centre.y + font * 0.3f), ImGui::GetColorU32(colours.card_text));
  }
  ImGui::Dummy(ImVec2(ImGui::GetContentRegionAvail().x, std::max(tile_h, target ? sketch - (sketch - tile_h) * 0.5f : tile_h)));
}

void flight_panel_cai::ui_deck_body_cai(bool big, bool in_main)
{
  const auto& pal    = theme::palette_cai();
  // build 88: inside the Mission-X window the deck uses that window's colours (a card), so it
  // reads on its background; the floating deck uses its own
  const ImVec4& panel_colour = in_main ? pal.card_bg : pal.deck_panel;
  const ImVec4& text_colour  = in_main ? pal.card_text : pal.deck_text;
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
        ui_tooltip_cai(pinned ? "Pinned open: the deck stays (click: let it hide when nothing is new)"
                              : "The deck hides when nothing is new and comes back when something needs you (click: keep it open)");
      ImGui::SameLine();
      if (ImGui::Button(ICON_FA_EXPAND_ALT "##deck_main", ImVec2(ImGui::GetFrameHeight(), 0.0f)) && show_main)
        show_main();
      if (ImGui::IsItemHovered())
        ui_tooltip_cai("Open the Mission-X window");
    }
  }

  // build 90: the Mission-X window's Flight page: a strip of the legs (done, now, to come)
  if (in_main && !runner->is_finished_cai())
    ui_leg_strip_cai(*runner);

  // step 2: the end, a message, or what to do now
  if (runner->is_finished_cai())
  {
    const bool ok    = runner->state_cai() == run_state::success;
    const bool early = runner->state_cai() == run_state::ended_early;   // build 86
    ui_status_strip_cai(ok      ? std::string(ICON_FA_CHECK "  Mission complete")
                        : early ? std::string(ICON_FA_FLAG_CHECKERED "  Mission ended early")
                                : ICON_FA_TIMES "  Mission ended: " + std::string(run_state_name_cai(runner->state_cai())),
                        ok ? theme::k_saved : early ? theme::k_changed : theme::k_error, early ? theme::k_text_on_warn : theme::k_text_on_color);
    // build 92: how it finished
    ImGui::TextDisabled("%s", mx::engine::finish_how_text_cai(runner->how_finished_cai()));
    if (runner->legs_ended_here_cai() > 0)
    {
      ImGui::SameLine();
      ImGui::TextDisabled("\xC2\xB7 %d %s ended with \"End this leg here\"", runner->legs_ended_here_cai(), runner->legs_ended_here_cai() == 1 ? "leg" : "legs");
    }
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
  ImGui::PushStyleColor(ImGuiCol_ChildBg, panel_colour);
  ImGui::PushStyleColor(ImGuiCol_Text, text_colour);
  // build 88: a question about the next leg (a generated mission): before anything else
  if (const auto asked = question ? question() : std::nullopt; asked && answer)
  {
    if (ImGui::BeginChild("##deck_question", ImVec2(0, 0), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_Borders))
    {
      ImGui::TextColored(theme::k_warn_text, ICON_FA_QUESTION_CIRCLE " THE NEXT LEG");
      ImGui::TextWrapped("%s", asked->text.c_str());
      for (std::size_t index = 0; index < asked->options.size(); ++index)
      {
        const std::string label = asked->options[index] + "##deck_answer" + std::to_string(index);
        const float       width = ImGui::CalcTextSize(asked->options[index].c_str()).x + ImGui::GetStyle().FramePadding.x * 2.0f;
        if (index > 0)
        {
          ImGui::SameLine();
          if (ImGui::GetContentRegionAvail().x < width)
            ImGui::NewLine();
        }
        const bool last = index + 1 == asked->options.size();
        if (last ? ui_color_button_cai(label.c_str(), button, theme::k_changed) : ui_button_cai(label.c_str(), button))
          answer(static_cast<int>(index));
      }
    }
    ImGui::EndChild();
  }
  // build 88: the countdown before the next leg (Next starts it now)
  if (const auto countdown = runner->countdown_cai(); countdown && !runner->message_cai())
  {
    if (ImGui::BeginChild("##deck_countdown", ImVec2(0, 0), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding))
    {
      ImGui::TextDisabled("NEXT LEG IN");
      ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase + (big ? 8.0f : 3.0f));
      ImGui::Text(ICON_FA_HOURGLASS_HALF " %s  %s", countdown->text.c_str(), clock_text_cai(countdown->left_sec).c_str());
      ImGui::PopFont();
      const float part = countdown->total_sec > 0.0 ? static_cast<float>(1.0 - countdown->left_sec / countdown->total_sec) : 1.0f;
      ImGui::ProgressBar(part, ImVec2(-1.0f, ImGui::GetTextLineHeight() * 0.5f), "");
      if (ui_button_cai(ICON_FA_FORWARD " Next", ImVec2(font * 6.0f, button.y)))
        runner->skip_countdown_cai();
      if (ImGui::IsItemHovered())
        ui_tooltip_cai("Start the next leg now");
    }
    ImGui::EndChild();
  }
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
    ImGui::TextWrapped("%s", now_text_cai(definition, leg->id).c_str());   // build 90: the target's name, not the leg's id
    ImGui::PopFont();
    if (in_main)
      ui_readouts_cai(*runner, leg->id);   // build 90: distance, bearing, ETA, time left, the small sketch
    if (const auto left = runner->leg_time_left_sec_cai())
      ImGui::TextColored(*left < 60 ? theme::k_error_text : text_colour, ICON_FA_HOURGLASS_HALF " %s left", clock_text_cai(*left).c_str());
  }
  else if (const auto park = runner->park_progress_cai())
  {
    // build 92: the last leg is done: park at the ramp (or End now: a success)
    ImGui::TextDisabled("LAST STOP");
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase + (big ? 8.0f : 2.0f));
    const std::string ramp = park->name.empty() ? std::string("the ramp") : "ramp " + park->name;
    if (park->distance_m <= mx::engine::k_park_radius_m)
      ImGui::TextWrapped(ICON_FA_PARKING " At %s: stop here", ramp.c_str());
    else if (park->distance_m < 1000.0)
      ImGui::TextWrapped(ICON_FA_PARKING " Park at %s: %.0f m", ramp.c_str(), park->distance_m);
    else
      ImGui::TextWrapped(ICON_FA_PARKING " Park at %s: %.1f nm", ramp.c_str(), park->distance_m / k_metres_per_nm);
    ImGui::PopFont();
    if (park->held_sec > 0.0)
      ImGui::ProgressBar(static_cast<float>(std::min(1.0, park->held_sec / mx::engine::k_park_hold_sec)), ImVec2(-1.0f, ImGui::GetTextLineHeight() * 0.5f), "");
    ImGui::TextDisabled("Stop within %.0f m (slower than 1 kt) for %.0f s, or press \"End now\" (a success).", mx::engine::k_park_radius_m,
                        mx::engine::k_park_hold_sec);
    // placeholder: OpenSAM gates (their datarefs are not wired yet)
    if (!runner->opensam_parked)
      ImGui::TextDisabled(ICON_FA_INFO_CIRCLE " An OpenSAM gate will count too (coming later).");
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
  ImGui::PopStyleColor(2);

  // step 3: the buttons (build 88: a button that does not fit goes to the next line)
  ImGui::Spacing();
  auto lmbda_wrap = [](const char* label) {
    const float width = ImGui::CalcTextSize(label, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2.0f;
    if (ImGui::GetCursorPosX() > ImGui::GetStyle().WindowPadding.x + 1.0f && ImGui::GetContentRegionAvail().x < width)
      ImGui::NewLine();
  };
  // 88 fix2: the Mission-X window, with a label (the header's small icon was easy to miss)
  // build 91: the floating deck is slim: icons only (the tooltip says what each does); labels
  // where there is room (the Mission-X window's Flight page, VR)
  const bool labels = in_main || big;
  // 97 fix9: four groups with a divider between them: [Map Notes Markers] | [Details] | [Save] |
  // [Stop End now] (the last group on the right, away from the others). A group that does not fit
  // goes to the next line whole.
  const float fp      = ImGui::GetStyle().FramePadding.x * 2.0f;
  const float sp      = ImGui::GetStyle().ItemSpacing.x;
  const float icon_w  = ImGui::GetFontSize() + 8.0f;   // ui_icon_toggle_cai's size
  const float div_w   = (2.0f + sp) + sp;   // 97 fix10: the divider's own room only (no extra gap)
  auto lmbda_w        = [&](const char* label) { return ImGui::CalcTextSize(label, nullptr, true).x + fp + sp; };
  bool  line_has_item = false;
  auto lmbda_divider  = [&]() { ui_toolbar_separator_cai(); };
  // before a group: a divider, or a new line when the group does not fit after one
  auto lmbda_group = [&](float group_w) {
    if (!line_has_item)
      return;
    if (ImGui::GetContentRegionAvail().x < div_w + group_w)
    {
      ImGui::NewLine();
      line_has_item = false;
    }
    else
      lmbda_divider();
  };

  // group 1: open the main window (the floating deck), Map, Notes, Markers
  auto* scene = m_flight.scene_ptr_cai();
  const char* map_label   = labels ? ICON_FA_MAP " Map" : ICON_FA_MAP "##deck_map";
  const char* notes_label = labels ? ICON_FA_STICKY_NOTE " Notes" : ICON_FA_STICKY_NOTE "##deck_notes";
  if (show_main && !in_main)
  {
    if (ui_button_cai(labels ? ICON_FA_EXPAND_ALT " Mission-X" : ICON_FA_EXPAND_ALT "##deck_open_main", button))
      show_main();
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("Open the Mission-X window (the deck is its Flight page while it is open)");
    ImGui::SameLine();
    line_has_item = true;
  }
  if (show_map)
  {
    lmbda_wrap(map_label);
    if (ui_button_cai(map_label, button))
      show_map();
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("Open the map");
    ImGui::SameLine();
    line_has_item = true;
  }
  if (show_notes)
  {
    // build 87: a toggle, lit (green, as on the rail) while the notes are open
    const bool open = notes_open && notes_open();
    lmbda_wrap(notes_label);
    if (open ? ui_color_button_cai(notes_label, button, theme::k_saved) : ui_button_cai(notes_label, button))
      show_notes();
    if (ImGui::IsItemHovered())
      ui_tooltip_cai(open ? "Close the notes" : "Open your notes (in the Mission-X window)");
    ImGui::SameLine();
    line_has_item = true;
  }
  if (scene != nullptr)
  {
    bool markers = scene->markers_visible_cai();
    if (in_main)   // build 90: labels where there is room
    {
      lmbda_wrap(ICON_FA_MAP_MARKER_ALT " Markers##deck_markers");
      if (markers ? ui_color_button_cai(ICON_FA_MAP_MARKER_ALT " Markers##deck_markers", button, theme::k_saved)
                  : ui_button_cai(ICON_FA_MAP_MARKER_ALT " Markers##deck_markers", button))
        scene->set_markers_visible_cai(!markers);
    }
    else if (ui_icon_toggle_cai("##deck_markers", ICON_FA_MAP_MARKER_ALT, markers))
      scene->set_markers_visible_cai(markers);
    if (ImGui::IsItemHovered())
      ui_tooltip_cai(markers ? "Markers are shown (click: hide them, for the challenge)" : "Markers are hidden (click: show them)");
    ImGui::SameLine();
    line_has_item = true;
  }

  // group 2: Details
  lmbda_group(in_main ? lmbda_w(ICON_FA_LIST " Details##deck_details") : icon_w + sp);
  if (in_main)   // build 90: labels where there is room
  {
    if (m_details ? ui_color_button_cai(ICON_FA_LIST " Details##deck_details", button, theme::k_saved) : ui_button_cai(ICON_FA_LIST " Details##deck_details", button))
      m_details = !m_details;
  }
  else if (ui_icon_toggle_cai("##deck_details", ICON_FA_LIST, m_details))
    LOG_DEBUG("ui: deck: details {}", m_details ? "open" : "closed");
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Details: tasks, 3D objects, what happened");
  ImGui::SameLine();
  line_has_item = true;

  // group 3: Save
  if (!m_saves_folder.empty() && !m_flight.is_test_cai())
  {
    const char* save_label = in_main ? ICON_FA_SAVE " Save##deck_save" : ICON_FA_SAVE "##deck_save";
    lmbda_group(lmbda_w(save_label));
    if (ui_button_cai(save_label, button))
    {
      std::string error;
      const auto  file = m_flight.save_checkpoint_cai(m_saves_folder, m_datarefs, error);
      m_saved_note     = file.empty() ? "Not saved: " + error : "Checkpoint saved: " + file.filename().string();
      mx::util::status_board_instance_cai().post_cai(file.empty() ? mx::util::status_kind::warning : mx::util::status_kind::info, m_saved_note);
    }
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("Save a checkpoint (load it later from Load a mission)");
    ImGui::SameLine();
    line_has_item = true;
  }

  // group 4 (on the right): Stop, then End now (End now stays last)
  const bool  armed      = ui_clock_now_cai() - m_stop_armed_at < k_deck_stop_arm_sec;
  const char* stop_label = labels ? (armed ? ICON_FA_STOP " Stop? click again" : ICON_FA_STOP " Stop##deck_stop") : ICON_FA_STOP "##deck_stop";
  // build 86: "End now" (a generated mission): the mission ends here as "ended early" (click twice)
  const bool  show_end   = can_end_now && end_now && can_end_now();
  const bool  end_armed  = ui_clock_now_cai() - m_end_armed_at < k_deck_stop_arm_sec;
  const char* end_label  = labels ? (end_armed ? ICON_FA_FLAG_CHECKERED " End now? click again" : ICON_FA_FLAG_CHECKERED " End now")
                                  : ICON_FA_FLAG_CHECKERED "##deck_end_now";
  // 97 fix10: the group's real width (last frame) when known: a guess from the labels was short,
  // so End now went to the next line alone
  const float last_w     = std::max(lmbda_w(stop_label) + (show_end ? lmbda_w(end_label) : 0.0f), m_last_group_w);
  if (line_has_item)
  {
    if (ImGui::GetContentRegionAvail().x < div_w + last_w)
      ImGui::NewLine();
    else
    {
      // pushed to the right edge, the divider just before it
      const float right_x = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - last_w - div_w + sp;
      ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), right_x));
      lmbda_divider();
    }
  }
  lmbda_wrap(stop_label);
  const ImVec2 group_at = ImGui::GetCursorScreenPos();
  if (ui_color_button_cai(stop_label, button, armed ? theme::k_warn_yellow : theme::k_error))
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
    ui_tooltip_cai(armed ? "Click again to stop the mission" : "Stop the mission (click twice)");
  if (show_end)
  {
    ImGui::SameLine();
    lmbda_wrap(end_label);
    // armed (the first click): bright, and the tooltip says "click again"
    if (ui_color_button_cai(end_label, button, end_armed ? theme::k_warn_yellow : theme::k_changed))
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
      ui_tooltip_cai(end_armed                      ? "Click again to end the mission now"
                     : runner->choosing_finish_cai() ? "End the mission now: the last leg is done, so it is a success (click twice)"
                                                    : "End the mission here: no more legs; the result is \"ended early\" (click twice)");
  }
  if (std::abs(ImGui::GetItemRectMin().y - group_at.y) < 1.0f)   // on one line: remember the group's width
    m_last_group_w = ImGui::GetItemRectMax().x - group_at.x + sp;
  // step 4: build 91: no footer line (the pin's tooltip says how the deck hides itself; a saved
  // checkpoint shows on the status bar)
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
