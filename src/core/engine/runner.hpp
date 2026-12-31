#pragma once
// =====================================================================================
// core/engine/runner.hpp
// Developer: Snagar.Dev
//
// Role:
//   Flies a mission: legs, tasks, success rules, triggers, actions, messages, variables
//   and scoring (CODING_STANDARD "Engine", "Tasks", "Defaults and leg flow").
//   It only reads the sim through sim_interface_cai, so it runs the same in X-Plane,
//   in the test app (fake sim) and in the tests.
//
// Main types:
//   run_state, leg_state, task_state - where things are.
//   leg_status / task_status / trigger_status - the live state (also what a checkpoint
//                                               saves, step 13).
//   shown_message - the message on screen now.
//   engine_event  - one line of what happened ("task reach_site done").
//   mission_runner_cai - the engine.
//
// Flow:
//   start_cai(): variables, plane snapshot, first leg starts (on_start actions)
//   update_cai() each frame (or a few times a second):
//     step 1: messages: the current one ends -> its on_end actions -> the next one
//     step 2: triggers: entering an area fires the actions (once, or each time with repeat)
//     step 3: the active leg: tasks (depends_on, hold timers), time limit, success rule
//             leg succeeds -> on_success -> (no start_leg / end_mission) next leg in the
//             list -> after the last leg: mission success
//             leg fails    -> on_fail    -> (no start_leg / end_mission) mission fails
//     step 4: scoring samples (in the air, twice a second)
//   end_mission in any action list ends the mission at once; messages already queued
//   still play.
//
// Timers use sim_interface_cai::sim_time_sec_cai(), so pausing the sim pauses them.
// =====================================================================================

#include <array>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "core/engine/geo.hpp"
#include "core/mission/types.hpp"
#include "core/sim/sim_interface.hpp"

namespace mx::engine
{

// 102 fix2: the mission's flight_plan.legs_shown is "one_by_one": its legs are shown one at a time
bool mission_shows_legs_one_by_one_cai(const mx::mission::mission& m);

enum class run_state { not_started, running, success, fail, stopped, ended_early };   // build 86: ended_early (the pilot's "End now")
enum class leg_state { waiting, active, success, fail, skipped };

// build 92: how the mission finished (kept for the stats: in the events, the log and the result)
enum class finish_how
{
  not_yet,
  last_leg,       // the last leg done (no ramp to park at)
  planned_ramp,   // parked at the last leg's ramp
  opensam_ramp,   // parked at an OpenSAM gate (placeholder: the opensam_parked hook)
  end_now,        // "End now" after the last leg: a success
  ended_here,     // "End this leg here" on the last leg: a success
  ended_early,    // "End now" before the end
  by_action,      // an end_mission action
  failed,
  stopped,
  diverted,       // 108: landed at the flight plan's alternate (a success)
};
const char* finish_how_text_cai(finish_how how);

// build 92: parking at the last leg's ramp
inline constexpr double k_park_radius_m      = 15.0;
inline constexpr double k_park_max_speed_mps = 0.514444;   // 1 kt
inline constexpr double k_park_hold_sec      = 5.0;
enum class task_state { waiting, active, holding, done };

struct task_status
{
  std::string           id;
  task_state            state{ task_state::waiting };
  std::optional<double> hold_start;     // location: inside since; land_hover: hover since
  std::optional<double> land_start;     // land_hover: on the ground inside since
  double                done_at{ 0.0 };
};

struct leg_status
{
  std::string              id;
  leg_state                state{ leg_state::waiting };
  bool                     revealed{ true };
  double                   start_time{ 0.0 };
  double                   end_time{ 0.0 };
  geo_point                plane_at_start;          // for {plane:true} positions
  double                   plane_heading_at_start{ 0.0 };
  std::vector<task_status> tasks;
};

struct trigger_status
{
  std::string id;
  bool        inside{ false };
  int         fire_count{ 0 };
};

struct shown_message
{
  std::string                id;
  std::string                text;
  std::string                label;
  std::string                label_color;
  std::optional<std::string> sound;      // relative to sound/
  bool                       text_only{ false };   // build 97: never read aloud
  bool                       generic{ false };     // build 97: the engine's own (a leg done)
  double                     start_time{ 0.0 };
  double                     duration_sec{ 0.0 };
};

struct engine_event
{
  double      time_sec{ 0.0 };   // since the mission started
  std::string text;
};

// runner_checkpoint
// Role: everything the engine needs to go on later (step 13). Times are seconds since the
//       mission started, so a restore works with any sim clock.
struct runner_checkpoint
{
  run_state                                 state{ run_state::running };
  double                                    elapsed_sec{ 0.0 };
  std::string                               active_leg;
  geo_point                                 plane_at_start;
  double                                    plane_heading_at_start{ 0.0 };
  std::vector<leg_status>                   legs;       // times since the mission start
  std::vector<trigger_status>               triggers;
  std::map<std::string, mx::mission::value> variables;
  std::vector<std::string>                  messages;   // the current one first, then the queue
  std::map<std::string, std::array<double, 3>> scores;  // name -> sum, best, count
  std::vector<engine_event>                 events;
  int                                       legs_ended_here{ 0 };   // build 92
};

struct score_result
{
  bool   used{ false };
  double percent{ 0.0 };
  int    samples{ 0 };
};

// mission_runner_cai
// Role: flies one mission (see the file comment).
class mission_runner_cai
{
public:
  // "mission_folder": where text/ and sound/ are (may be empty for an unsaved mission).
  mission_runner_cai(mx::mission::mission m, const mx::sim::sim_interface_cai& sim, std::filesystem::path mission_folder = {});

