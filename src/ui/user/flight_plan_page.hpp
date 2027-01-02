#pragma once
// =====================================================================================
// src/ui/user/flight_plan_page.hpp
// Developer: Snagar.Dev
//
// Role:
//   Build 103: the end user's Flight plan page (docs/FLIGHT_PLAN_DESIGN.md). The tool bar and
//   From / To / Alternate stay in place; the route text is the plan's route (shown as words, or
//   edited); the Takeoff / Cruise / Descent stages fold. In flight the page stays open: New,
//   Load, Save and Make it for me are inactive, and the next waypoint is lit.
//   Everything it needs from the plugin comes through flight_plan_services (the UI tests give
//   their own).
//
// Classes:
//   flight_plan_page_cai - the page.
// =====================================================================================

#include <atomic>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/flightplan/flight_plan.hpp"
#include "core/flightplan/plan_mission.hpp"
#include "core/flightplan/plan_advanced.hpp"
#include "ui/common/advanced_panel.hpp"
#include "core/flightplan/route_parser.hpp"
#include "core/flightplan/simbrief.hpp"
#include "core/flightplan/ifr_route.hpp"
#include "core/nav/cifp_reader.hpp"
#include "core/flightplan/runway_wind.hpp"
#include "core/flightplan/vfr_route.hpp"

namespace mx::settings
{
struct settings_data;
}

