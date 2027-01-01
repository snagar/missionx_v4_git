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
constexpr float k_deck_small_width_em  = 64.0f;   // 108 fix9: a Mission-X window narrower than this: icon buttons
constexpr float k_deck_small_height_em = 36.0f;   // 108 fix9: or shorter than this
constexpr float k_leg_strip_em         = 0.25f;   // 108 fix9: the legs strip's height (x the font size)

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
  // 102 fix6: a timer starts (or another one becomes the soonest): the deck comes back
  if (const auto timers = runner->running_timers_cai(); !timers.empty())
    lmbda_mix(std::hash<std::string>{}(timers.front().text) ^ (static_cast<std::size_t>(timers.front().kind) + 13u));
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
    draw->AddRectFilled(ImVec2(left, at.y), ImVec2(left + piece, at.y + font * k_leg_strip_em), ImGui::GetColorU32(colour), font * 0.12f);
  }
  ImGui::Dummy(ImVec2(width, font * k_leg_strip_em));   // 108 fix9: thinner (was 0.4)
}

// 98 fix2: what the bar (Flight page) and the chip (the maps) show: the active leg's distance,
// bearing (magnetic), ETE and time left, and the arrow (the target from the nose)
nav_readout nav_readout_cai(const mx::engine::mission_runner_cai& runner)
{
  nav_readout out;
  if (runner.state_cai() != mx::engine::run_state::running)
    return out;
  if (const auto timers = runner.running_timers_cai(); !timers.empty())   // build 102: the soonest timer
    out.timer = timers.front();
  const auto* leg = runner.active_leg_cai();
  if (leg == nullptr)   // between legs: the timer alone (the wait after a leg)
  {
    out.show = out.timer.has_value();
    return out;
  }
  const auto target  = runner.shown_target_cai(leg->id);   // build 95: the search marker when the spot is not known
  const bool unknown = runner.leg_is_unknown_cai(leg->id);   // build 98: rough, then no help
  const auto plane   = runner.sim_cai().plane_cai();
  if (const auto left = runner.leg_time_left_sec_cai())
    out.time_left = clock_text_cai(*left);
  if (!target)
  {
    out.show = !out.time_left.empty() || out.timer.has_value();
    return out;
  }
  out.show                 = true;
  const double distance_nm = mx::engine::distance_m_cai({ plane.lat, plane.lon }, *target) / k_metres_per_nm;
  double       bearing     = mx::engine::bearing_deg_cai({ plane.lat, plane.lon }, *target);
  // 97 fix10: shown magnetic (as the compass and the GPS); the arrow stays true (with the heading)
  const double variation = runner.sim_cai().magnetic_variation_cai(plane.lat, plane.lon).value_or(mx::nav::k_default_mag_var_deg);
  const double shown_brg = mx::engine::magnetic_bearing_cai(bearing, variation);
  const auto   rough     = mx::map::search_readout_cai(distance_nm, shown_brg);
  if (unknown && !rough.assist)   // build 98: close in: eyes only
  {
    out.inactive = true;
    return out;
  }
  // 102 fix12: the leg's target says how close the help goes (a Medevac scene: 5 nm)
  for (const auto& definition : runner.mission_cai().flight_plan.legs)
    if (definition.id == leg->id && definition.target.no_help_within_nm && distance_nm < *definition.target.no_help_within_nm)
    {
      out.inactive = true;
      return out;
    }
  if (unknown)   // build 98: far: rounded, like a dispatcher ("about 090, 12 nm")
  {
    out.distance = fmt::format("~{:.0f} nm", rough.distance_nm);
    out.bearing  = fmt::format("~{:03.0f}\u00b0", rough.bearing_deg);
    bearing      = mx::engine::magnetic_bearing_cai(rough.bearing_deg, -variation);   // the arrow: the rounded one (true)
  }
  else
  {
    out.distance = distance_nm < 10.0 ? fmt::format("{:.1f} nm", distance_nm) : fmt::format("{:.0f} nm", distance_nm);
    out.bearing  = fmt::format("{:03.0f}\u00b0", shown_brg < 0.5 ? 360.0 : shown_brg);
    // 98 fix1: "ETE": the time left to get there; none to a rough place
    out.ete = plane.ground_speed_mps > k_eta_min_speed_mps ? clock_text_cai(distance_nm * k_metres_per_nm / plane.ground_speed_mps) : std::string("-");
  }
  out.arrow        = true;
  out.relative_deg = bearing - plane.heading_deg;
  out.bearing_true_deg = bearing;   // 102 fix12: the maps' arrow (north up)
  // 102 fix12: once a leg (to check the arrow against the map): the true and magnetic bearing, the heading
  static std::string logged_leg;   // the last leg logged (UI thread only)
  if (logged_leg != leg->id)
  {
    logged_leg = leg->id;
    LOG_INFO("flight: {}: the target at {:.0f}\u00b0 true ({:.0f}\u00b0 magnetic), {:.1f} nm; the plane heads {:.0f}\u00b0 true", leg->id, bearing,
             shown_brg, distance_nm, plane.heading_deg);
  }
  return out;
}