  void start_cai();
  void update_cai();
  void stop_cai();

  run_state                          state_cai() const { return m_state; }
  bool                               is_finished_cai() const { return m_state != run_state::not_started && m_state != run_state::running; }
  const mx::mission::mission&        mission_cai() const { return m_mission; }
  const std::vector<leg_status>&     legs_cai() const { return m_legs; }
  const std::vector<trigger_status>& triggers_cai() const { return m_triggers; }
  const leg_status*                  active_leg_cai() const;
  const std::optional<shown_message>& message_cai() const { return m_message; }
  std::size_t                        queued_messages_cai() const { return m_message_queue.size(); }
  const std::vector<engine_event>&   events_cai() const { return m_events; }
  const std::map<std::string, mx::mission::value>& variables_cai() const { return m_variables; }

  // Seconds since start; time left in the active leg (when it has a limit).
  double                elapsed_sec_cai() const;
  std::optional<double> leg_time_left_sec_cai() const;

  // Scoring so far (the final value once the mission ended).
  score_result score_cai() const;

  // Where a position is now (nullopt when it cannot be found, e.g. a missing id).
  // "leg_id": the leg the position belongs to ("" = mission level).
  std::optional<geo_point> resolve_cai(const mx::mission::center_ref& c, const std::string& leg_id) const;

  // The plane's heading when the mission started (for "heading_from": "plane_heading").
  double plane_heading_at_start_cai() const { return m_plane_heading_at_start; }

  // The sim this runner reads (the scene uses it for the plane's distance, FIXES E1).
  const mx::sim::sim_interface_cai& sim_cai() const { return m_sim; }

  // Designer preview (2D map cues, step 15): before start_cai(), {plane:true} positions use
  // this position and heading (normally the plane now). Ignored once the mission runs.
  void set_preview_plane_cai(geo_point at, double heading_deg)
  {
    if (m_state != run_state::not_started)
      return;
    m_plane_at_start         = at;
    m_plane_heading_at_start = heading_deg;
  }

  // A leg's target point: the position of its target task (nullopt when it has none).
  std::optional<geo_point> leg_target_cai(const std::string& leg_id) const;
  // build 95: what the pilot is shown as the leg's target: the search marker of a leg whose exact
  // spot is not known ("unknown_location"), else the target
  std::optional<geo_point> shown_target_cai(const std::string& leg_id) const;
  // build 98: the leg's exact spot is not known ("unknown_location")
  bool leg_is_unknown_cai(const std::string& leg_id) const;
  // build 99: the deck's "i" card: the mission's description (its briefer text) and a leg's
  // description ("" when none; a text file is read here, so call it when the card opens)
  std::string mission_description_cai() const;
  std::string leg_description_cai(const std::string& leg_id) const;
  // build 98: an "unknown location" leg: once the plane is within "within_m" of the search marker
  // (the target markers' distance), one message: start looking (as v3). Once per leg.
  void update_search_hint_cai(double within_m);

  // A checkpoint of the running mission (times relative to the start).
  runner_checkpoint checkpoint_cai() const;

  // Goes on from a checkpoint (instead of start_cai()). The active leg's hooks run, so the
  // 3D objects come back; its tasks keep their state.
  void restore_cai(const runner_checkpoint& c);