namespace mx::ui
{

inline constexpr double k_plan_autosave_sec = 2.0;   // current.json, this long after the last change
inline constexpr double k_route_read_pause_sec  = 0.3;
inline constexpr float  k_reading_max_lines     = 4.5f;    // 108 fix4: the box under the route scrolls past this
inline constexpr float  k_reading_scale         = 1.0f;    // 108 fix4: "Read as" text size (108 fix5: the normal size)
inline constexpr float  k_notes_lines           = 5.5f;
inline constexpr double k_map_plane_near_nm     = 50.0;    // 108 fix6: farther from every route point: the map opens on the route    // 108 fix5: a stage's notes box (was 3.5)
inline constexpr double k_table_focus_deg       = 0.15;    // 108 fix5: a table row's click: the map this far around it   // 108 fix1: the typed route is read after this pause
inline constexpr double k_plan_search_limit_sec = 5.0;   // 106: a VFR / IFR search stops after this (it shows what it found)
inline constexpr int    k_plan_route_lines  = 5;     // the route box grows to this many lines, then scrolls
inline constexpr double k_airport_retry_sec = 3.0;   // an ICAO not found is asked again (the database may be building)

struct plan_airport_info
{
  std::string              icao;
  std::string              name;
  double                   lat{ 0.0 };
  double                   lon{ 0.0 };
  std::vector<std::string> runways;   // the runway ends: "10L", "28R", ...
  int                      elev_ft{ 0 };   // 106: the field elevation (the VFR cruise altitude)
};

// 107: what the SimBrief fetch gives back (the answer's text, or an error in plain words)
struct simbrief_answer
{
  bool        ok{ false };
  std::string body;
  std::string error;
};

// 108: what "Build a mission" gives back (the file written, or an error in plain words)
struct plan_build_answer
{
  std::filesystem::path    file;
  std::string              error;
  std::vector<std::string> warnings;
  std::string              start_text;
  std::string              park_text;
};

// 108 fix5: a row of the route table (a word not found: found false, no place)
struct route_table_row
{
  std::string via, ident, type;
  double      lat{ 0.0 };
  double      lon{ 0.0 };
  bool        found{ true };
};

struct plan_map_point
{
  double      lat{ 0.0 };
  double      lon{ 0.0 };
  std::string label;
  bool        next{ false };
  int         line{ 0 };   // 106: 0 the route; 1, 2: another VFR option (a faint line, no labels)
};

enum class plan_pick
{
  from,
  to,
  alternate,
  waypoint,
};

struct flight_plan_services
{
  std::function<std::optional<plan_airport_info>(const std::string& icao)> airport;
  flightplan::place_finder                                                 finder;         // places and SIDs / STARs
  std::function<bool()>                                                    nav_ready;      // the fixes and navaids are read
  std::function<bool()>                                                    nav_busy;       // reading (the index, or an airport's procedures)
  std::function<std::string()>                                             nav_source;     // "X-Plane data, AIRAC 2406" or "Reading ..."
  std::function<std::string()>                                             airac;          // "2406"
  std::function<std::string(const std::string& icao)>                      metar;          // "" = none (yet)
  std::function<std::filesystem::path()>                                   plans_folder;
  std::function<std::filesystem::path()>                                   fms_folder;     // <X-Plane>/Output/FMS plans
  std::function<std::string()>                                             plane_name;
  std::function<bool()>                                                    in_flight;      // a mission runs
  std::function<bool()>                                                    airborne;
  std::function<std::optional<std::pair<double, double>>()>                plane_at;       // lat, lon
  std::function<double()>                                                  now_sec;        // a clock (the autosave)
  std::function<std::string()>                                             time_text;      // "PC 22:50 | Sim 10:12L 18:12Z"
  // the map with the route; compact (104): the airport card's text smaller (the map beside the plan)
  std::function<void(const std::vector<plan_map_point>& route, bool compact)> draw_map;
  std::function<void(const std::vector<std::pair<double, double>>& points)> map_fit;       // 103 fix3: the map shows these points (lat, lon)
  // 106: VFR. Called on the main thread; gives the worker's search (nullptr: no data yet): the
  // navaids (VOR, NDB) and land airports in the boxes. The search only holds data that is safe on
  // a worker thread (the nav data in memory, a database reader of its own).
  using vfr_search_fn = std::function<std::vector<flightplan::vfr_candidate>(const std::vector<flightplan::vfr_box>& boxes, const std::atomic<bool>* stop)>;
  std::function<vfr_search_fn()> vfr_finder;
  std::function<bool()>                                                    helicopter;      // 106: the plane type is a helicopter
  std::function<flightplan::ifr_plane()>                                   ifr_plane;       // 116 fix1: piston / turboprop / jet (the IFR cruise level)
  std::function<std::optional<int>(double lat1, double lon1, double lat2, double lon2)> highest_mora;   // 116 fix1: feet; nullopt: not known
  std::function<std::optional<flightplan::metar_wind>()>                  region_wind;     // 116 fix3: X-Plane's wind around the plane (manual weather)
  // 116 fix4: the airport the plane is at (inside its boundary, or on / near a runway), and whether
  // the plane is on the ground; nullopt: not at an airport (or no database yet)
  struct plane_airport
  {
    std::string icao;
    bool        on_ground{ false };
  };
  std::function<std::optional<plane_airport>()>                           airport_here;
  // build 117: an airport's procedures in short (the suggestions, the approach hint, the
  // transition altitude); empty while they are read
  struct procedure_summary
  {
    std::string              ident;
    mx::nav::proc_kind       kind{ mx::nav::proc_kind::approach };
    std::vector<std::string> runways;   // "28R"; empty = every one
    std::vector<std::string> ends;      // SID: its exit fixes; STAR: its entry fixes; approach: its first fixes
    std::optional<int>       transition_ft;
  };
  std::function<std::vector<procedure_summary>(const std::string& icao)> airport_procedures;
  std::function<std::optional<int>()>                                     sim_day;         // 116 fix4: the sim's day of the year (the weather check)
  // 116 fix5: the route's airways (the map draws them thicker) and the IFR level while IFR options
  // are shown (1 low, 2 high; 0 none)
  std::function<void(const std::set<std::string>& airways, int ifr_level)> map_airways;
  // 116: IFR. Called on the main thread with the request (airports, level, cruise) and the
  // runways: adds the SIDs' exits and the STARs' entries (when the airports' procedures are read)
  // and gives the worker's search (nullptr: no nav data yet)
  using ifr_search_fn = std::function<flightplan::ifr_result(const std::atomic<bool>* stop)>;
  std::function<ifr_search_fn(const flightplan::ifr_request& request, const std::string& departure_runway, const std::string& arrival_runway)> ifr_finder;
  // 108: makes and saves the mission (the wiring adds the plane, the database, the missions folder)
  std::function<plan_build_answer(const flightplan::plan_mission_request& request)> build_mission;
  // 107: GET the pilot's latest SimBrief plan (a worker thread; the Pilot ID is never logged)
  std::function<simbrief_answer(const std::string& pilot_id, const std::atomic<bool>* stop)> simbrief_fetch;
  std::function<std::optional<double>(double lat, double lon)>            magnetic_variation;   // 106: east positive (true = magnetic + variation)
};

class flight_plan_page_cai
{
public:
  flight_plan_page_cai(mx::settings::settings_data& settings, flight_plan_services services);

  ~flight_plan_page_cai();   // 106: stops a running VFR search first
  flight_plan_page_cai(const flight_plan_page_cai&)            = delete;
  flight_plan_page_cai& operator=(const flight_plan_page_cai&) = delete;