const char* timer_icon_cai(mx::engine::mission_runner_cai::timer_kind kind)
{
  using kind_t = mx::engine::mission_runner_cai::timer_kind;
  return kind == kind_t::hold ? ICON_FA_HOURGLASS_HALF : kind == kind_t::wait ? ICON_FA_STOPWATCH : ICON_FA_HOURGLASS_END;
}

ImVec4 timer_colour_cai(const mx::engine::mission_runner_cai::running_timer& timer)
{
  using kind_t = mx::engine::mission_runner_cai::timer_kind;
  const ImVec4 green(0.18f, 0.62f, 0.30f, 1.0f);
  switch (timer.kind)
  {
    case kind_t::hold: return timer.left_sec <= k_timer_green_sec ? green : ImVec4(0.16f, 0.45f, 0.85f, 1.0f);   // blue
    case kind_t::wait: return timer.left_sec <= k_timer_green_sec ? green : ImVec4(0.09f, 0.55f, 0.52f, 1.0f);   // teal
    case kind_t::time_left:
      return timer.left_sec < k_timer_red_sec     ? ImVec4(0.80f, 0.16f, 0.14f, 1.0f)    // red
             : timer.left_sec < k_timer_amber_sec ? ImVec4(0.85f, 0.52f, 0.06f, 1.0f)    // amber
                                                  : ImVec4(0.30f, 0.34f, 0.40f, 1.0f);   // grey
  }
  return green;
}

std::string timer_clock_cai(const mx::engine::mission_runner_cai::running_timer& timer)
{
  return clock_text_cai(std::ceil(timer.left_sec));
}

std::string timer_text_cai(const mx::engine::mission_runner_cai::running_timer& timer)
{
  return timer.text + " " + clock_text_cai(std::ceil(timer.left_sec));
}

namespace
{

// 98 fix2: the turning arrow (the target from the nose: up = straight ahead)
void draw_turn_arrow_cai(ImDrawList* draw, ImVec2 centre, float size, double relative_deg, ImU32 colour)
{
  const double angle = relative_deg * 3.14159265358979323846 / 180.0;
  const float  sin_a = static_cast<float>(std::sin(angle));
  const float  cos_a = static_cast<float>(std::cos(angle));
  auto lmbda_point   = [&](float right, float up) {   // the arrow's own frame (up = its point)
    return ImVec2(centre.x + right * cos_a + up * sin_a, centre.y - (up * cos_a - right * sin_a));
  };
  const float half = size * 0.5f;
  // a dart: the point, two wings, a notch at the back
  const ImVec2 tip   = lmbda_point(0.0f, half);
  const ImVec2 left  = lmbda_point(-half * 0.62f, -half * 0.75f);
  const ImVec2 notch = lmbda_point(0.0f, -half * 0.35f);
  const ImVec2 right = lmbda_point(half * 0.62f, -half * 0.75f);
  draw->AddTriangleFilled(tip, left, notch, colour);
  draw->AddTriangleFilled(tip, notch, right, colour);
}

ImU32 instrument_u32_cai(const ImVec4& colour, float alpha = 1.0f)
{
  return ImGui::GetColorU32(ImVec4(colour.x, colour.y, colour.z, colour.w * alpha));
}

} // namespace