  // The sound player can set the real length of a message (step 11).
  void set_message_duration_cai(double seconds);

  // Ends the current message now (the pilot pressed "Next").
  void skip_message_cai();

  // build 85: a generated mission gets its legs while it is flown. While "more legs are
  // coming", the last leg's success does not end the mission: the runner waits (no active
  // leg) until append_leg_cai() adds the next one, which then starts at once.
  void set_more_legs_coming_cai(bool coming);
  // build 86: the pilot's "End now" before the end: the mission ends as "ended early"
  void end_early_cai();
  // build 87: something the host did, written to the flight's events (and the log): a move of
  // the plane by the pilot
  void note_event_cai(std::string text) { event_cai(std::move(text)); }
  // build 92: the ways to finish. The last leg done with a ramp to park at (its target's
  // "park"): the mission waits ("choosing the finish") until the plane parks there (within
  // k_park_radius_m, slower than 1 kt, for k_park_hold_sec), parks at an OpenSAM gate, or the
  // pilot presses "End now" (end_now_cai: a success then; before the end: "ended early").
  [[nodiscard]] bool                          choosing_finish_cai() const { return m_choosing_finish; }
  [[nodiscard]] const mx::mission::park_spot* finish_park_cai() const;
  struct park_progress
  {
    std::string name;            // "A3" ("" = no name)
    double      distance_m{ 0.0 };
    double      held_sec{ 0.0 }; // stopped inside so far
  };
  [[nodiscard]] std::optional<park_progress> park_progress_cai() const;
  void                                       end_now_cai();
  // build 92: "End this leg here" (the host checks the plane is on the ground at an airport and
  // that the mission allows it): the active leg is done now; the last one ends the mission
  // (a success, "ended here"). False when no leg is active.
  bool                                       end_leg_here_cai(const std::string& where);
  [[nodiscard]] finish_how                   how_finished_cai() const { return m_how; }
  [[nodiscard]] int                          legs_ended_here_cai() const { return m_legs_ended_here; }
  // placeholder (build 92): true while the plane is parked at an OpenSAM gate (its datarefs
  // are not wired yet: the plugin leaves it empty)
  std::function<bool()>                      opensam_parked;
  [[nodiscard]] bool more_legs_coming_cai() const { return m_more_legs_coming; }
  [[nodiscard]] bool waiting_for_leg_cai() const { return m_waiting_for_leg; }
  // Adds a leg (and its messages, triggers and object files; object files already there are
  // kept). False when the id is already used.
  bool append_leg_cai(mx::mission::leg new_leg, std::vector<mx::mission::message> messages, std::vector<mx::mission::trigger> triggers,
                      std::vector<mx::mission::object_file> objects);

  // build 88: a countdown between a leg that is done and the next one ("Loading the patient",
  // 40 s): the host's leg_countdown tells how long after each leg (0 = none). The next leg
  // starts when it ends, or at once with skip_countdown_cai() (the deck's Next). A leg added
  // while it runs waits for it. Not kept in a checkpoint (the next leg starts after a load).
  struct countdown_info
  {
    std::string text;
    double      left_sec{ 0.0 };
    double      total_sec{ 0.0 };
  };
  struct countdown_ask
  {
    double      seconds{ 0.0 };
    std::string text;
  };
  std::function<countdown_ask(const std::string& done_leg_id)> leg_countdown;
  [[nodiscard]] std::optional<countdown_info> countdown_cai() const;
  void                                        skip_countdown_cai();

  // build 102: every timer that runs now, the soonest first (the toolbar and the nav bar show
  // the first): a task holding ("stay landed"), parked at the finish ramp, the wait after a leg,
  // the time left on a timed leg.
  enum class timer_kind
  {
    hold,        // a task (or the finish ramp) is being held
    wait,        // the wait after a leg (countdown_cai)
    time_left    // a timed leg
  };
  struct running_timer
  {
    timer_kind  kind{ timer_kind::hold };
    double      left_sec{ 0.0 };
    std::string text;   // "Landed: stay", "Loading the patient", "Time left on this leg"
  };
  [[nodiscard]] std::vector<running_timer> running_timers_cai() const;

  // Hooks (optional): a leg started or ended; a message started; anything happened.
  std::function<void(const std::string& leg, bool started)> on_leg_change;
  std::function<void(const shown_message&)>                 on_message;
  std::function<void(const engine_event&)>                  on_event;

private:
  struct action_flags
  {
    bool started_leg{ false };
    bool ended_mission{ false };
  };