  void ui_draw_cai();
  // 106: "Make it for me: VFR": the search runs on a worker thread (k_plan_search_limit_sec)
  bool start_vfr_cai();
  void cancel_vfr_cai();
  [[nodiscard]] bool vfr_busy_cai() const { return m_vfr_job.valid(); }
  [[nodiscard]] const std::vector<flightplan::vfr_option>& vfr_options_cai() const { return m_vfr_options; }
  void choose_vfr_cai(std::size_t index);
  // 116: IFR (Low / High)
  bool start_ifr_cai(flightplan::ifr_level level);
  void cancel_ifr_cai();
  [[nodiscard]] bool ifr_busy_cai() const { return m_ifr_job.valid(); }
  [[nodiscard]] const std::vector<flightplan::ifr_option>& ifr_options_cai() const { return m_ifr_options; }
  void choose_ifr_cai(std::size_t index);
  void new_plan_cai();   // 116 fix4: public (the tests)
  // 116 fix1: "TRUKN2 does not serve runway 28R" ("" when it does, or no SID / STAR)
  [[nodiscard]] std::string procedure_runway_hint_cai(bool departure);
  // 116 fix3: the wind for an airport's runway and where it comes from (the mission's weather set,
  // X-Plane's real weather METAR, X-Plane's weather around the plane); none: calm / not known
  struct wind_source
  {
    std::optional<flightplan::metar_wind> wind;
    std::string                           source;   // "mission weather: Few clouds", "X-Plane real weather", ...
  };
  [[nodiscard]] wind_source wind_for_cai(const std::string& icao);
  // 116 fix3: after a VFR / IFR route is made: each Auto runway (departure, arrival) gets a real one
  // (the SID / STAR's, the wind's, else the one most aligned with the route); the pilot's pick stays
  void fill_runways_cai();
  [[nodiscard]] std::string end_distance_text_cai(const flightplan::plan_airport& end);   // "838 nm"
  // 116 fix4: X-Plane's METAR, kept a while per airport (a call can come back empty for a moment)
  [[nodiscard]] std::string metar_cai(const std::string& icao);
  void ui_here_button_cai(const char* id, flightplan::plan_airport& end, std::string& text, bool locked);
  void update_here_cai();   // the plane's airport, looked up every k_here_every_sec
  // build 117: the procedures (kept per airport; asked again while empty)
  const std::vector<flight_plan_services::procedure_summary>& procedures_of_cai(const std::string& icao);
  [[nodiscard]] std::optional<int> transition_of_cai(const std::string& icao, bool departure);
  [[nodiscard]] std::string        cruise_text_cai(int feet);   // feet below the departure's transition altitude, FL above
  void ui_sid_suggestion_cai();
  void ui_star_suggestion_cai();
  void ui_approach_hint_cai();
  [[nodiscard]] int suggested_cruise_ft_cai();   // 106: 0 = no From / To yet
  // 107: SimBrief: the latest plan from simbrief.com (the Pilot ID from the settings)
  bool start_simbrief_cai();
  void cancel_simbrief_cai();
  [[nodiscard]] bool simbrief_busy_cai() const { return m_sb_job.valid(); }
  [[nodiscard]] bool simbrief_row_open_cai() const { return m_sb_row_open; }
  [[nodiscard]] bool simbrief_armed_cai() const { return m_sb_armed; }
  void               simbrief_clicked_cai();   // the toolbar button's click
  void               edit_route_cai() { m_route_editing = m_route_focus = true; }   // the route box as text (tests)
  [[nodiscard]] bool route_read_pending_cai() const { return m_parse_after >= 0.0; }   // 108 fix1
  [[nodiscard]] bool route_editing_cai() const { return m_route_editing; }              // 108 fix5
  void               toggle_route_table_cai();   // 108 fix5: the "one waypoint per line" button
  void               toggle_route_edit_cai();    // 108 fix5: the Edit button
  [[nodiscard]] std::vector<route_table_row> route_table_rows_cai() const;
  void               focus_table_row_cai(const route_table_row& row);   // a row's click: the map goes there
  // 108: Build a mission: the row under the toolbar; the briefing opens through open_mission
  void set_open_mission_cai(std::function<void(const std::filesystem::path&)> open) { m_open_mission = std::move(open); }
  void build_clicked_cai();
  bool build_mission_cai();   // the row's Build
  [[nodiscard]] bool build_row_open_cai() const { return m_build_open; }
  void set_build_start_cai(flightplan::plan_start start) { m_build_start = start; }
  void set_build_gps_cai(bool on) { m_build_gps = on; }
  // build 109: the tests
  const flightplan::advanced_options& advanced_cai();
  void                                set_advanced_cai(const flightplan::advanced_options& options);
  void                                open_advanced_cai(int tab = -1)   // tab: 0 time, 1 weight, 2 weather
  {
    m_advanced_open = true;
    m_advanced_tab  = tab;
  }
  // 104: the Map page's "Route planning": the same map and picks, without the page around it
  void ui_draw_map_only_cai();
  [[nodiscard]] std::string summary_cai() const;   // "KPDX → KSLC · 2 waypoints"
  // the plugin's shutdown: current.json now
  void save_current_cai();