// 98 fix2: the Flight page's bar under the header: [fold] arrow, then "DIST 61 nm  BRG 102°  ETE 0:42  LEFT 12:30"
void ui_nav_bar_cai(const nav_readout& nav, bool& folded, bool turn_arrow)
{
  if (!nav.show || folded)
    return;
  const auto&  pal    = theme::palette_cai();
  const float  font   = ImGui::GetFontSize();
  const float  height = font * k_nav_bar_height_em;
  const float  width  = ImGui::GetContentRegionAvail().x;
  const ImVec2 at     = ImGui::GetCursorScreenPos();
  ImDrawList*  draw   = ImGui::GetWindowDrawList();
  draw->AddRectFilled(at, ImVec2(at.x + width, at.y + height), instrument_u32_cai(pal.instrument_bg), font * 0.3f);
  draw->AddLine(ImVec2(at.x, at.y + height - 1.0f), ImVec2(at.x + width, at.y + height - 1.0f), instrument_u32_cai(pal.instrument_line), 2.0f);
  // the fold button: the whole left end
  const float fold_w = font * 1.6f;
  ImGui::InvisibleButton("##nav_bar_fold", ImVec2(fold_w, height));
  if (ImGui::IsItemClicked())
  {
    folded = true;
    LOG_TRACE(ui, "deck: the nav bar folded");
  }
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Fold the bar (a small chip stays on the map; click it to open the bar again)");
  const ImU32 label = instrument_u32_cai(pal.instrument_label);
  const ImU32 value = instrument_u32_cai(pal.instrument_value);
  const ImVec2 chevron = ImGui::CalcTextSize(ICON_FA_CHEVRON_UP);
  draw->AddText(ImVec2(at.x + (fold_w - chevron.x) * 0.5f, at.y + (height - chevron.y) * 0.5f), label, ICON_FA_CHEVRON_UP);
  float x = at.x + fold_w;
  if (nav.arrow)
  {
    const float  arrow  = font * k_nav_arrow_em;
    const ImVec2 centre(x + arrow * 0.5f + font * 0.2f, at.y + height * 0.5f);
    // 111 fix3: map north (default): the target's true bearing; turn: from the nose, in a ring
    // with a tick at the top (the nose)
    const double angle = turn_arrow ? nav.relative_deg : nav.bearing_true_deg;
    if (turn_arrow)
    {
      const ImU32 ring = instrument_u32_cai(pal.instrument_label);
      draw->AddCircle(centre, arrow * 0.62f, ring, 24, 1.2f);
      draw->AddLine(ImVec2(centre.x, centre.y - arrow * 0.62f), ImVec2(centre.x, centre.y - arrow * 0.78f), ring, 2.0f);
    }
    draw_turn_arrow_cai(draw, centre, arrow * (turn_arrow ? 0.8f : 1.0f), angle, instrument_u32_cai(pal.instrument_value));
    // the same place, a tooltip that says it in words
    if (ImGui::IsMouseHoveringRect(ImVec2(x, at.y), ImVec2(x + arrow + font * 0.4f, at.y + height)))
    {
      double turn = std::fmod(nav.relative_deg + 540.0, 360.0) - 180.0;
      const std::string words = std::abs(turn) < 5.0 ? std::string("The target is ahead")
                                                     : fmt::format("Turn {} {:.0f}\u00b0{}", turn < 0.0 ? "left" : "right", std::abs(turn), std::abs(turn) > 90.0 ? " (the target is behind you)" : "");
      ui_tooltip_cai(fmt::format("{}\n{}", words, turn_arrow ? "The arrow points from your nose (Settings: Direction arrow)" : "The arrow points as on the map, north up (Settings: Direction arrow)").c_str());
    }
    x += arrow + font * 0.8f;
  }
  ImFont*     bold     = fonts::font_or_regular_cai(fonts::bold);
  const float label_fs = font * k_readout_label_scale;
  const float value_fs = font * k_readout_value_scale;
  if (nav.inactive)
  {
    // 112 fix5: the note, then the timer on the same line (they were drawn on top of each
    // other); with a timer the note is cut at the end, the timer stays whole
    const char*       text     = ICON_FA_EYE " Navigation assistance is inactive";
    const float       keep     = nav.timer ? font * k_nav_timer_keep_em : 0.0f;
    const float       room     = std::max(0.0f, at.x + width - font * 0.5f - x - keep);
    std::string       shown    = text;
    while (shown.size() > 3 && bold->CalcTextSizeA(value_fs, FLT_MAX, 0.0f, shown.c_str()).x > room)
    {
      shown.pop_back();
      while (!shown.empty() && (static_cast<unsigned char>(shown.back()) & 0xC0) == 0x80)
        shown.pop_back();
      if (bold->CalcTextSizeA(value_fs, FLT_MAX, 0.0f, (shown + "...").c_str()).x <= room)
      {
        shown += "...";
        break;
      }
    }
    draw->AddText(bold, value_fs, ImVec2(x, at.y + (height - value_fs) * 0.5f), instrument_u32_cai(pal.instrument_warn), shown.c_str());
    x += bold->CalcTextSizeA(value_fs, FLT_MAX, 0.0f, shown.c_str()).x + font * 0.6f;
  }
  else
  {
    const std::pair<const char*, const std::string*> pairs[] = { { "DIST", &nav.distance }, { "BRG", &nav.bearing }, { "ETE", &nav.ete }, { "LEFT", &nav.time_left } };
    for (const auto& [name, text] : pairs)
    {
      if (text->empty())
        continue;
      const float name_w = ImGui::GetFont()->CalcTextSizeA(label_fs, FLT_MAX, 0.0f, name).x;
      const float text_w = bold->CalcTextSizeA(value_fs, FLT_MAX, 0.0f, text->c_str()).x;
      if (x + name_w + text_w + font * 0.4f > at.x + width)
        break;   // no room: the rest is left out (the order says what matters most)
      draw->AddText(ImGui::GetFont(), label_fs, ImVec2(x, at.y + (height - label_fs) * 0.55f), label, name);
      draw->AddText(bold, value_fs, ImVec2(x + name_w + font * 0.35f, at.y + (height - value_fs) * 0.5f), value, text->c_str());
      x += name_w + font * 0.35f + text_w + font * 1.6f;
    }
  }
  // build 102: the soonest timer right after (its icon is the spacer), in its colour; cut to fit
  if (nav.timer)
  {
    // lighter on the dark bar
    const ImVec4      strong = timer_colour_cai(*nav.timer);
    const ImU32       colour = ImGui::GetColorU32(ImVec4(strong.x + (1.0f - strong.x) * 0.4f, strong.y + (1.0f - strong.y) * 0.4f,
                                                         strong.z + (1.0f - strong.z) * 0.4f, 1.0f));
    const std::string clock  = clock_text_cai(std::ceil(nav.timer->left_sec));
    const char*       icon   = timer_icon_cai(nav.timer->kind);
    const ImU32       label_colour = ImGui::GetColorU32(k_timer_label_colour);   // 102 fix6: the icon and words in yellow
    const float       icon_w = ImGui::CalcTextSize(icon).x;
    const float       clock_w = bold->CalcTextSizeA(value_fs, FLT_MAX, 0.0f, clock.c_str()).x;
    const float       room   = at.x + width - font * 0.5f - x;
    if (room > icon_w + clock_w + font * 0.6f)
    {
      draw->AddText(ImVec2(x, at.y + (height - font) * 0.5f), label_colour, icon);
      x += icon_w + font * 0.4f;
      const float words_room = room - icon_w - clock_w - font * 1.0f;
      std::string words      = nav.timer->text;
      while (!words.empty() && ImGui::GetFont()->CalcTextSizeA(label_fs, FLT_MAX, 0.0f, (words + "...").c_str()).x > words_room)
        words.pop_back();
      if (words != nav.timer->text && !words.empty())
        words += "...";
      if (!words.empty())
      {
        draw->AddText(ImGui::GetFont(), label_fs, ImVec2(x, at.y + (height - label_fs) * 0.55f), label_colour, words.c_str());
        x += ImGui::GetFont()->CalcTextSizeA(label_fs, FLT_MAX, 0.0f, words.c_str()).x + font * 0.35f;
      }
      draw->AddText(bold, value_fs, ImVec2(x, at.y + (height - value_fs) * 0.5f), colour, clock.c_str());
    }
  }
  ImGui::SetCursorScreenPos(ImVec2(at.x, at.y + height + ImGui::GetStyle().ItemSpacing.y));
  ImGui::Dummy(ImVec2(width, 0.0f));
}

