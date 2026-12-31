// =====================================================================================
// core/engine/runner.cpp
// Developer: Snagar.Dev
//
// Role:
//   The mission engine (see runner.hpp for the flow).
// =====================================================================================

#include "core/engine/runner.hpp"

#include <algorithm>
#include <utility>
#include <cmath>
#include <fstream>
#include <sstream>
#include <variant>

#include <fmt/format.h>

#include "core/log/log.hpp"
#include "core/mission/defaults.hpp"

namespace mx::engine
{
namespace
{

namespace mm = mx::mission;

constexpr int    k_max_action_depth   = 16;    // start_leg -> on_start -> start_leg ... stops here
constexpr int    k_max_position_depth = 8;     // a task's center refers to a trigger's center ...
constexpr double k_land_speed_mps     = 2.0;   // "stopped" on the ground
constexpr double k_score_every_sec    = 0.5;

// How long a message stays without a sound: 3 s at least, about 150 words a minute.
double message_seconds_cai(const std::string& text)
{
  int words = 0;
  bool in_word = false;
  for (char c : text)
  {
    const bool letter = !(c == ' ' || c == '\n' || c == '\t');
    if (letter && !in_word)
      ++words;
    in_word = letter;
  }
  return std::max(3.0, 1.5 + words * 0.4);
}

std::string value_text_cai(const mm::value& v)
{
  switch (v.type)
  {
    case mm::value::kind::boolean: return v.b ? "true" : "false";
    case mm::value::kind::integer: return std::to_string(v.i);
    case mm::value::kind::number:  return fmt::format("{}", v.d);
    case mm::value::kind::text:    return "\"" + v.s + "\"";
  }
  return {};
}

} // namespace


const char* run_state_name_cai(run_state s)
{
  switch (s)
  {
    case run_state::not_started: return "not started";
    case run_state::running:     return "running";
    case run_state::success:     return "success";
    case run_state::fail:        return "failed";
    case run_state::stopped:     return "stopped";
    case run_state::ended_early: return "ended early";
  }
  return "";
}

const char* finish_how_text_cai(finish_how how)
{
  switch (how)
  {
    case finish_how::not_yet:      return "not yet";
    case finish_how::last_leg:     return "the last leg done";
    case finish_how::planned_ramp: return "parked at the planned ramp";
    case finish_how::opensam_ramp: return "parked at an OpenSAM gate";
    case finish_how::end_now:      return "ended with End now";
    case finish_how::ended_here:   return "the last leg ended here";
    case finish_how::ended_early:  return "ended early";
    case finish_how::by_action:    return "ended by the mission";
    case finish_how::failed:       return "failed";
    case finish_how::stopped:      return "stopped";
    case finish_how::diverted:     return "diverted to the alternate";
  }
  return "";
}

const char* leg_state_name_cai(leg_state s)
{
  switch (s)
  {
    case leg_state::waiting: return "waiting";
    case leg_state::active:  return "active";
    case leg_state::success: return "done";
    case leg_state::fail:    return "failed";
    case leg_state::skipped: return "skipped";
  }
  return "";
}

const char* task_state_name_cai(task_state s)
{
  switch (s)
  {
    case task_state::waiting: return "waiting";
    case task_state::active:  return "active";
    case task_state::holding: return "holding";
    case task_state::done:    return "done";
  }
  return "";
}

// ---- setup -----------------------------------------------------------------------------

mission_runner_cai::mission_runner_cai(mm::mission m, const mx::sim::sim_interface_cai& sim, std::filesystem::path mission_folder)
  : m_mission(std::move(m)), m_sim(sim), m_folder(std::move(mission_folder))
{
  // 102 fix2: "legs_shown": "one_by_one": each leg is shown when it starts (generated or hand-made
  // alike); a leg's "hidden" too. A checkpoint restores what was shown.
  const bool generated = mission_shows_legs_one_by_one_cai(m_mission);
  std::size_t index    = 0;
  for (const auto& l : m_mission.flight_plan.legs)
  {
    leg_status ls;
    ls.id       = l.id;
    ls.revealed = !l.hidden.value_or(false) && !(generated && index > 0);
    ++index;
    for (const auto& t : l.tasks)
      ls.tasks.push_back(task_status{ t.id, task_state::waiting, std::nullopt, std::nullopt, 0.0 });
    m_legs.push_back(ls);
  }
  for (const auto& t : m_mission.triggers)
    m_triggers.push_back(trigger_status{ t.id, false, 0 });
}

void mission_runner_cai::start_cai()
{
  if (m_state != run_state::not_started)
    return;
  m_state      = run_state::running;
  m_start_time = now_cai();
  const auto p = m_sim.plane_cai();
  m_plane_at_start         = { p.lat, p.lon };
  m_plane_heading_at_start = p.heading_deg;
  for (const auto& v : m_mission.variables)
    m_variables[v.id] = v.val;
  event_cai("mission started: " + m_mission.info.title);

  if (m_mission.flight_plan.legs.empty())
  {
    finish_cai(run_state::success, "no legs");
    return;
  }
  start_leg_cai(m_mission.flight_plan.legs.front().id);
}

void mission_runner_cai::stop_cai()
{
  if (m_state == run_state::running)
    finish_cai(run_state::stopped, "stopped by the pilot");
  m_message_queue.clear();
  m_message.reset();
}

// ---- small helpers ---------------------------------------------------------------------

void mission_runner_cai::event_cai(std::string text)
{
  engine_event e{ m_state == run_state::not_started ? 0.0 : now_cai() - m_start_time, std::move(text) };
  LOG_INFO("mission: {:.1f}s {}", e.time_sec, e.text);
  m_events.push_back(e);
  if (on_event)
    on_event(m_events.back());
}

void mission_runner_cai::finish_cai(run_state result, const std::string& why, finish_how how)
{
  if (m_state != run_state::running)
    return;
  if (how == finish_how::not_yet)
    how = result == run_state::success ? finish_how::last_leg
        : result == run_state::fail    ? finish_how::failed
        : result == run_state::stopped ? finish_how::stopped
                                       : finish_how::ended_early;
  m_how             = how;   // build 92
  m_choosing_finish = false;
  m_park_since.reset();
  m_state    = result;
  m_end_time = now_cai();
  for (auto& ls : m_legs)
    if (ls.state == leg_state::active)
    {
      ls.state    = result == run_state::success ? leg_state::success : leg_state::skipped;
      ls.end_time = m_end_time;
      if (on_leg_change)
        on_leg_change(ls.id, false);
    }
  m_active_leg.clear();
  m_countdown_until = 0.0;   // build 88
  m_countdown_next.clear();
  // build 96: the finish kind only when it says more than "why" ("last leg done; the last leg done")
  const std::string how_text = finish_how_text_cai(how);
  const bool        same     = how == finish_how::last_leg || how == finish_how::failed || how == finish_how::stopped || how_text == why;
  event_cai(same ? fmt::format("mission {} ({})", run_state_name_cai(result), why)
                 : fmt::format("mission {} ({}; {})", run_state_name_cai(result), why, how_text));
  if (m_legs_ended_here > 0)
    event_cai(fmt::format("legs ended with \"End this leg here\": {}", m_legs_ended_here));
}

// ---- build 92: the ways to finish ------------------------------------------------------

const mm::park_spot* mission_runner_cai::finish_park_cai() const
{
  const auto& legs = m_mission.flight_plan.legs;
  if (legs.empty() || !legs.back().target.park)
    return nullptr;
  return &*legs.back().target.park;
}

void mission_runner_cai::last_leg_done_cai()
{
  if (m_state != run_state::running)
    return;
  const auto* park = finish_park_cai();
  if (park == nullptr)
  {
    finish_cai(run_state::success, "last leg done");
    return;
  }
  m_choosing_finish = true;
  m_park_since.reset();
  event_cai(fmt::format("the last leg is done: park at {} ({:.6f}, {:.6f}), or End now", park->name ? "ramp " + *park->name : std::string("the ramp"),
                        park->lat, park->lon));
}

bool mission_shows_legs_one_by_one_cai(const mm::mission& m)
{
  return m.flight_plan.legs_shown.value_or(mm::k_legs_shown_all) == mm::k_legs_shown_one_by_one;   // 102 fix2: the file says so
}

std::vector<mission_runner_cai::running_timer> mission_runner_cai::running_timers_cai() const
{
  std::vector<running_timer> timers;
  if (m_state != run_state::running)
    return timers;
  const double now = now_cai();
  auto lmbda_add = [&](timer_kind kind, double left, std::string text) {
    timers.push_back(running_timer{ kind, std::max(0.0, left), std::move(text) });
  };
  // the active leg's tasks that are holding
  if (const auto* status = active_leg_cai())
    if (const auto* def = leg_def_cai(status->id))
      for (const auto& ts : status->tasks)
      {
        if (ts.state != task_state::holding)
          continue;
        const auto found = std::find_if(def->tasks.begin(), def->tasks.end(), [&](const mm::task& t) { return t.id == ts.id; });
        if (found == def->tasks.end())
          continue;
        if (const auto* loc = std::get_if<mm::task_location>(&found->kind); loc != nullptr && ts.hold_start)
          lmbda_add(timer_kind::hold, loc->hold_sec.value_or(0.0) - (now - *ts.hold_start),
                    loc->on_ground.value_or(false) ? "On the ground: stay" : "Inside: stay");
        else if (const auto* lh = std::get_if<mm::task_land_hover>(&found->kind))
        {
          if (ts.land_start)
            lmbda_add(timer_kind::hold, (lh->land && lh->land->hold_sec ? *lh->land->hold_sec : mm::k_default_land_hold_sec) - (now - *ts.land_start),
                      "Landed: stay");
          if (ts.hold_start)
            lmbda_add(timer_kind::hold, (lh->hover && lh->hover->hold_sec ? *lh->hover->hold_sec : mm::k_default_hover_hold_sec) - (now - *ts.hold_start),
                      "Hover: stay");
        }
      }
  // parked at the finish ramp
  if (m_choosing_finish && m_park_since)
    lmbda_add(timer_kind::hold, k_park_hold_sec - (now - *m_park_since), "Parked: stay");
  if (const auto countdown = countdown_cai())
    lmbda_add(timer_kind::wait, countdown->left_sec, countdown->text.empty() ? std::string("Next leg in") : countdown->text);
  if (const auto left = leg_time_left_sec_cai())
    lmbda_add(timer_kind::time_left, *left, "Time left on this leg");
  std::stable_sort(timers.begin(), timers.end(), [](const running_timer& a, const running_timer& b) { return a.left_sec < b.left_sec; });
  return timers;
}

std::optional<mission_runner_cai::park_progress> mission_runner_cai::park_progress_cai() const
{
  const auto* park = finish_park_cai();
  if (!m_choosing_finish || park == nullptr || m_state != run_state::running)
    return std::nullopt;
  const auto    plane = m_sim.plane_cai();
  park_progress out;
  out.name       = park->name.value_or("");
  out.distance_m = distance_m_cai({ plane.lat, plane.lon }, { park->lat, park->lon });
  out.held_sec   = m_park_since ? std::max(0.0, now_cai() - *m_park_since) : 0.0;
  return out;
}

void mission_runner_cai::update_finish_cai()
{
  const auto* park = finish_park_cai();
  if (!m_choosing_finish || park == nullptr)
    return;
  if (opensam_parked && opensam_parked())
  {
    finish_cai(run_state::success, "parked", finish_how::opensam_ramp);
    return;
  }
  const auto   plane  = m_sim.plane_cai();
  const double away_m = distance_m_cai({ plane.lat, plane.lon }, { park->lat, park->lon });
  const bool   inside = plane.on_ground && away_m <= k_park_radius_m && plane.ground_speed_mps < k_park_max_speed_mps;
  if (!inside)
  {
    m_park_since.reset();
    return;
  }
  if (!m_park_since)
    m_park_since = now_cai();
  else if (now_cai() - *m_park_since >= k_park_hold_sec)
    finish_cai(run_state::success, fmt::format("parked {:.0f} m from the ramp", away_m), finish_how::planned_ramp);
}

void mission_runner_cai::end_now_cai()
{
  if (m_state != run_state::running)
    return;
  // 108: a success only inside the destination (its airport's boundary or its landing area)
  if (m_choosing_finish && inside_finish_area_cai())
  {
    finish_cai(run_state::success, "the pilot pressed End now after the last leg", finish_how::end_now);
    return;
  }
  if (m_choosing_finish)
    event_cai("End now: outside the destination's area, so it is not a success");
  end_early_cai();
}

// 108: the last leg's target tasks: a location task's area, a land / hover task's landing ring
bool mission_runner_cai::inside_finish_area_cai() const
{
  const auto& legs = m_mission.flight_plan.legs;
  if (legs.empty())
    return true;
  const auto& last    = legs.back();
  const auto  plane   = m_sim.plane_cai();
  bool        checked = false;
  for (const auto& task : last.tasks)
  {
    if (const auto* location = std::get_if<mm::task_location>(&task.kind))
    {
      checked = true;
      if (inside_area_cai(location->where, location->subject, last.id))
        return true;
    }
    else if (const auto* land = std::get_if<mm::task_land_hover>(&task.kind))
    {
      const auto at = resolve_cai(land->at, last.id);
      if (!at)
        continue;
      checked             = true;
      const double radius = land->land && land->land->radius_m ? *land->land->radius_m : mm::k_default_land_radius_m;
      if (distance_m_cai({ plane.lat, plane.lon }, *at) <= radius)
        return true;
    }
  }
  return !checked;   // a last leg with no area: anywhere
}

void mission_runner_cai::update_alternate_cai()
{
  const auto& alternate = m_mission.flight_plan.alternate;
  if (!alternate || m_mission.flight_plan.legs.empty())
    return;
  // the last leg (on its way) or after it; never earlier
  const auto& last = m_mission.flight_plan.legs.back();
  const auto* ls   = leg_status_cai(last.id);
  if (!m_choosing_finish && (ls == nullptr || ls->state != leg_state::active || m_more_legs_coming))
    return;
  const auto plane = m_sim.plane_cai();
  const bool there = plane.on_ground && plane.ground_speed_mps < k_park_max_speed_mps && inside_area_cai(alternate->where, std::nullopt, last.id);
  if (!there)
  {
    m_alternate_since.reset();
    return;
  }
  if (!m_alternate_since)
    m_alternate_since = now_cai();
  else if (now_cai() - *m_alternate_since >= k_park_hold_sec)
    finish_cai(run_state::success, fmt::format("diverted to {}", alternate->icao), finish_how::diverted);
}

bool mission_runner_cai::end_leg_here_cai(const std::string& where)
{
  auto* ls = m_active_leg.empty() ? nullptr : leg_status_cai(m_active_leg);
  if (m_state != run_state::running || ls == nullptr || ls->state != leg_state::active)
    return false;
  ++m_legs_ended_here;
  event_cai(fmt::format("leg {} ended here by the pilot ({})", ls->id, where));
  const auto& legs   = m_mission.flight_plan.legs;
  const bool  last   = !legs.empty() && legs.back().id == ls->id && !m_more_legs_coming;
  for (auto& ts : ls->tasks)
    if (ts.state != task_state::done)
    {
      ts.state   = task_state::done;
      ts.done_at = now_cai();
    }
  if (last)
  {
    // the last leg ends here: the mission is a success (the planned ramp may be elsewhere);
    // 108: only inside the destination's area, else it ended early
    const bool inside = inside_finish_area_cai();
    end_leg_cai(*ls, true);
    if (m_state == run_state::running)
    {
      if (inside)
        finish_cai(run_state::success, "the last leg ended here", finish_how::ended_here);
      else
      {
        event_cai("End this leg here: outside the destination's area, so it is not a success");
        end_early_cai();
      }
    }
    return true;
  }
  end_leg_cai(*ls, true);
  return true;
}

double mission_runner_cai::elapsed_sec_cai() const
{
  if (m_state == run_state::not_started)
    return 0.0;
  return (is_finished_cai() ? m_end_time : now_cai()) - m_start_time;
}

const mm::leg* mission_runner_cai::leg_def_cai(const std::string& id) const
{
  for (const auto& l : m_mission.flight_plan.legs)
    if (l.id == id)
      return &l;
  return nullptr;
}

leg_status* mission_runner_cai::leg_status_cai(const std::string& id)
{
  for (auto& l : m_legs)
    if (l.id == id)
      return &l;
  return nullptr;
}

const leg_status* mission_runner_cai::leg_status_cai(const std::string& id) const
{
  for (const auto& l : m_legs)
    if (l.id == id)
      return &l;
  return nullptr;
}

const leg_status* mission_runner_cai::active_leg_cai() const
{
  return m_active_leg.empty() ? nullptr : leg_status_cai(m_active_leg);
}

std::optional<double> mission_runner_cai::leg_time_left_sec_cai() const
{
  const auto* ls = active_leg_cai();
  const auto* l  = ls != nullptr ? leg_def_cai(ls->id) : nullptr;
  if (l == nullptr || !l->time_limit_sec)
    return std::nullopt;
  return std::max(0.0, *l->time_limit_sec - (now_cai() - ls->start_time));
}

std::string mission_runner_cai::text_of_cai(const mm::text_block& tb) const
{
  if (tb.how != mm::text_block::form::file)
  {
    std::string out;
    for (std::size_t i = 0; i < tb.lines.size(); ++i)
      out += (i == 0 ? "" : "\n") + tb.lines[i];
    return out;
  }
  std::ifstream in(m_folder / "text" / tb.file, std::ios::binary);
  if (!in)
    return "(text file missing: text/" + tb.file + ")";
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

// ---- legs and actions ------------------------------------------------------------------

void mission_runner_cai::start_leg_cai(const std::string& leg_id)
{
  auto* ls = leg_status_cai(leg_id);
  const auto* l = leg_def_cai(leg_id);
  if (ls == nullptr || l == nullptr)
  {
    event_cai("start_leg: unknown leg '" + leg_id + "'");
    return;
  }
  if (m_state != run_state::running)
    return;

  // step 1: the leg that runs now is left (skipped) unless it already ended
  if (!m_active_leg.empty() && m_active_leg != leg_id)
    if (auto* cur = leg_status_cai(m_active_leg); cur != nullptr && cur->state == leg_state::active)
    {
      cur->state    = leg_state::skipped;
      cur->end_time = now_cai();
      if (on_leg_change)
        on_leg_change(cur->id, false);
      event_cai("leg " + cur->id + " left");
    }

  // step 2: the new leg (a leg can be started again: its tasks start over)
  const auto p              = m_sim.plane_cai();
  ls->state                 = leg_state::active;
  ls->revealed              = true;
  ls->start_time            = now_cai();
  ls->plane_at_start        = { p.lat, p.lon };
  ls->plane_heading_at_start = p.heading_deg;
  for (auto& ts : ls->tasks)
    ts = task_status{ ts.id, task_state::waiting, std::nullopt, std::nullopt, 0.0 };
  m_active_leg = leg_id;
  event_cai("leg " + leg_id + " started" + (l->title ? ": " + *l->title : std::string{}));
  if (on_leg_change)
    on_leg_change(leg_id, true);

  run_actions_cai(l->on_start);
}

void mission_runner_cai::end_leg_cai(leg_status& ls, bool success)
{
  const auto* l = leg_def_cai(ls.id);
  ls.state      = success ? leg_state::success : leg_state::fail;
  ls.end_time   = now_cai();
  const std::string leg_id = ls.id;   // "ls" may move if actions change the lists (they do not today)
  if (m_active_leg == leg_id)
    m_active_leg.clear();
  if (on_leg_change)
    on_leg_change(leg_id, false);
  event_cai("leg " + leg_id + (success ? " done" : " failed"));
  if (l == nullptr)
    return;

  // build 97: a leg done without its own message: the engine says so (and what is next)
  if (success && std::none_of(l->on_success.begin(), l->on_success.end(), [](const mm::action& a) { return std::holds_alternative<mm::action_play_message>(a.kind); }))
    queue_generic_message_cai(leg_done_text_cai(leg_id));
  const auto flags = run_actions_cai(success ? l->on_success : l->on_fail);
  if (m_state != run_state::running || flags.started_leg || flags.ended_mission || !m_active_leg.empty())
    return;

  if (!success)
  {
    finish_cai(run_state::fail, "leg " + leg_id + " failed");
    return;
  }
  // the next leg in the list, or the end
  const auto& legs = m_mission.flight_plan.legs;
  auto        it   = std::find_if(legs.begin(), legs.end(), [&](const mm::leg& x) { return x.id == leg_id; });
  const bool  next_here = it != legs.end() && std::next(it) != legs.end();
  // build 88: a countdown before the next leg (only when there is one, or one is coming)
  if (next_here || m_more_legs_coming)
  {
    // build 96: the leg's own "wait_after" (the mission file) first; else the host's (older files)
    countdown_ask ask;
    if (it != legs.end() && it->wait_after)
      ask = { it->wait_after->sec, it->wait_after->text.empty() ? std::string("Getting ready for the next leg") : it->wait_after->text };
    else if (leg_countdown)
      ask = leg_countdown(leg_id);
    if (ask.seconds > 0.0)
    {
      m_countdown_total = ask.seconds;
      m_countdown_until = now_cai() + ask.seconds;
      m_countdown_text  = ask.text;
      m_countdown_next  = next_here ? std::next(it)->id : std::string{};
      m_waiting_for_leg = !next_here;
      event_cai(fmt::format("countdown {:.0f} s before the next leg: {}", ask.seconds, ask.text));
      return;
    }
  }
  if (next_here)
    start_leg_cai(std::next(it)->id);
  else if (m_more_legs_coming)   // build 85: a generated mission: the next leg is on its way
  {
    m_waiting_for_leg = true;
    event_cai("waiting for the next leg");
  }
  else
    last_leg_done_cai();   // build 92
}

mission_runner_cai::action_flags mission_runner_cai::run_actions_cai(const mm::action_list& actions)
{
  action_flags flags;
  if (++m_action_depth > k_max_action_depth)
  {
    event_cai("actions stopped: too many actions start each other (a loop?)");
    --m_action_depth;
    return flags;
  }
  for (const auto& a : actions)
  {
    if (m_state != run_state::running)
      break;
    if (const auto* p = std::get_if<mm::action_play_message>(&a.kind))
      m_message_queue.push_back(p->message);
    else if (const auto* s = std::get_if<mm::action_start_leg>(&a.kind))
    {
      flags.started_leg = true;
      start_leg_cai(s->leg);
    }
    else if (const auto* r = std::get_if<mm::action_reveal_leg>(&a.kind))
    {
      if (auto* ls = leg_status_cai(r->leg))
      {
        ls->revealed = true;
        event_cai("leg " + r->leg + " revealed");
      }
    }
    else if (const auto* v = std::get_if<mm::action_set_variable>(&a.kind))
    {
      m_variables[v->name] = v->val;
      event_cai("variable " + v->name + " = " + value_text_cai(v->val));
    }
    else if (const auto* e = std::get_if<mm::action_end_mission>(&a.kind))
    {
      flags.ended_mission = true;
      finish_cai(e->result == mm::action_end_mission::result_type::success ? run_state::success : run_state::fail, "end_mission action",
                 e->result == mm::action_end_mission::result_type::success ? finish_how::by_action : finish_how::failed);
      break;
    }
  }
  --m_action_depth;
  return flags;
}

// ---- update ----------------------------------------------------------------------------

void mission_runner_cai::update_cai()
{
  if (m_state == run_state::not_started || m_state == run_state::stopped)
    return;
  update_messages_cai();
  if (m_state != run_state::running)
    return;
  update_triggers_cai();
  if (m_state == run_state::running)
    update_countdown_cai();   // build 88
  if (m_state == run_state::running)
    update_leg_cai();
  if (m_state == run_state::running)
    update_finish_cai();   // build 92
  if (m_state == run_state::running)
    update_alternate_cai();   // 108
  if (m_state == run_state::running)
    update_scoring_cai();
}

void mission_runner_cai::update_messages_cai()
{
  // step 1: the current message ends -> its on_end actions
  if (m_message && now_cai() - m_message->start_time >= m_message->duration_sec)
  {
    const std::string id = m_message->id;
    m_message.reset();
    if (m_state == run_state::running)
      for (const auto& msg : m_mission.messages)
        if (msg.id == id)
          run_actions_cai(msg.on_end);
  }

  // step 2: the next one
  while (!m_message && !m_message_queue.empty())
  {
    const std::string id = m_message_queue.front();
    m_message_queue.pop_front();
    // build 97: the engine's own message
    if (const auto generic = m_generic_messages.find(id); generic != m_generic_messages.end())
    {
      shown_message sm;
      sm.id           = id;
      sm.text         = generic->second;
      sm.generic      = true;
      sm.start_time   = now_cai();
      sm.duration_sec = message_seconds_cai(sm.text);
      m_message       = sm;
      event_cai("message " + id + ": " + sm.text);
      m_generic_messages.erase(generic);
      if (on_message)
        on_message(*m_message);
      continue;
    }
    const auto it = std::find_if(m_mission.messages.begin(), m_mission.messages.end(), [&](const mm::message& x) { return x.id == id; });
    if (it == m_mission.messages.end())
    {
      event_cai("play_message: unknown message '" + id + "'");
      continue;
    }
    shown_message sm;
    sm.id           = id;
    sm.text         = text_of_cai(it->text);
    sm.label        = it->label.value_or("");
    sm.label_color  = it->label_color.value_or("");
    sm.sound        = it->sound;
    sm.text_only    = it->text_only.value_or(false);   // build 97
    sm.start_time   = now_cai();
    sm.duration_sec = message_seconds_cai(sm.text);
    m_message       = sm;
    event_cai("message " + id);
    if (on_message)
      on_message(*m_message);
  }
}

std::string mission_runner_cai::mission_description_cai() const
{
  return m_mission.briefer ? text_of_cai(m_mission.briefer->text) : std::string{};
}

std::string mission_runner_cai::leg_description_cai(const std::string& leg_id) const
{
  const auto* leg = leg_def_cai(leg_id);
  return leg != nullptr && leg->description ? text_of_cai(*leg->description) : std::string{};
}

bool mission_runner_cai::leg_is_unknown_cai(const std::string& leg_id) const
{
  for (const auto& l : m_mission.flight_plan.legs)
    if (l.id == leg_id)
      return l.unknown.has_value();
  return false;
}

void mission_runner_cai::update_search_hint_cai(double within_m)
{
  if (m_state != run_state::running)
    return;
  const auto* leg = active_leg_cai();
  if (leg == nullptr || leg->id == m_search_hint_leg || !leg_is_unknown_cai(leg->id))
    return;
  const auto at = shown_target_cai(leg->id);
  if (!at)
    return;
  const auto   plane = sim_cai().plane_cai();
  const double away  = distance_m_cai({ plane.lat, plane.lon }, *at);
  if (away > within_m)
    return;
  m_search_hint_leg = leg->id;
  queue_generic_message_cai("You are near the search area. Start looking for the scene.");
  LOG_INFO("runner: leg {}: within {:.0f} m of the search marker ({:.0f} m): \"start looking\" sent", leg->id, within_m, away);
}

void mission_runner_cai::queue_generic_message_cai(std::string text)
{
  const std::string id   = fmt::format("_generic_{}", ++m_generic_count);
  m_generic_messages[id] = std::move(text);
  m_message_queue.push_back(id);
}

// "Leg 1 of 2 done: Trout Lake. Next: Tieton State, 42 nm, heading 023." (the next leg only when it
// may be seen; its distance from the plane now)
std::string mission_runner_cai::leg_done_text_cai(const std::string& leg_id) const
{
  const auto& legs  = m_mission.flight_plan.legs;
  const auto  it    = std::find_if(legs.begin(), legs.end(), [&](const mm::leg& x) { return x.id == leg_id; });
  if (it == legs.end())
    return "Leg done.";
  const auto  index = static_cast<std::size_t>(std::distance(legs.begin(), it));
  auto lmbda_name   = [](const mm::leg& leg) {
    if (leg.target.name)
      return *leg.target.name;
    return leg.title.value_or(leg.id);
  };
  std::string text = m_more_legs_coming ? fmt::format("Leg {} done: {}.", index + 1, lmbda_name(*it))
                                        : fmt::format("Leg {} of {} done: {}.", index + 1, legs.size(), lmbda_name(*it));
  if (std::next(it) != legs.end())
  {
    const auto& next   = *std::next(it);
    const bool  hidden = next.hidden.value_or(false);
    if (!hidden)
      if (const auto at = shown_target_cai(next.id))
      {
        const auto plane = m_sim.plane_cai();
        text += fmt::format(" Next: {}, {:.0f} nm, heading {:03.0f}.", lmbda_name(next),
                            distance_m_cai({ plane.lat, plane.lon }, *at) / k_m_per_nm, bearing_deg_cai({ plane.lat, plane.lon }, *at));
      }
  }
  return text;
}

void mission_runner_cai::set_message_duration_cai(double seconds)
{
  if (m_message && seconds > 0.0)
    m_message->duration_sec = seconds;
}

void mission_runner_cai::skip_message_cai()
{
  if (m_message)
    m_message->duration_sec = 0.0;
}

void mission_runner_cai::update_triggers_cai()
{
  for (std::size_t i = 0; i < m_mission.triggers.size() && m_state == run_state::running; ++i)
  {
    const auto& t  = m_mission.triggers[i];
    auto&       ts = m_triggers[i];
    const bool  active = t.active_in_legs.empty()
                      || std::find(t.active_in_legs.begin(), t.active_in_legs.end(), m_active_leg) != t.active_in_legs.end();
    if (!active)
    {
      ts.inside = false;
      continue;
    }
    bool inside = inside_area_cai(t.when.where, t.when.subject, m_active_leg);
    if (inside && t.when.on_ground)
      inside = m_sim.plane_cai().on_ground == *t.when.on_ground;

    if (inside && !ts.inside && (t.repeat.value_or(false) || ts.fire_count == 0))
    {
      ++ts.fire_count;
      event_cai("trigger " + t.id + " fired");
      ts.inside = true;
      run_actions_cai(t.actions);
    }
    ts.inside = inside;
  }
}

void mission_runner_cai::update_leg_cai()
{
  auto*       ls = leg_status_cai(m_active_leg);
  const auto* l  = leg_def_cai(m_active_leg);
  if (ls == nullptr || l == nullptr || ls->state != leg_state::active)
    return;

  // step 1: tasks
  for (std::size_t i = 0; i < l->tasks.size(); ++i)
  {
    const auto& t  = l->tasks[i];
    auto&       ts = ls->tasks[i];
    if (ts.state == task_state::done)
      continue;

    // depends_on: every task named must be done
    bool ready = true;
    for (const auto& dep : t.depends_on)
      for (const auto& other : ls->tasks)
        if (other.id == dep && other.state != task_state::done)
          ready = false;
    if (!ready)
    {
      ts.state = task_state::waiting;
      continue;
    }
    if (ts.state == task_state::waiting)
      ts.state = task_state::active;

    if (task_condition_cai(t, ts, *ls))
    {
      ts.state   = task_state::done;
      ts.done_at = now_cai();
      event_cai("task " + t.id + " done");
    }
  }

  // step 2: success, then the time limit
  if (success_cai(*l, *ls))
  {
    end_leg_cai(*ls, true);
    return;
  }
  if (l->time_limit_sec && now_cai() - ls->start_time >= *l->time_limit_sec)
  {
    event_cai("leg " + l->id + ": time is up");
    end_leg_cai(*ls, false);
  }
}

bool mission_runner_cai::task_condition_cai(const mm::task& t, task_status& ts, const leg_status& ls)
{
  const auto plane = m_sim.plane_cai();
  const double now = now_cai();

  // a timer: true once "met" has been true for "hold" seconds
  auto lmbda_hold = [&](bool met, std::optional<double>& since, double hold) {
    if (!met)
    {
      since.reset();
      return false;
    }
    if (!since)
      since = now;
    return now - *since >= hold;
  };

  if (const auto* loc = std::get_if<mm::task_location>(&t.kind))
  {
    bool met = inside_area_cai(loc->where, loc->subject, ls.id);
    if (met && loc->on_ground)
      met = plane.on_ground == *loc->on_ground;
    const bool done = lmbda_hold(met, ts.hold_start, loc->hold_sec.value_or(0.0));
    if (!done && ts.hold_start)
      ts.state = task_state::holding;
    else if (!done)
      ts.state = task_state::active;
    return done;
  }

  // land_hover: hover near its position ("at"), or land near it
  const auto* lh     = std::get_if<mm::task_land_hover>(&t.kind);
  const auto  target = lh != nullptr ? resolve_cai(lh->at, ls.id) : std::nullopt;
  if (lh == nullptr || !target)
    return false;
  const double dist = distance_m_cai({ plane.lat, plane.lon }, *target);

  const double hover_r    = lh->hover && lh->hover->radius_m ? *lh->hover->radius_m : mm::k_default_hover_radius_m;
  const double hover_hold = lh->hover && lh->hover->hold_sec ? *lh->hover->hold_sec : mm::k_default_hover_hold_sec;
  double       agl_low    = mm::k_default_hover_agl_low_ft;
  double       agl_high   = mm::k_default_hover_agl_high_ft;
  if (lh->hover && lh->hover->agl_ft)
  {
    agl_low  = lh->hover->agl_ft->low;
    agl_high = lh->hover->agl_ft->high;
  }
  const double agl_ft     = plane.agl_m / k_m_per_ft;
  const bool   hovering   = mm::hover_allowed_cai(*lh) && !plane.on_ground && dist <= hover_r && agl_ft >= agl_low && agl_ft <= agl_high;   // 102 fix7: allowed

  const double land_r     = lh->land && lh->land->radius_m ? *lh->land->radius_m : mm::k_default_land_radius_m;
  const double land_hold  = lh->land && lh->land->hold_sec ? *lh->land->hold_sec : mm::k_default_land_hold_sec;
  const bool   landed     = plane.on_ground && dist <= land_r && plane.ground_speed_mps <= k_land_speed_mps;

  const bool done = lmbda_hold(hovering, ts.hold_start, hover_hold) || lmbda_hold(landed, ts.land_start, land_hold);
  ts.state        = done ? task_state::done : (ts.hold_start || ts.land_start ? task_state::holding : task_state::active);
  return done;
}

bool mission_runner_cai::success_cai(const mm::leg& l, const leg_status& ls) const
{
  auto lmbda_done = [&](const std::string& id) {
    for (const auto& ts : ls.tasks)
      if (ts.id == id)
        return ts.state == task_state::done;
    return false;
  };

  if (l.success)
  {
    std::function<bool(const mm::success_expr&)> lmbda_eval = [&](const mm::success_expr& e) -> bool {
      switch (e.op)
      {
        case mm::success_expr::op_type::task:   return lmbda_done(e.task_id);
        case mm::success_expr::op_type::all_of: return std::all_of(e.children.begin(), e.children.end(), lmbda_eval);
        case mm::success_expr::op_type::any_of: return std::any_of(e.children.begin(), e.children.end(), lmbda_eval);
        case mm::success_expr::op_type::not_op: return !e.children.empty() && !lmbda_eval(e.children.front());
      }
      return false;
    };
    return lmbda_eval(*l.success);
  }
  // default: every mandatory task (none = done at once)
  for (const auto& t : l.tasks)
    if (t.mandatory.value_or(mm::k_default_task_mandatory) && !lmbda_done(t.id))
      return false;
  return true;
}

// ---- positions and areas ---------------------------------------------------------------

std::optional<geo_point> mission_runner_cai::leg_target_cai(const std::string& leg_id) const
{
  return leg_target_depth_cai(leg_id, 0);
}

std::optional<geo_point> mission_runner_cai::shown_target_cai(const std::string& leg_id) const
{
  if (const auto* l = leg_def_cai(leg_id); l != nullptr && l->unknown)
    return geo_point{ l->unknown->lat, l->unknown->lon };
  return leg_target_cai(leg_id);
}

// The leg's target = the position of its target task (FIXES D30); none without one.
std::optional<geo_point> mission_runner_cai::leg_target_depth_cai(const std::string& leg_id, int depth) const
{
  const auto* l = leg_def_cai(leg_id);
  if (l == nullptr || !l->target.has_task() || depth > k_max_position_depth)
    return std::nullopt;
  for (const auto& t : l->tasks)
    if (t.id == l->target.task)
      return task_position_cai(t, leg_id, depth + 1);
  return std::nullopt;
}

// A task's position: its area's center, or a land / hover task's "at".
std::optional<geo_point> mission_runner_cai::task_position_cai(const mm::task& t, const std::string& leg_id, int depth) const
{
  if (const auto* loc = std::get_if<mm::task_location>(&t.kind))
    return area_center_cai(loc->where, leg_id, depth);
  if (const auto* lh = std::get_if<mm::task_land_hover>(&t.kind))
    return resolve_depth_cai(lh->at, leg_id, depth + 1);
  return std::nullopt;
}

std::optional<geo_point> mission_runner_cai::resolve_cai(const mm::center_ref& c, const std::string& leg_id) const
{
  return resolve_depth_cai(c, leg_id, 0);
}

std::optional<geo_point> mission_runner_cai::area_center_cai(const mm::area& a, const std::string& leg_id, int depth) const
{
  if (const auto* c = std::get_if<mm::area_circle>(&a.shape))
    return c->center ? resolve_depth_cai(*c->center, leg_id, depth + 1) : leg_target_depth_cai(leg_id, depth + 1);
  const auto& poly = std::get<mm::area_polygon>(a.shape);
  std::vector<geo_point> pts;
  for (const auto& p : poly.points)
    pts.push_back({ p.lat, p.lon });
  return polygon_center_cai(pts);
}

std::optional<geo_point> mission_runner_cai::resolve_depth_cai(const mm::center_ref& c, const std::string& leg_id, int depth) const
{
  if (depth > k_max_position_depth)
    return std::nullopt;

  // step 1: the base point
  std::optional<geo_point> base;
  double                   heading = m_plane_heading_at_start;
  if (const auto* ls = leg_status_cai(leg_id))
    heading = ls->plane_heading_at_start;

  if (c.at)
    base = geo_point{ c.at->lat, c.at->lon };
  else if (c.leg_target)
    base = leg_target_depth_cai(*c.leg_target, depth + 1);
  else if (c.task)
  {
    const auto* l = leg_def_cai(c.task->leg);
    if (l != nullptr)
      for (const auto& t : l->tasks)
        if (t.id == c.task->task)
          base = task_position_cai(t, l->id, depth);
  }
  else if (c.trigger)
  {
    for (const auto& t : m_mission.triggers)
      if (t.id == *c.trigger)
        base = area_center_cai(t.when.where, leg_id, depth);
  }
  else if (c.plane)
  {
    const auto* ls = leg_status_cai(leg_id);
    base           = ls != nullptr && ls->state != leg_state::waiting ? ls->plane_at_start : m_plane_at_start;
  }
  else
    base = leg_target_depth_cai(leg_id, depth + 1);   // the own target

  if (!base || !c.offset)
    return base;

  // step 2: the offset
  const auto&  o       = *c.offset;
  const double bearing = o.bearing_deg.value_or(0.0) + (o.bearing_from.value_or(mm::bearing_ref::north) == mm::bearing_ref::plane_heading ? heading : 0.0);
  const double dist    = o.distance_m.value_or(0.0) + o.plus_wing_span.value_or(0.0) * m_sim.wing_span_m_cai();
  return destination_cai(*base, bearing, dist);
}

bool mission_runner_cai::inside_area_cai(const mm::area& a, std::optional<mm::subject_type> subject, const std::string& leg_id) const
{
  // step 1: where the subject is
  geo_point pos;
  double    agl_m  = 0.0;
  double    elev_m = 0.0;
  if (subject.value_or(mm::subject_type::plane) == mm::subject_type::camera)
  {
    const auto c = m_sim.camera_cai();
    pos          = { c.lat, c.lon };
    agl_m        = c.agl_m;
    elev_m       = c.elev_m;
  }
  else
  {
    const auto p = m_sim.plane_cai();
    pos          = { p.lat, p.lon };
    agl_m        = p.agl_m;
    elev_m       = p.elev_m;
  }

  // step 2: the shape
  if (const auto* c = std::get_if<mm::area_circle>(&a.shape))
  {
    const auto center = c->center ? resolve_cai(*c->center, leg_id) : leg_target_cai(leg_id);
    if (!center)
      return false;
    const double radius = c->radius_nm ? *c->radius_nm * k_m_per_nm : c->radius_m.value_or(0.0);
    if (distance_m_cai(pos, *center) > radius)
      return false;
  }
  else
  {
    std::vector<geo_point> pts;
    for (const auto& p : std::get<mm::area_polygon>(a.shape).points)
      pts.push_back({ p.lat, p.lon });
    if (pts.size() < 3 || !inside_polygon_cai(pos, pts))
      return false;
  }

  // step 3: the height bands
  const double agl_ft  = agl_m / k_m_per_ft;
  const double elev_ft = elev_m / k_m_per_ft;
  if (a.agl_ft && (agl_ft < a.agl_ft->low || agl_ft > a.agl_ft->high))
    return false;
  if (a.elev_ft && (elev_ft < a.elev_ft->low || elev_ft > a.elev_ft->high))
    return false;
  return true;
}

// ---- checkpoints -----------------------------------------------------------------------

runner_checkpoint mission_runner_cai::checkpoint_cai() const
{
  runner_checkpoint c;
  const double      t0 = m_start_time;
  c.state                  = m_state;
  c.elapsed_sec            = elapsed_sec_cai();
  c.active_leg             = m_active_leg;
  c.plane_at_start         = m_plane_at_start;
  c.plane_heading_at_start = m_plane_heading_at_start;
  c.legs                   = m_legs;
  for (auto& ls : c.legs)
  {
    ls.start_time -= t0;
    ls.end_time -= t0;
    for (auto& ts : ls.tasks)
    {
      if (ts.hold_start)
        *ts.hold_start -= t0;
      if (ts.land_start)
        *ts.land_start -= t0;
      ts.done_at -= t0;
    }
  }
  c.triggers  = m_triggers;
  c.variables = m_variables;
  if (m_message)
    c.messages.push_back(m_message->id);
  c.messages.insert(c.messages.end(), m_message_queue.begin(), m_message_queue.end());
  for (const auto& [name, s] : m_scores)
    c.scores[name] = { s.sum, s.best, static_cast<double>(s.count) };
  c.events          = m_events;
  c.legs_ended_here = m_legs_ended_here;   // build 92
  return c;
}

void mission_runner_cai::restore_cai(const runner_checkpoint& c)
{
  const double now = now_cai();
  m_start_time     = now - c.elapsed_sec;
  m_state          = c.state;
  m_active_leg     = c.active_leg;
  m_plane_at_start = c.plane_at_start;
  m_plane_heading_at_start = c.plane_heading_at_start;
  m_variables      = c.variables;
  m_events         = c.events;
  m_end_time       = is_finished_cai() ? now : 0.0;
  m_legs_ended_here = c.legs_ended_here;   // build 92
  m_choosing_finish = false;
  m_park_since.reset();

  // step 1: legs (only the ones this mission still has, by id), with absolute times again
  for (auto& ls : m_legs)
    for (const auto& saved : c.legs)
      if (saved.id == ls.id)
      {
        const auto tasks = ls.tasks;
        ls               = saved;
        ls.start_time += m_start_time;
        ls.end_time += m_start_time;
        ls.tasks = tasks;
        for (auto& ts : ls.tasks)
          for (const auto& st : saved.tasks)
            if (st.id == ts.id)
            {
              ts = st;
              if (ts.hold_start)
                *ts.hold_start += m_start_time;
              if (ts.land_start)
                *ts.land_start += m_start_time;
              ts.done_at += m_start_time;
            }
      }
  for (auto& ts : m_triggers)
    for (const auto& saved : c.triggers)
      if (saved.id == ts.id)
        ts = saved;

  // step 2: messages and scores
  m_message.reset();
  m_message_queue.assign(c.messages.begin(), c.messages.end());
  m_scores.clear();
  for (const auto& [name, v] : c.scores)
    m_scores[name] = score_sum{ v[0], v[1], static_cast<int>(v[2]) };

  event_cai("checkpoint loaded");
  // build 85: saved between two generated legs: wait for the next one
  m_waiting_for_leg = m_state == run_state::running && m_active_leg.empty();
  // build 88: saved during a countdown with the next leg already there: it starts now
  m_countdown_until = 0.0;
  m_countdown_next.clear();
  if (m_waiting_for_leg)
    for (const auto& ls : m_legs)
      if (ls.state == leg_state::waiting && std::none_of(m_legs.begin(), m_legs.end(), [](const leg_status& other) { return other.state == leg_state::active; }))
      {
        // the first leg not started after the last one done
        bool after_done = false;
        for (const auto& other : m_legs)
        {
          if (&other == &ls)
            break;
          after_done = other.state == leg_state::success;
        }
        if (after_done)
        {
          m_waiting_for_leg = false;
          start_leg_cai(ls.id);
          break;
        }
      }
  // build 92: saved after the last leg, while choosing the finish (parking at the ramp)
  if (m_waiting_for_leg && m_active_leg.empty() && !m_legs.empty() && m_legs.back().state == leg_state::success && finish_park_cai() != nullptr)
  {
    m_waiting_for_leg = false;
    m_choosing_finish = true;
  }
  if (!m_active_leg.empty() && on_leg_change)
    on_leg_change(m_active_leg, true);
}

// ---- legs added in flight (build 85) ---------------------------------------------------

void mission_runner_cai::end_early_cai()
{
  if (m_state != run_state::running)
    return;
  m_more_legs_coming = false;
  m_waiting_for_leg  = false;
  m_countdown_until  = 0.0;   // build 88
  m_countdown_next.clear();
  finish_cai(run_state::ended_early, "the pilot ended it early");   // the active leg: skipped
}

void mission_runner_cai::set_more_legs_coming_cai(bool coming)
{
  m_more_legs_coming = coming;
  // build 92: a checkpoint loaded while choosing the finish, and more legs are coming after all
  if (coming && m_choosing_finish)
  {
    m_choosing_finish = false;
    m_park_since.reset();
    m_waiting_for_leg = true;
  }
  // nothing more will come while the runner waits: the mission ends as a normal last leg would
  // (build 88: after the countdown, when one runs)
  if (!coming && m_waiting_for_leg && m_state == run_state::running && m_countdown_until <= 0.0)
  {
    m_waiting_for_leg = false;
    last_leg_done_cai();   // build 92
  }
}

bool mission_runner_cai::append_leg_cai(mm::leg new_leg, std::vector<mm::message> messages, std::vector<mm::trigger> triggers,
                                        std::vector<mm::object_file> objects)
{
  if (leg_def_cai(new_leg.id) != nullptr)
  {
    event_cai("append_leg: the leg '" + new_leg.id + "' is already there");
    return false;
  }
  for (auto& file : objects)
    if (std::none_of(m_mission.objects.begin(), m_mission.objects.end(), [&](const mm::object_file& known) { return known.id == file.id; }))
      m_mission.objects.push_back(std::move(file));
  for (auto& message : messages)
    m_mission.messages.push_back(std::move(message));
  for (auto& trigger : triggers)
  {
    m_triggers.push_back(trigger_status{ trigger.id, false, 0 });
    m_mission.triggers.push_back(std::move(trigger));
  }
  leg_status ls;
  ls.id       = new_leg.id;
  ls.revealed = !new_leg.hidden.value_or(false);
  for (const auto& t : new_leg.tasks)
    ls.tasks.push_back(task_status{ t.id, task_state::waiting, std::nullopt, std::nullopt, 0.0 });
  m_legs.push_back(ls);
  const std::string leg_id = new_leg.id;
  m_mission.flight_plan.legs.push_back(std::move(new_leg));
  event_cai("leg " + leg_id + " added");
  if (m_waiting_for_leg && m_state == run_state::running)
  {
    m_waiting_for_leg = false;
    if (m_countdown_until > 0.0)
      m_countdown_next = leg_id;   // build 88: starts when the countdown ends
    else
      start_leg_cai(leg_id);
  }
  return true;
}

// ---- the countdown before the next leg (build 88) --------------------------------------

std::optional<mission_runner_cai::countdown_info> mission_runner_cai::countdown_cai() const
{
  if (m_countdown_until <= 0.0 || m_state != run_state::running)
    return std::nullopt;
  return countdown_info{ m_countdown_text, std::max(0.0, m_countdown_until - now_cai()), m_countdown_total };
}

void mission_runner_cai::skip_countdown_cai()
{
  if (m_countdown_until <= 0.0)
    return;
  event_cai("countdown skipped");
  m_countdown_until = now_cai();
  update_countdown_cai();
}

void mission_runner_cai::update_countdown_cai()
{
  if (m_countdown_until <= 0.0 || now_cai() < m_countdown_until)
    return;
  m_countdown_until = 0.0;
  const std::string next = std::exchange(m_countdown_next, std::string{});
  if (!next.empty())
    start_leg_cai(next);
  else if (!m_more_legs_coming)
    last_leg_done_cai();   // build 92
  // else: still waiting for the next leg (m_waiting_for_leg)
}

// ---- scoring ---------------------------------------------------------------------------

void mission_runner_cai::update_scoring_cai()
{
  if (!m_mission.scoring)
    return;
  const auto p   = m_sim.plane_cai();
  const double t = now_cai();
  if (p.on_ground || (m_last_sample >= 0.0 && t - m_last_sample < k_score_every_sec))
    return;
  m_last_sample = t;

  auto lmbda_rule = [&](const char* name, const std::optional<mm::score_rule>& rule, double v) {
    if (!rule)
      return;
    double weight = 0.0;
    double best   = 0.0;
    for (const auto* band : { &rule->best, &rule->good, &rule->average })
    {
      if (!*band)
        continue;
      best = std::max(best, (*band)->weight);
      if (weight == 0.0 && v >= (*band)->low && v <= (*band)->high)
        weight = (*band)->weight;
    }
    auto& s = m_scores[name];
    s.sum += weight;
    s.best = best;
    ++s.count;
  };
  const auto& sc = *m_mission.scoring;
  lmbda_rule("pitch", sc.pitch_deg, p.pitch_deg);
  lmbda_rule("roll", sc.roll_deg, p.roll_deg);
  lmbda_rule("g_force", sc.g_force, p.g_force);
  // center_line_m needs the runway: measured in a later version
}

score_result mission_runner_cai::score_cai() const
{
  score_result out;
  out.used = m_mission.scoring.has_value();
  double total = 0.0;
  int    rules = 0;
  for (const auto& [name, s] : m_scores)
  {
    if (s.count == 0 || s.best <= 0.0)
      continue;
    total += s.sum / s.count / s.best;
    out.samples = std::max(out.samples, s.count);
    ++rules;
  }
  out.percent = rules == 0 ? 0.0 : 100.0 * total / rules;
  return out;
}

} // namespace mx::engine