  // the tests
  [[nodiscard]] const flightplan::flight_plan&  plan_cai() const { return m_plan; }
  [[nodiscard]] const flightplan::parsed_route& route_cai() const { return m_route; }
  [[nodiscard]] const std::string&              saved_name_cai() const { return m_saved_name; }
  [[nodiscard]] std::optional<std::size_t>      next_point_cai() const { return m_next_point; }
  void set_plan_cai(const flightplan::flight_plan& plan);
  void set_route_text_cai(const std::string& text);
  bool save_as_cai(const std::string& name);
  // the map: an airport picked on its card, a word (navaid, fix, map point) added to the route
  void pick_airport_cai(plan_pick role, const std::string& icao);
  void add_word_cai(const std::string& word);
  void set_map_mode_cai(int mode);   // 105: mx::settings::k_plan_map_off .. k_plan_map_full
  [[nodiscard]] bool full_screen_cai() const;   // the Mission-X window folds its rail
  bool               leave_full_screen_cai();   // Esc: back to the mode before (false: not in full screen)
  void open_save_row_cai() { m_save_open = true; }   // tests
  [[nodiscard]] int  stage_cai() const { return m_stage; }            // 104: 0 takeoff, 1 cruise, 2 descent
  void               set_stage_cai(int stage)
  {
    m_stage         = stage;
    m_stage_pending = true;
  }
  [[nodiscard]] bool stage_tabs_cai() const { return m_stage_tabs; }
  bool export_fms_cai();
  void show_list_cai(bool on);

private:
  enum class view
  {
    plan,
    list,
  };

  void ui_toolbar_cai(int mode);
  void ui_map_modes_cai(int mode);
  void ui_big_map_cai();
  void ui_ends_line_cai();
  void ui_end_compact_cai(const char* label, const char* id, flightplan::plan_airport& end, std::string& text, bool runway_locked, int box);   // 108 fix11: a box
  void ui_icao_input_cai(const char* id, flightplan::plan_airport& end, std::string& text);
  void ui_vfr_cards_cai(float width);
  void poll_vfr_cai();
  void ui_ifr_cards_cai(float width);   // 116
  void poll_ifr_cai();
  void ui_ifr_button_cai(bool locked);
  [[nodiscard]] bool ifr_cards_shown_cai() const;
  [[nodiscard]] int  ifr_search_fl_cai(flightplan::ifr_level level);
  [[nodiscard]] flightplan::ifr_cruise ifr_cruise_for_cai(flightplan::ifr_level level);   // 116 fix1
  void ui_ifr_cruise_hint_cai();
  void poll_simbrief_cai();
  void ui_simbrief_button_cai(bool locked);
  void ui_simbrief_row_cai();
  void ui_simbrief_facts_cai();
  void ui_notes_head_cai(const char* stage, std::string& notes);   // 108 fix1
  void ui_route_reading_cai(float width);                           // 108 fix4
  void ui_route_table_cai(float width);                             // 108 fix5
  void leave_route_edit_cai();                                      // 108 fix5
  void ui_build_row_cai();
  void ui_advanced_cai();                      // 109: the Advanced settings window
  [[nodiscard]] std::optional<double> plane_from_nm_cai();   // the plane's distance from From (nullopt: not known)
  [[nodiscard]] bool   vfr_cards_shown_cai() const;
  [[nodiscard]] double magnetic_course_cai();       // From -> To; the true course when the variation is not known
  [[nodiscard]] int    highest_field_ft_cai();      // From, To and the airports in the route
  void ui_ends_cai();
  void ui_end_box_cai(const char* label, const char* id, flightplan::plan_airport& end, std::string& text, bool runway_locked);
  void ui_route_cai(float width);
  void ui_route_words_cai(float width);
  void ui_stages_cai();
  void tick_cai();                                 // 104: parse, autosave, next point (once a frame)
  void ui_map_cai(bool compact, bool fit_when_opened);
  std::vector<plan_map_point> map_line_cai() const;
  void ui_stage_takeoff_cai();
  void ui_stage_cruise_cai();
  void ui_stage_descent_cai();
  void ui_runway_combo_cai(const char* id, flightplan::plan_airport& end, bool locked);
  void ui_metar_cai(const std::string& icao, std::string& notes);   // 108 fix1: + puts it in the notes
  void ui_build_button_cai(float room);                         // 103 fix3: in the toolbar (108 fix8: room = what comes after it)
  std::string build_problem_cai();                              // why a mission cannot be built yet ("" = it can)
  void        map_opened_cai();                                 // 103 fix3: the plane (or the route) in view
  std::string runway_text_cai(const flightplan::plan_airport& end);   // "28R", "auto 28R", "auto"
  flightplan::flight_plan plan_with_runways_cai();              // the plan, "Auto" runways set from the wind
  void ui_file_menu_cai(bool locked);   // 108 fix8
  void ui_save_row_cai();
  void ui_list_cai();