// 102 fix6: the floating deck's timer: a dark strip, icon and words in yellow, the time in the
// timer's colour (lighter, as on the nav bar), larger than the text
void ui_deck_timer_strip_cai(const mx::engine::mission_runner_cai::running_timer& timer, bool big)
{
  const auto&  pal    = theme::palette_cai();
  const float  font   = ImGui::GetFontSize();
  ImFont*      bold   = fonts::font_or_regular_cai(fonts::bold);
  const float  clock_fs = font * (big ? 1.6f : 1.25f);
  const float  height = clock_fs + font * 0.6f;
  const float  width  = ImGui::GetContentRegionAvail().x;
  const ImVec2 at     = ImGui::GetCursorScreenPos();
  ImDrawList*  draw   = ImGui::GetWindowDrawList();
  draw->AddRectFilled(at, ImVec2(at.x + width, at.y + height), instrument_u32_cai(pal.instrument_bg), font * 0.35f);
  const ImVec4      strong = timer_colour_cai(timer);
  const ImU32       clock_colour = ImGui::GetColorU32(ImVec4(strong.x + (1.0f - strong.x) * 0.4f, strong.y + (1.0f - strong.y) * 0.4f,
                                                             strong.z + (1.0f - strong.z) * 0.4f, 1.0f));
  const ImU32       label_colour = ImGui::GetColorU32(k_timer_label_colour);
  const std::string clock   = timer_clock_cai(timer);
  const char*       icon    = timer_icon_cai(timer.kind);
  const float       pad     = font * 0.5f;
  const float       clock_w = bold->CalcTextSizeA(clock_fs, FLT_MAX, 0.0f, clock.c_str()).x;
  const float       icon_w  = ImGui::CalcTextSize(icon).x;
  float             x       = at.x + pad;
  draw->AddText(ImVec2(x, at.y + (height - font) * 0.5f), label_colour, icon);
  x += icon_w + pad * 0.7f;
  // the words: cut to fit; the time always stays
  const float words_room = at.x + width - pad - clock_w - pad - x;
  std::string words      = timer.text;
  while (!words.empty() && ImGui::CalcTextSize((words + "...").c_str()).x > words_room)
    words.pop_back();
  if (words != timer.text && !words.empty())
    words += "...";
  if (!words.empty())
    draw->AddText(ImVec2(x, at.y + (height - font) * 0.5f), label_colour, words.c_str());
  draw->AddText(bold, clock_fs, ImVec2(at.x + width - pad - clock_w, at.y + (height - clock_fs) * 0.5f), clock_colour, clock.c_str());
  ImGui::Dummy(ImVec2(width, height));
  if (ImGui::IsItemHovered())
    ui_tooltip_cai(timer_text_cai(timer).c_str());
}

