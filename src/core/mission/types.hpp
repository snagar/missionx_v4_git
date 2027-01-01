#pragma once
// =====================================================================================
// core/mission/types.hpp
// Developer: Snagar.Dev
//
// Role:
//   The mission model: plain structs and enums that hold one mission file in memory.
//   No JSON, no XPLM and no logic live here. The loader (core/mission/io) fills these
//   structs from the file, the saver writes them back, the engine and the Designer
//   read and change them.
//
// Rules used in this file:
//   - The model mirrors the file: a key that is optional in the schema is std::optional
//     here. Defaults are NOT stored; the engine applies them when it runs.
//   - std::variant only holds our own struct types, and its alias ends with "_var".
//   - A variant lives inside a wrapper struct that holds the common fields and comments.
//   - "min"/"max" are banned names (Windows macros). JSON "min"/"max" map to low/high.
//   - Every object struct has a "comments" list, so "//" keys survive a Designer save.
//
// Flow:
//   file -> io::load() -> mission -> engine / Designer -> io::save() -> file
// =====================================================================================

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace mx::mission
{

// The mission file format this code reads and writes (YYYYMMDD).
inline constexpr std::uint32_t k_format_version = 20261209;

// An ICAO code in upper case (FIXES D61): a-z become A-Z; other characters stay as they are.
inline std::string icao_upper_cai(std::string s)
{
  for (auto& c : s)
    if (c >= 'a' && c <= 'z')
      c = static_cast<char>(c - 'a' + 'A');
  return s;
}

// The same for an optional ICAO.
inline std::optional<std::string> icao_upper_cai(std::optional<std::string> s)
{
  if (s)
    *s = icao_upper_cai(std::move(*s));
  return s;
}


// -------------------------------------------------------------------------------------
// Comments
// -------------------------------------------------------------------------------------

// comment
// Role: one "//" key from the file. "before_key" is the normal key it appeared before,
//       so the saver can write it back in the same place. Empty = end of the object.
struct comment
{
  std::string key;        // "//", "//2", "//slope", ...
  std::string text;
  std::string before_key;
};

using comment_list = std::vector<comment>;


// -------------------------------------------------------------------------------------
// Basic values
// -------------------------------------------------------------------------------------

// value
// Role: a mission variable value: bool, integer, number or text.
//       Built only through the make_* functions, so "hello" can never become true.
// Functions:
//   make_bool()   - a bool value.
//   make_int()    - an integer value.
//   make_number() - a floating point value.
//   make_text()   - a text value.
struct value
{
  enum class kind { boolean, integer, number, text };

  kind         type{ kind::boolean };
  bool         b{ false };
  std::int64_t i{ 0 };
  double       d{ 0.0 };
  std::string  s;

  // Creates a bool value.
  static value make_bool(bool v)
  {
    value out;
    out.type = kind::boolean;
    out.b    = v;
    return out;
  }

  // Creates an integer value.
  static value make_int(std::int64_t v)
  {
    value out;
    out.type = kind::integer;
    out.i    = v;
    return out;
  }

  // Creates a floating point value.
  static value make_number(double v)
  {
    value out;
    out.type = kind::number;
    out.d    = v;
    return out;
  }

  // Creates a text value.
  static value make_text(std::string v)
  {
    value out;
    out.type = kind::text;
    out.s    = std::move(v);
    return out;
  }
};

// value_range
// Role: a low/high pair. Written as {"min": .., "max": ..} in the file.
struct value_range
{
  double       low{ 0.0 };
  double       high{ 0.0 };
  comment_list comments;
};

// text_block
// Role: text written as one string, as an array of lines, or as a file in text/.
//       "form" remembers how it was written, so it is saved the same way.
struct text_block
{
  enum class form { single, lines, file };

  form                     how{ form::single };
  std::vector<std::string> lines;  // single: one entry. lines: one entry per line.
  std::string              file;   // only for form::file, relative to text/
  comment_list             comments;
};


// -------------------------------------------------------------------------------------
// Positions and areas
// -------------------------------------------------------------------------------------

// point
// Role: a world position.
struct point
{
  double                lat{ 0.0 };
  double                lon{ 0.0 };
  std::optional<double> elev_ft;
  comment_list          comments;
};

// What a bearing or heading is measured from.
enum class bearing_ref { north, plane_heading };

// build 89: how long a leg's 3D object or marker stays: until the mission ends (the default;
// the automatic land / hover rings and marker rings: while their leg runs) or while its leg runs
enum class item_keep { mission, leg };

// position_offset
// Role: moves a position by a bearing and a distance. plus_wing_span adds wing spans
//       of the user's plane to the distance (1 = one wing span, 0.5 = half).
struct position_offset
{
  std::optional<double>      bearing_deg;
  std::optional<bearing_ref> bearing_from;    // left out = north
  std::optional<double>      distance_m;
  std::optional<double>      plus_wing_span;
  comment_list               comments;
};

// task_ref
// Role: names one task: the leg it is in, and its id inside that leg.
struct task_ref
{
  std::string leg;
  std::string task;
};

// center_ref
// Role: a position taken from somewhere: a fixed point, a leg's target, the center
//       of a task's area, the center of a trigger's area, or the plane (only in "at"
//       of instances and markers). At most one source is set. "offset" can move any
//       of them.
//       Nothing set = the target of the leg that owns the item ("target" in the file,
//       or the key left out for an area center).
//       A plane position is calculated once, when the item is created (mission start
//       or leg start), then fixed and kept in the save file.
struct center_ref
{
  std::optional<point>           at;
  std::optional<std::string>     leg_target;
  std::optional<task_ref>        task;
  std::optional<std::string>     trigger;
  bool                           plane{ false };
  std::optional<position_offset> offset;
  comment_list                   comments;

  // True when nothing is set: the position is the owning leg's target.
  bool is_own_target() const
  {
    return !at && !leg_target && !task && !trigger && !plane && !offset;
  }
};

// area_circle
// Role: a circle. The file holds exactly one of radius_m / radius_nm.
struct area_circle
{
  std::optional<center_ref> center;
  std::optional<double>     radius_m;
  std::optional<double>     radius_nm;
};

// area_polygon
// Role: a closed polygon (at least 3 points).
struct area_polygon
{
  std::vector<point> points;
};

using area_shape_var = std::variant<area_circle, area_polygon>;

// area
// Role: where a location check happens: a shape plus optional height bands.
struct area
{
  area_shape_var             shape;
  std::optional<value_range> agl_ft;   // height above ground band
  std::optional<value_range> elev_ft;  // height above sea level band
  comment_list               comments;
};


// -------------------------------------------------------------------------------------
// Leg target, markers, 3D objects and instances
// -------------------------------------------------------------------------------------

// target_info
// Role: where a leg goes. Fixed in this format; resolved at runtime in a later format.
// target_info
// Role: where a leg goes: the position of one of its tasks (FIXES D30). "task" empty = a
//       leg without a place (for example, tasks from a script outcome): no GPS waypoint,
//       and nothing may use its "own target".
// park_spot
// Role: build 92: the ramp a leg parks at (Generate writes it for a leg at an airport). The last
//       leg's park spot gives the mission its ways to finish: park there (within 15 m, slower
//       than 1 kt, for 5 s), or "End now" (a success). Not in the Designer yet.
struct park_spot
{
  double                     lat{ 0.0 };
  double                     lon{ 0.0 };
  std::optional<double>      heading_deg;
  std::optional<std::string> name;    // "A3"
  comment_list               comments;
};

struct target_info
{
  std::string                task;    // the target task's id ("" = none)
  std::optional<std::string> name;    // shown to the pilot
  std::optional<std::string> icao;    // an airport target: shown, and used for the GPS
  std::optional<park_spot>   park;    // build 92: the ramp to park at ("park": { lat, lon, heading_deg, name })
  // 102 fix12: closer than this, the distance, bearing and arrow stop helping (find the scene by
  // eye); none: they help to the end
  std::optional<double>      no_help_within_nm;
  comment_list               comments;

  bool has_task() const { return !task.empty(); }
};

// marker_single
// Role: one marker. "at" empty (is_own_target) = the leg target, written as "target".
struct marker_single
{
  std::string           object;
  center_ref            at;
  std::optional<double> above_ground_ft;
};

// marker_ring
// Role: "count" markers placed on a circle. "center" empty = the leg target.
struct marker_ring
{
  std::string               object;
  std::optional<center_ref> center;
  double                    radius_m{ 0.0 };
  int                       count{ 0 };       // 4..72, checked by the schema
  std::optional<double>     above_ground_ft;
};

using marker_kind_var = std::variant<marker_single, marker_ring>;

// marker
// Role: a visual hint. The user can hide all markers with one button.
struct marker
{
  marker_kind_var          kind;
  std::optional<item_keep> keep;   // build 89: left out = a single marker stays, a ring goes with its leg
  comment_list             comments;
};

// object_file
// Role: one 3D object file. Lookup: X-Plane library (virtual) first, then physical paths.
//       Nothing is placed in the world from here; instances do that.
struct object_file
{
  std::string           id;
  std::string           file;
  std::optional<double> show_distance_m;   // its instances and markers show within this (FIXES E1)
  comment_list comments;
};

// instance
// Role: a 3D object placed in the world. Many instances can use one object_file.
//       "at" empty (is_own_target) = the leg target, written as "target"; only valid
//       inside a leg.
struct instance
{
  std::string           id;
  std::string           object;
  center_ref            at;
  std::optional<double>      heading_deg;
  std::optional<bearing_ref> heading_from;   // left out = north
  std::optional<double>      pitch_deg;
  std::optional<double>      roll_deg;
  std::optional<double>      above_ground_ft;
  std::optional<double>      show_distance_m;   // shown within this; left out = the object's (FIXES E1)
  std::optional<item_keep>   keep;              // build 89: a leg's object: left out = until the mission ends
  comment_list               comments;
};


// -------------------------------------------------------------------------------------
// Tasks and success
// -------------------------------------------------------------------------------------

// Whose position a location check uses.
enum class subject_type { plane, camera };

// task_location
// Role: succeeds when the subject is inside the area (and on the ground, if asked)
//       for hold_sec seconds.
struct task_location
{
  std::optional<subject_type> subject;   // left out = plane
  area                        where;
  std::optional<bool>         on_ground;
  std::optional<double>       hold_sec;
};

// hover_rule
// Role: the small (hover) area of a land_hover task.
struct hover_rule
{
  std::optional<bool>        allowed;    // 102 fix7: false = landing only (default true)
  std::optional<double>      radius_m;   // default 40, applied by the engine
  std::optional<value_range> agl_ft;
  std::optional<double>      hold_sec;
  comment_list               comments;
};

// land_rule
// Role: the big (landing) area of a land_hover task.
struct land_rule
{
  std::optional<double> radius_m;        // default 500, applied by the engine
  std::optional<double> hold_sec;
  comment_list          comments;
};

// task_land_hover
// Role: succeeds on a hover inside the small area OR a landing inside the big one.
struct task_land_hover
{
  center_ref                at;          // where to land or hover (its own position, never "own target")
  std::optional<hover_rule> hover;
  std::optional<land_rule>  land;
  std::optional<bool>       rings;   // build 47: the ring markers around the areas (default true; false = opt out)
};

// 102 fix7: a hover can finish the task (no "hover" rule: yes, the default 40 m)
inline bool hover_allowed_cai(const task_land_hover& lh)
{
  return !lh.hover || lh.hover->allowed.value_or(true);
}

using task_kind_var = std::variant<task_location, task_land_hover>;

// task
// Role: one thing that must (or may) happen in a leg.
//       A task is not checked until all tasks in depends_on are done.
struct task
{
  std::string              id;
  std::optional<bool>      mandatory;
  std::vector<std::string> depends_on;
  task_kind_var            kind;
  comment_list             comments;
};

// success_expr
// Role: a leg success rule. Either one task id, or a group of child rules.
//       Left out in the file = all mandatory tasks (applied by the engine).
struct success_expr
{
  enum class op_type { task, all_of, any_of, not_op };

  op_type                   op{ op_type::task };
  std::string               task_id;     // only for op_type::task
  std::vector<success_expr> children;    // all_of / any_of: 1..n, not_op: exactly 1
  comment_list              comments;
};


// -------------------------------------------------------------------------------------
// Actions
// -------------------------------------------------------------------------------------

// Plays a message.
struct action_play_message { std::string message; };

// Starts a leg.
struct action_start_leg    { std::string leg; };

// Makes a hidden leg visible (briefer and GPS).
struct action_reveal_leg   { std::string leg; };

// Sets a mission variable.
struct action_set_variable
{
  std::string name;
  value       val;
};

// Ends the mission.
struct action_end_mission
{
  enum class result_type { success, fail };
  result_type result{ result_type::success };
};

using action_kind_var = std::variant<action_play_message,
                                     action_start_leg,
                                     action_reveal_leg,
                                     action_set_variable,
                                     action_end_mission>;

// action
// Role: one step the engine runs when an event happens.
struct action
{
  action_kind_var kind;
  comment_list    comments;
};

using action_list = std::vector<action>;


// -------------------------------------------------------------------------------------
// Legs, triggers and messages
// -------------------------------------------------------------------------------------

// leg
// Role: one waypoint of the flight plan, with its tasks and what happens on start,
//       success and fail. A hidden leg is not shown and not in the GPS until revealed.
// unknown_location
// Role: build 95: the exact spot is not known (Medevac's "search for the scene"): the pilot is
//       shown a search marker at lat / lon (near, never at, the scene); the scene has no target
//       marker and no rings; the maps, the deck (and later the GPS) point at the search marker.
struct unknown_location
{
  double       lat{ 0.0 };   // the search marker
  double       lon{ 0.0 };
  comment_list comments;
};

// leg_wait
// Role: build 96: a pause after the leg before the next one starts ("Loading the patient"); the
//       runner counts it down and the deck shows it. Generate writes it; a designer may too.
struct leg_wait
{
  double       sec{ 0.0 };
  std::string  text;
  comment_list comments;
};

struct leg
{
  std::string                 id;
  std::optional<unknown_location> unknown;   // build 95: "unknown_location": { lat, lon }
  std::optional<leg_wait>         wait_after; // build 96: "wait_after": { sec, text }
  std::optional<std::string>  title;
  std::optional<text_block>   description;
  std::optional<bool>         hidden;
  target_info                 target;
  std::vector<marker>         markers;
  std::vector<instance>       instances;  // exist only while this leg is active
  std::optional<double>       time_limit_sec;
  std::vector<task>           tasks;
  std::optional<success_expr> success;
  action_list                 on_start;
  action_list                 on_success;
  action_list                 on_fail;
  comment_list                comments;
};

// trigger_condition
// Role: the location check of a standalone trigger.
struct trigger_condition
{
  std::optional<subject_type> subject;   // left out = plane
  area                        where;
  std::optional<bool>         on_ground;
  comment_list                comments;
};

// trigger
// Role: a rule that is not part of leg success (for example, a message near the target).
struct trigger
{
  std::string              id;
  trigger_condition        when;
  std::vector<std::string> active_in_legs;  // empty = all legs
  std::optional<bool>      repeat;
  action_list              actions;
  comment_list             comments;
};

// message
// Role: text (and optional sound) shown to the user. on_end runs when it ends,
//       which is how narrative chains are built.
struct message
{
  std::string                id;
  text_block                 text;
  std::optional<std::string> sound;        // relative to sound/
  std::optional<std::string> label;
  std::optional<std::string> label_color;
  std::optional<bool>        text_only;    // build 97: shown, never read aloud (default false)
  action_list                on_end;
  comment_list               comments;
};


// -------------------------------------------------------------------------------------
// Mission level
// -------------------------------------------------------------------------------------

// mission_info
// Role: the mission's name and descriptive data.
struct mission_info
{
  // start_time_info
  // Role: the sim date and time when the mission starts.
  struct start_time_info
  {
    int          day_of_year{ 1 };
    int          hour{ 0 };
    int          minute{ 0 };
    std::optional<bool> zulu;   // 111 fix3: true = the time is Zulu (a plan's departure); else local
    comment_list comments;
  };

  std::string                    id;
  std::string                    title;
  std::optional<std::string>     written_by;
  std::optional<std::string>     made_with;   // 102 fix10: the plugin build that last wrote the file ("v4.0.0 build 102 fix 10")
  std::optional<std::string>     plane_type;
  std::optional<std::string>     difficulty;
  std::optional<std::string>     estimate_time;
  std::optional<std::string>     image;        // relative to images/
  std::optional<std::string>     based_on;
  std::optional<start_time_info> start_time;
  // 114: the weather set when the mission starts (as v3): nothing = X-Plane's own
  struct weather_info
  {
    std::string                                      name;
    int                                              change_mode{ 3 };   // sim/weather/region/change_mode (3 = static)
    std::vector<std::pair<std::string, std::string>> values;             // dataref name, value text ("1.,2.,3.")
    comment_list                                     comments;
  };
  std::optional<weather_info>    weather;
  std::optional<std::string>     weather_notes;
  std::optional<std::string>     scenery_notes;
  comment_list                   comments;
};

// start_location
// Role: where the plane is placed when the mission starts.
struct start_location
{
  std::optional<std::string> icao;
  std::optional<std::string> name;
  double                     lat{ 0.0 };
  double                     lon{ 0.0 };
  std::optional<double>      elev_ft;
  std::optional<double>      heading_deg;
  std::optional<bool>        cold_and_dark;
  std::optional<double>      payload_kg;   // build 109: loaded when the mission starts (crew and cargo)
  std::optional<double>      fuel_kg;      // build 109: the fuel loaded when the mission starts
  comment_list               comments;
};

// briefer_info
// Role: the text shown before the mission starts.
struct briefer_info
{
  text_block   text;
  comment_list comments;
};

// variable
// Role: one mission variable and its starting value.
struct variable
{
  std::string id;
  value       val;
};

// score_band
// Role: one scoring band: the value range and its weight.
struct score_band
{
  double       low{ 0.0 };
  double       high{ 0.0 };
  double       weight{ 0.0 };
  comment_list comments;
};

// score_rule
// Role: the best / good / average bands for one measured value.
struct score_rule
{
  std::optional<score_band> best;
  std::optional<score_band> good;
  std::optional<score_band> average;
  comment_list              comments;
};

// scoring_info
// Role: how the flight is scored.
struct scoring_info
{
  std::optional<score_rule> pitch_deg;
  std::optional<score_rule> roll_deg;
  std::optional<score_rule> g_force;
  std::optional<score_rule> center_line_m;
  comment_list              comments;
};

// gps_options
// Role: how legs are sent to the GPS / FMS.
struct gps_options
{
  std::optional<bool> add_waypoints;
  std::optional<bool> auto_load_to_fms;
  // 108: an X-Plane .fms file (relative to the mission file's folder) that auto_load_to_fms loads
  // into X-Plane's GPS / FMS when the mission starts
  std::optional<std::string> fms_file;
  comment_list               comments;
};

// alternate_end
// Role: 108: landing at the alternate (on the ground and stopped inside "where" for
//       k_park_hold_sec) during the last leg ends the mission as "diverted" (a success).
struct alternate_end
{
  std::string                icao;
  std::optional<std::string> name;
  area                       where;
  comment_list               comments;
};

// flight_plan_info
// Role: the ordered list of legs.
// 102 fix2: how the legs are shown on the maps (flight_plan.legs_shown); a leg's "hidden" and the
// "reveal_leg" action still apply
inline constexpr const char* k_legs_shown_all        = "all";          // every leg from the start (the default)
inline constexpr const char* k_legs_shown_one_by_one = "one_by_one";   // each leg when it starts (done legs stay)

struct flight_plan_info
{
  std::optional<gps_options> gps;
  std::optional<std::string> legs_shown;   // 102 fix2: k_legs_shown_all (none) or k_legs_shown_one_by_one
  std::optional<alternate_end> alternate;  // 108: the flight plan's alternate (the Flight plan page)
  std::vector<leg>           legs;
  comment_list               comments;
};

// end_screen
// Role: what is shown when the mission ends with this result.
struct end_screen
{
  std::optional<std::string> image;   // relative to images/
  std::optional<text_block>  text;
  comment_list               comments;
};

// end_mission_info
// Role: the success and fail end screens.
struct end_mission_info
{
  std::optional<end_screen> success;
  std::optional<end_screen> fail;
  comment_list              comments;
};

// mission
// Role: one whole mission file in memory.
//       Maps in the file (variables, messages, objects) are vectors here, so their
//       order survives a save. Lookups by id are built by the engine, not stored here.
struct mission
{
  std::uint32_t                   format{ k_format_version };
  mission_info                    info;
  start_location                  start;
  std::optional<briefer_info>     briefer;
  std::vector<variable>           variables;
  comment_list                    variables_comments;
  std::optional<scoring_info>     scoring;
  flight_plan_info                flight_plan;
  std::vector<trigger>            triggers;
  std::vector<message>            messages;
  comment_list                    messages_comments;
  std::vector<object_file>        objects;
  comment_list                    objects_comments;
  std::vector<instance>           instances;   // exist for the whole mission
  std::optional<end_mission_info> end_mission;
  comment_list                    comments;
};

} // namespace mx::mission