  void changed_cai();   // the plan changed: parse again, autosave later
  void parse_cai();
  void update_next_point_cai();
  bool load_cai(const std::string& name);
  [[nodiscard]] std::optional<plan_airport_info>        airport_cai(const std::string& icao);
  [[nodiscard]] std::string                             airport_label_cai(const std::string& icao);   // 114 fix1
  void                                                  ui_plane_line_cai();                           // 114 fix2
  [[nodiscard]] std::optional<flightplan::place_candidate> end_place_cai(const flightplan::plan_airport& end);
  [[nodiscard]] std::optional<std::string>              wind_runway_cai(const std::string& icao);
  [[nodiscard]] bool                                    locked_cai() const;   // in flight
  [[nodiscard]] double                                  now_cai() const;

  mx::settings::settings_data& m_settings;
  flight_plan_services          m_services;
  view                          m_view{ view::plan };
  flightplan::flight_plan       m_plan;
  flightplan::parsed_route      m_route;
  std::string                   m_saved_name;           // "" = not saved under a name
  bool                          m_dirty{ false };       // changed since saved under the name
  bool                          m_route_editing{ false };
  bool                          m_route_focus{ false };  // edit: the box takes the keyboard next frame
  bool                          m_parsed_with_nav{ false };
  double                        m_changed_at{ -1.0 };   // the autosave's clock; < 0 = nothing to write
  std::string                   m_from_text, m_to_text, m_alternate_text;
  struct airport_entry
  {
    std::optional<plan_airport_info> info;   // nullopt: not found (asked again after k_airport_retry_sec)
    double                           asked_at{ 0.0 };
  };
  std::map<std::string, airport_entry> m_airports;   // by ICAO
  bool                          m_nav_was_busy{ false };
  int                           m_map_frame{ -10 };            // 103 fix3: the last frame the map was drawn
  float                         m_map_w{ 0.0f };               // 108 fix8: the map's size when it was last fitted
  float                         m_map_h{ 0.0f };
  float                         m_end_box_w[3]{ 0.0f, 0.0f, 0.0f };   // 108 fix11: the Full mode boxes' widths as drawn (114 fix3: the tests)

public:
  // 114 fix3: widths worked out from the font (the full-screen line decides its breaks with them)
  static float runway_combo_width_cai();
  static float icao_input_width_cai();
  static float end_box_width_cai(const char* label, bool here = false);   // 116 fix4: here: with the plane's-airport button
  [[nodiscard]] float drawn_end_box_width_cai(int box) const { return m_end_box_w[box]; }
  [[nodiscard]] bool  ends_wrapped_cai() const { return m_ends_wrapped; }
  bool                m_ends_wrapped{ false };   // the full-screen line broke (the tests)
  static constexpr float k_end_box_pad_em   = 0.4f;   // a full-screen box's side padding
  static constexpr float k_end_box_border_px = 2.0f;  // its border, both sides

private:
  int                           m_tick_frame{ -10 };           // 104: the last frame tick_cai() ran
  int                           m_stage{ 0 };                  // 104: the stage shown: 0 takeoff, 1 cruise, 2 descent
  bool                          m_stage_tabs{ true };          // 104: tabs (else a drop-down list: a narrow column)
  bool                          m_stage_pending{ false };      // 107: set_stage_cai(): the tabs follow it once
  std::string                   m_own_route;            // the pilot's text before "Direct" replaced it
  std::optional<std::size_t>    m_next_point;           // in flight: the next point of m_route
  // Save: the name row
  bool                          m_save_open{ false };
  std::string                   m_save_text;
  bool                          m_save_replace{ false };   // the name is taken: Replace?
  bool                          m_new_armed{ false };      // New with unsaved changes: again to discard
  // the list
  std::vector<flightplan::plan_summary> m_list;
  std::string                   m_list_filter;
  std::string                   m_delete_key;
  double                        m_delete_at{ 0.0 };
  std::string                   m_cruise_text;
  double                        m_export_armed_at{ -100.0 };   // X-Plane FMS: a second click replaces the file
  int                           m_mode_before_full{ 1 };
  // 106: VFR
  std::future<std::vector<flightplan::vfr_option>> m_vfr_job;
  std::shared_ptr<std::atomic<bool>>               m_vfr_stop;
  double                                           m_vfr_started{ 0.0 };
  std::vector<flightplan::vfr_option>              m_vfr_options;
  std::size_t                                      m_vfr_chosen{ 0 };
  std::string                                      m_vfr_for;   // "FROM-TO" the options were made for
  // 116: IFR
  std::future<flightplan::ifr_result>              m_ifr_job;
  std::shared_ptr<std::atomic<bool>>               m_ifr_stop;
  double                                           m_ifr_started{ 0.0 };
  std::vector<flightplan::ifr_option>              m_ifr_options;
  std::size_t                                      m_ifr_chosen{ 0 };
  std::string                                      m_ifr_for;
  flightplan::ifr_level                            m_ifr_level{ flightplan::ifr_level::high };
  int                                              m_ifr_fl{ 0 };   // the level it searched at
  std::string                                      m_ifr_runway_note;   // 116 fix1: "No SID from 28R reaches ..." (after a search)
  std::optional<flightplan::procedure_info>        m_sid_info;          // 116 fix1: the route's SID / STAR (their runways), at parse time
  std::optional<flightplan::procedure_info>        m_star_info;
  bool                                             m_filled_from{ false };   // 116 fix3: the departure runway was chosen by the plan (not the pilot)
  struct metar_kept
  {
    std::string text;
    double      at{ 0.0 };
  };
  std::unordered_map<std::string, metar_kept>      m_metars;            // 116 fix4
  struct procedures_kept
  {
    std::vector<flight_plan_services::procedure_summary> list;
    double                                               at{ -100.0 };
  };
  std::unordered_map<std::string, procedures_kept> m_procedures;        // build 117
  std::optional<flight_plan_services::plane_airport> m_here;            // 116 fix4: the plane's airport
  double                                           m_here_at{ -100.0 };
  bool                                             m_departure_armed{ true };   // 116 fix4: an empty Departure may be filled from the plane's airport
  bool                                             m_filled_to{ false };
  // 107: SimBrief
  std::future<flightplan::simbrief_result> m_sb_job;
  std::shared_ptr<std::atomic<bool>>       m_sb_stop;
  bool                                     m_sb_row_open{ false };   // the Pilot ID row under the toolbar
  bool                                     m_sb_armed{ false };      // "Replace your plan?" was shown
  bool                                     m_fit_route{ false };     // 108 fix2: the map shows the route at its next draw
  double                                   m_parse_after{ -1.0 };    // 108 fix1: read the typed route at this time (-1: nothing waits)
  std::string                              m_clear_armed;            // 108 fix1: the stage whose "Clear the notes?" was shown
  std::string                              m_sb_id_text;
  // 108: Build a mission
  bool                                               m_build_open{ false };
  flightplan::plan_start                             m_build_start{ flightplan::plan_start::ramp_for_plane };
  bool                                               m_build_gps{ false };
  // build 109: the Advanced settings (kept in the settings as JSON text)
  flightplan::advanced_options                       m_advanced;
  bool                                               m_advanced_read{ false };
  bool                                               m_advanced_open{ false };
  int                                                m_advanced_tab{ -1 };   // a tab to show (the tests), -1 = as it is
  advanced_panel_state                               m_advanced_state;   // 110: the shared tabs' state
  std::function<void(const std::filesystem::path&)> m_open_mission;       // 105: the map mode before full screen (Esc goes back to it)
};

} // namespace mx::ui