// 98 fix2: the chip on a map (top-left): open: arrow, distance, bearing, ETE; folded: arrow and
// distance. True when clicked (the caller opens or folds). "rect" gets its place (to block the map's mouse).
bool ui_nav_chip_cai(const nav_readout& nav, ImVec2 at, bool folded, ImVec4& rect)
{
  if (!nav.show)
    return false;
  const auto& pal      = theme::palette_cai();
  const float font     = ImGui::GetFontSize();
  ImFont*     bold     = fonts::font_or_regular_cai(fonts::bold);
  const float value_fs = font * k_nav_chip_scale;
  const float height   = font * k_nav_chip_height_em;
  const float arrow    = nav.arrow ? font * k_nav_chip_arrow_em : 0.0f;
  std::string text;
  if (nav.inactive)
    text = folded ? "off" : "Navigation assistance is inactive";
  else if (folded)
    text = nav.distance.empty() ? nav.time_left : nav.distance;
  else
  {
    for (const auto* part : { &nav.distance, &nav.bearing, &nav.ete, &nav.time_left })
      if (!part->empty())
        text += (text.empty() ? "" : "  \xC2\xB7  ") + *part;
  }
  if (text.empty() && nav.timer)   // build 102: between legs: the timer alone
    text = timer_text_cai(*nav.timer);
  const char*  chevron   = folded ? ICON_FA_CHEVRON_DOWN : ICON_FA_CHEVRON_UP;
  const float  chevron_w = ImGui::CalcTextSize(chevron).x;
  const float  text_w    = bold->CalcTextSizeA(value_fs, FLT_MAX, 0.0f, text.c_str()).x;
  const float  pad       = font * 0.45f;
  const ImVec2 size(pad + chevron_w + pad + (arrow > 0.0f ? arrow + pad : 0.0f) + text_w + pad, height);
  rect = ImVec4(at.x, at.y, at.x + size.x, at.y + size.y);
  bool clicked = false;
  if (ui_begin_floating_child_cai("##nav_chip", at, size, ImGuiChildFlags_None, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground))
  {
    clicked            = ImGui::InvisibleButton("##nav_chip_button", size);
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* draw   = ImGui::GetWindowDrawList();
    draw->AddRectFilled(at, ImVec2(at.x + size.x, at.y + size.y), instrument_u32_cai(pal.instrument_bg, hovered ? 1.0f : k_nav_chip_alpha), font * 0.4f);
    draw->AddRect(at, ImVec2(at.x + size.x, at.y + size.y), instrument_u32_cai(pal.instrument_line), font * 0.4f, 0, 1.5f);
    float x = at.x + pad;
    draw->AddText(ImVec2(x, at.y + (height - ImGui::GetFontSize()) * 0.5f), instrument_u32_cai(pal.instrument_label), chevron);
    x += chevron_w + pad;
    if (arrow > 0.0f)
    {
      // 102 fix12: on a map (north up) the arrow points the way the line goes, not the turn
      draw_turn_arrow_cai(draw, ImVec2(x + arrow * 0.5f, at.y + height * 0.5f), arrow, nav.bearing_true_deg, instrument_u32_cai(pal.instrument_value));
      x += arrow + pad;
    }
    draw->AddText(bold, value_fs, ImVec2(x, at.y + (height - value_fs) * 0.5f), instrument_u32_cai(nav.inactive ? pal.instrument_warn : pal.instrument_value), text.c_str());
    if (hovered)
      ui_tooltip_cai(folded ? "Distance to the target. The arrow: its direction on the map (north up). Click: distance, bearing (magnetic), ETE"
                            : "The arrow: the target's direction on the map (north up)  \xC2\xB7  distance  \xC2\xB7  bearing (magnetic)  \xC2\xB7  ETE (time to "
                              "get there)  \xC2\xB7  time left. Click: fold");
  }
  ImGui::EndChild();
  return clicked;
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
    if (!big && !in_main)   // the pin; 112 fix2: and the window's fold "^" corner (it was covered)
      right += ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x + ui_top_right_reserve_cai();
    // 108 fix9: the Flight page: a fold button: the card shrinks to this line (more map)
    if (in_main)
    {
      ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
      if (ImGui::SmallButton(m_card_folded ? ICON_FA_CHEVRON_RIGHT "##deck_fold" : ICON_FA_CHEVRON_DOWN "##deck_fold"))
        m_card_folded = !m_card_folded;
      ImGui::PopStyleColor();
      if (ImGui::IsItemHovered())
        ui_tooltip_cai(m_card_folded ? "Show the whole card" : "Fold the card to this line (more room for the map)");
      ImGui::SameLine();
    }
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
      // 112 fix2: no "open the Mission-X window" here (the buttons row has it): this corner is the
      // window's fold "^" (this green button covered it and looked like a minimize button)
    }
  }

  // 108 fix9: folded: the title line only (a finished mission always shows its end)
  if (in_main && m_card_folded && !runner->is_finished_cai())
    return;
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
  // 102 fix6: the floating deck: the soonest timer on a dark strip (the yellow words read on any
  // deck colour); the Mission-X window has it in the nav bar. Not with the countdown (the same wait).
  if (!in_main && !runner->countdown_cai())
    if (const auto timers = runner->running_timers_cai(); !timers.empty())
      ui_deck_timer_strip_cai(timers.front(), big);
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
      // build 99: a long message scrolls inside a capped box; "Next" stays in view
      ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, 0.0f), ImVec2(FLT_MAX, font * k_deck_message_max_em));
      if (ImGui::BeginChild("##deck_message_text", ImVec2(0, 0), ImGuiChildFlags_AutoResizeY))
      {
        ImGui::PushFont(nullptr, theme::help_font_size_cai() + (big ? 4.0f : 0.0f));
        ImGui::TextWrapped("%s", message->text.c_str());
        ImGui::PopFont();
      }
      ImGui::EndChild();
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
    // build 99: the text for the "i" card, read when it opens or the leg changes (a text file is read once)
    if (const std::string key = fmt::format("{}|{}", static_cast<const void*>(runner), leg->id); m_info_leg != key)   // a new mission or leg
    {
      m_info_leg     = key;
      m_info_mission = runner->mission_description_cai();
      m_info_leg_txt = runner->leg_description_cai(leg->id);
    }
    const bool has_info = !m_info_mission.empty() || !m_info_leg_txt.empty();
    // build 99: one line (cut with "...", the whole text in the tooltip), the "i" at its end
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase + (big ? 10.0f : 3.0f));
    const std::string line   = ICON_FA_BULLSEYE " " + now_text_cai(definition, leg->id);   // 98 fix3: a target (the nav bar has the arrow)
    const float       info_w = has_info ? ImGui::GetFontSize() + 8.0f + ImGui::GetStyle().ItemSpacing.x : 0.0f;
    const float       room   = std::max(ImGui::GetFontSize() * 4.0f, ImGui::GetContentRegionAvail().x - info_w);
    const std::string shown  = ui_fit_text_cai(line, room);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(shown.c_str());
    if (shown != line && ImGui::IsItemHovered())
      ui_tooltip_cai(line.c_str());
    if (has_info)
    {
      ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowContentRegionMax().x - info_w + ImGui::GetStyle().ItemSpacing.x));
      if (ui_icon_toggle_cai("##deck_info", ICON_FA_INFO_CIRCLE, m_show_info))
        LOG_TRACE(ui, "deck: the description card {}", m_show_info ? "opened" : "closed");
      if (ImGui::IsItemHovered())
        ui_tooltip_cai(m_show_info ? "Close the description" : "The mission's description (and this leg's)");
    }
    ImGui::PopFont();
    // build 99: the description card, above the buttons: scrolls when long (the map does not jump)
    if (m_show_info && has_info)
    {
      ImGui::SetNextWindowSizeConstraints(ImVec2(0.0f, 0.0f), ImVec2(FLT_MAX, font * k_deck_info_max_em));
      if (ImGui::BeginChild("##deck_info_card", ImVec2(0, 0), ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding))
      {
        ImGui::PushFont(nullptr, theme::help_font_size_cai() + (big ? 4.0f : 0.0f));
        if (!m_info_mission.empty())
          ImGui::TextWrapped("%s", m_info_mission.c_str());
        if (!m_info_leg_txt.empty())
        {
          if (!m_info_mission.empty())
          {
            ImGui::Spacing();
            ImGui::TextDisabled("This leg");
          }
          ImGui::TextWrapped("%s", m_info_leg_txt.c_str());
        }
        ImGui::PopFont();
      }
      ImGui::EndChild();
    }
    // 98 fix2: distance, bearing, ETE and time left: the bar under the header (and the maps' chip)
    if (const auto left = runner->leg_time_left_sec_cai(); left && !in_main)   // 98 fix1: in the readouts line there
      ImGui::TextColored(*left < 60 ? theme::k_error_text : text_colour, ICON_FA_HOURGLASS_HALF " %s left", clock_text_cai(*left).c_str());
  }
  else if (const auto park = runner->park_progress_cai())
  {
    // build 92: the last leg is done: park at the ramp (or End now: a success)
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
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase + (big ? 6.0f : 2.0f));
    ImGui::TextWrapped(ICON_FA_SPINNER " %s", waiting.c_str());
    ImGui::PopFont();
    ImGui::TextDisabled("\"End now\" ends the mission here (ended early).");
  }
  ImGui::PopStyleColor(2);

  // step 3: the buttons (build 88: a button that does not fit goes to the next line)
  ImGui::Spacing();
  auto lmbda_avail = []() { return ImGui::GetContentRegionAvail().x; };
  auto lmbda_wrap = [&](const char* label) {
    const float width = ImGui::CalcTextSize(label, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2.0f;
    if (ImGui::GetCursorPosX() > ImGui::GetStyle().WindowPadding.x + 1.0f && lmbda_avail() < width)
      ImGui::NewLine();
  };
  // 88 fix2: the Mission-X window, with a label (the header's small icon was easy to miss)
  // build 91: the floating deck is slim: icons only (the tooltip says what each does); labels
  // where there is room (the Mission-X window's Flight page, VR)
  // 108 fix9: a small Mission-X window: Map, Notes, Markers, Details and Save as icons (their
  // names in the tooltips); Stop and End now keep their text
  const ImVec2 view_size = ImGui::GetMainViewport()->Size;
  const bool   small     = in_main && !big && (view_size.x < font * k_deck_small_width_em || view_size.y < font * k_deck_small_height_em);
  const bool   labels    = (in_main || big) && !small;
  const bool   end_text  = in_main || big;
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
    if (!line_has_item || !in_main)   // 98 fix3: the floating deck: one row of icons, no dividers (each button wraps alone)
      return;
    if (lmbda_avail() < div_w + group_w)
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
  if (show_notes && !in_main)   // 112: the Mission-X window has Notes on its top toolbar already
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
    if (in_main)   // build 90: labels where there is room (108 fix9: the icon only in a small window)
    {
      const char* markers_label = labels ? ICON_FA_MAP_MARKER_ALT " Markers##deck_markers" : ICON_FA_MAP_MARKER_ALT "##deck_markers";
      lmbda_wrap(markers_label);
      if (markers ? ui_color_button_cai(markers_label, button, theme::k_saved) : ui_button_cai(markers_label, button))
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
  const char* details_label = labels ? ICON_FA_LIST " Details##deck_details" : ICON_FA_LIST "##deck_details";
  lmbda_group(in_main ? lmbda_w(details_label) : icon_w + sp);
  if (in_main)   // build 90: labels where there is room (108 fix9: the icon only in a small window)
  {
    if (m_details ? ui_color_button_cai(details_label, button, theme::k_saved) : ui_button_cai(details_label, button))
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
    // 102 fix4: the slot written last: "Save [ ]", "Save [1]" .. "[3]", then "[1]" again
    const std::string mark       = mx::engine::save_slot_mark_cai(m_flight.last_checkpoint_slot_cai());
    const std::string save_label = labels ? fmt::format(ICON_FA_SAVE " Save {}##deck_save", mark) : fmt::format(ICON_FA_SAVE " {}##deck_save", mark);
    lmbda_group(lmbda_w(save_label.c_str()));
    if (ui_button_cai(save_label.c_str(), button))
    {
      std::string error;
      const auto  file = m_flight.save_checkpoint_cai(m_saves_folder, m_datarefs, error);
      m_saved_note     = file.empty() ? "Not saved: " + error : fmt::format("Checkpoint saved in slot {}", m_flight.last_checkpoint_slot_cai());
      mx::util::status_board_instance_cai().post_cai(file.empty() ? mx::util::status_kind::warning : mx::util::status_kind::info, m_saved_note);
    }
    if (ImGui::IsItemHovered() && runner != nullptr)
    {
      // where the next Save goes (read only while pointed at)
      const auto& id   = runner->mission_cai().info.id;
      const int   next = mx::engine::next_checkpoint_slot_cai(m_saves_folder, id);
      std::string what = "empty";
      mx::engine::checkpoint_file old;
      std::string                 error;
      if (mx::engine::load_checkpoint_cai(mx::engine::checkpoint_slot_file_cai(m_saves_folder, id, next), old, error))
        what = "replaces the checkpoint of " + old.saved_at;
      ui_tooltip_cai(fmt::format("Save a checkpoint ({} slots per mission, cycled; load it from the Missions page).\nNext: slot {} ({})",
                                 mx::engine::k_checkpoint_slots, next, what).c_str());
    }
    ImGui::SameLine();
    line_has_item = true;
  }

  // group 4: Stop, then End now (End now stays last). 98 fix1: after Save (the compass has the right side)
  const bool  armed      = ui_clock_now_cai() - m_stop_armed_at < k_deck_stop_arm_sec;
  const char* stop_label = end_text ? (armed ? ICON_FA_STOP " Stop? click again" : ICON_FA_STOP " Stop##deck_stop") : ICON_FA_STOP "##deck_stop";
  // build 86: "End now" (a generated mission): the mission ends here as "ended early" (click twice)
  const bool  show_end   = can_end_now && end_now && can_end_now();
  const bool  end_armed  = ui_clock_now_cai() - m_end_armed_at < k_deck_stop_arm_sec;
  const char* end_label  = end_text ? (end_armed ? ICON_FA_FLAG_CHECKERED " End now? click again" : ICON_FA_FLAG_CHECKERED " End now")
                                  : ICON_FA_FLAG_CHECKERED "##deck_end_now";
  // 97 fix10: the group's real width (last frame) when known: a guess from the labels was short,
  // so End now went to the next line alone
  const float last_w     = std::max(lmbda_w(stop_label) + (show_end ? lmbda_w(end_label) : 0.0f), m_last_group_w);
  lmbda_group(last_w);
  if (!in_main && line_has_item)   // 98 fix3: the floating deck: a small gap before Stop instead of a divider
  {
    ImGui::Dummy(ImVec2(ImGui::GetFontSize() * k_deck_stop_gap_em, 1.0f));
    ImGui::SameLine();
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