  double now_cai() const { return m_sim.sim_time_sec_cai(); }
  void   event_cai(std::string text);
  void   finish_cai(run_state result, const std::string& why, finish_how how = finish_how::not_yet);
  void   last_leg_done_cai();   // build 92: finish now, or choose the finish (a ramp to park at)
  void   update_finish_cai();   // build 92: parking at the ramp
  void   update_alternate_cai();   // 108: landed at the alternate: "diverted"
  // 108: the plane inside the last leg's target area (its airport's boundary, its landing ring):
  // "End now" / "End this leg here" end the mission as a success only there
  [[nodiscard]] bool inside_finish_area_cai() const;

  void         start_leg_cai(const std::string& leg_id);
  void         end_leg_cai(leg_status& ls, bool success);
  action_flags run_actions_cai(const mx::mission::action_list& actions);

  void update_messages_cai();
  // build 97: the engine's own messages ("Leg 1 of 2 done: ...") by id
  std::map<std::string, std::string> m_generic_messages;
  std::string                        m_search_hint_leg;   // build 98: the leg whose "start looking" was sent
  int                                m_generic_count{ 0 };
  void                               queue_generic_message_cai(std::string text);
  std::string                        leg_done_text_cai(const std::string& leg_id) const;
  void update_triggers_cai();
  void update_leg_cai();
  void update_scoring_cai();

  bool task_condition_cai(const mx::mission::task& t, task_status& ts, const leg_status& ls);
  bool success_cai(const mx::mission::leg& l, const leg_status& ls) const;
  bool inside_area_cai(const mx::mission::area& a, std::optional<mx::mission::subject_type> subject, const std::string& leg_id) const;

  std::optional<geo_point> resolve_depth_cai(const mx::mission::center_ref& c, const std::string& leg_id, int depth) const;
  std::optional<geo_point> area_center_cai(const mx::mission::area& a, const std::string& leg_id, int depth) const;
  std::optional<geo_point> leg_target_depth_cai(const std::string& leg_id, int depth) const;
  std::optional<geo_point> task_position_cai(const mx::mission::task& t, const std::string& leg_id, int depth) const;
  std::string              text_of_cai(const mx::mission::text_block& tb) const;

  const mx::mission::leg* leg_def_cai(const std::string& id) const;
  leg_status*             leg_status_cai(const std::string& id);
  const leg_status*       leg_status_cai(const std::string& id) const;

  mx::mission::mission              m_mission;
  const mx::sim::sim_interface_cai& m_sim;
  bool m_more_legs_coming{ false };   // build 85
  bool                  m_choosing_finish{ false };   // build 92
  std::optional<double> m_alternate_since;              // 108: on the ground, stopped, at the alternate since
  std::optional<double> m_park_since;
  finish_how            m_how{ finish_how::not_yet };
  int                   m_legs_ended_here{ 0 };
  bool m_waiting_for_leg{ false };    // build 85: the last leg is done, the next is not here yet
  // build 88: the countdown before the next leg (m_countdown_until 0 = none); the leg to start
  // after it ("" = not here yet: the runner also waits for it)
  double      m_countdown_until{ 0.0 };
  double      m_countdown_total{ 0.0 };
  std::string m_countdown_text;
  std::string m_countdown_next;
  void        update_countdown_cai();
  std::filesystem::path             m_folder;

  run_state                                  m_state{ run_state::not_started };
  double                                     m_start_time{ 0.0 };
  double                                     m_end_time{ 0.0 };
  geo_point                                  m_plane_at_start;
  double                                     m_plane_heading_at_start{ 0.0 };
  std::string                                m_active_leg;
  std::vector<leg_status>                    m_legs;
  std::vector<trigger_status>                m_triggers;
  std::map<std::string, mx::mission::value>  m_variables;
  std::deque<std::string>                    m_message_queue;
  std::optional<shown_message>               m_message;
  std::vector<engine_event>                  m_events;
  int                                        m_action_depth{ 0 };   // guards against endless action loops

  // scoring: per rule, the sum of weights, the best weight, and the samples
  struct score_sum
  {
    double sum{ 0.0 };
    double best{ 0.0 };
    int    count{ 0 };
  };
  std::map<std::string, score_sum> m_scores;
  double                           m_last_sample{ -1.0 };
};

// Text names for the UI and the log.
const char* run_state_name_cai(run_state s);
const char* leg_state_name_cai(leg_state s);
const char* task_state_name_cai(task_state s);

} // namespace mx::engine
