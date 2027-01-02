#pragma once
// =====================================================================================
// core/settings/settings.hpp
// Developer: Snagar.Dev
//
// Role:
//   The plugin's settings, stored as JSON in X-Plane's preferences folder
//   (<X-Plane>/Output/preferences/missionx_v4.json), so they survive a plugin
//   reinstall. Unknown keys are kept as they are, so a newer file is never damaged by
//   an older plugin.
//
// Functions:
//   load_cai()    - reads the file (a missing file is fine: defaults are used).
//   save_cai()    - writes the file safely (temp file, then rename).
//   add_recent_cai() - puts a mission file first in the recent list.
//   window_cai()  - the remembered geometry of one window (created when missing).
//
// Flow:
//   plugin start -> load_cai() -> screens read / change values -> save_cai()
//   (on change, and at plugin stop)
// =====================================================================================

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace mx::settings
{

// build 98: "Show target markers within": the choices (nm) and the default
inline constexpr int k_marker_show_choices_nm[] = { 2, 5, 10 };
inline constexpr int k_default_marker_show_nm   = 2;
inline constexpr std::size_t k_recent_limit = 10;

// How numbers are shown in the Designer. The file always keeps its own unit.
enum class unit_system { metric, imperial };

// window_geometry
// Role: where a window was, how big it was, and whether it was minimized.
//       Sizes are in X-Plane's window coordinates (points). 0 size = not set yet.
struct window_geometry
{
  int  left{ 0 };
  int  top{ 0 };
  int  width{ 0 };
  int  height{ 0 };
  bool minimized{ false };
  bool open{ false };
  bool maximized{ false };   // build 61: the test app's main window
};

// settings_data
// Role: all settings (see the file comment).
// The Designer problems list height when nothing is saved yet: 0 short, 1 medium, 2 tall.
// Change it here only; everything else uses this name.
inline constexpr int k_default_designer_problems_size = 0;

// build 65: the procedure details drawn on the map (tags, comma separated): "limits" (altitude /
// speed boxes at the fixes), "refs" (where a fix is defined from: navaid, radial, distance),
// "courses" (course and distance on each leg); build 66: "msa" (the MSA circle on the map),
// "briefing" (frequencies, final course, missed approach in words, on the plate's card);
// build 68: "roles" (IAF / IF / FAF / MAP at the fixes, fly-over circles), "descent" (the
// approach's rate of descent table)
// build 74: "ils_plate" (with a plate open, the map's ILS / LOC lines show only its localizer)
inline constexpr const char* k_default_plate_tags = "limits,courses,briefing,roles,descent,ils_plate";
inline constexpr const char* k_full_plate_tags    = "limits,refs,courses,msa,briefing,roles,descent,ils_plate";

// build 69: read the METAR from the internet (aviationweather.gov) too, beside X-Plane's own.
inline constexpr bool k_default_metar_internet = false;   // 116 fix3: off until the pilot turns it on (third-party data: opt-in)

// Open the windows that were open last time when X-Plane starts? Default: no (hide).
inline constexpr bool k_default_show_windows_on_start = false;

// 2D map cues on X-Plane's map (step 15). Designer: on (opt-out); a pilot in a normal
// flight: off (opt-in). The command missionx_v4/toggle_map_cues flips the one in use.
// The log level ("error", "warning", "info", "debug", "trace") and the trace categories
// (mx::log::trace_cat keys). Trace writes only the ticked categories.
inline constexpr const char* k_default_log_level = "info";

// The Inspector's 3D object preview section starts open (step 14b-1).
inline constexpr bool k_default_designer_preview_open = true;
inline constexpr bool k_default_map_show_plane        = true;    // the world map shows the plane (build 36)
inline constexpr bool k_default_map_follow_plane      = false;   // and keeps it in the centre
inline constexpr int  k_default_move_approach_agl_ft_plane = 1000;   // build 87: "above it" / "2 nm before it": above the ground
inline constexpr int  k_default_move_approach_agl_ft_helo  = 500;
inline constexpr bool k_default_map_show_markers      = true;    // the world map shows the mission markers (build 37)
inline constexpr bool k_default_map_show_labels       = true;    // and their labels
inline constexpr bool k_default_map_show_airports     = true;    // build 38: the airport layer
inline constexpr bool k_default_map_show_strips       = true;    // grass / dirt strips (rank 1)
inline constexpr bool k_default_map_show_heliports    = true;    // heliports, seaplane bases, oil rigs (rank 0)
inline constexpr bool k_default_map_show_navaids      = true;    // build 72: VOR, NDB, DME

inline constexpr bool k_default_map_cues_designer = true;
inline constexpr bool k_default_map_cues_flight   = false;

// map_cue_show
// Role: what the 2D map cues draw (FIXES M3): one set for the Designer, one for the
//       pilot. "triggers" is never drawn for the pilot (often surprises).
struct map_cue_show
{
  bool targets{ true };           // leg targets: a point and the leg's name
  bool mandatory_tasks{ true };   // mandatory task areas
  bool optional_tasks{ true };    // optional task areas
  bool rings{ true };             // land / hover rings
  bool markers{ true };
  bool instances{ true };         // 3D scenery instances
  bool triggers{ true };          // trigger areas (Designer only)
  bool task_lines{ false };       // lines from the plane to the tasks that can be done now
  bool route{ false };            // a line from the start through the legs' targets
  int  line_px{ 2 };              // line width, 1..4 (the edge adds 1 px each side)
};

inline constexpr int          k_map_cue_line_px_min     = 1;
inline constexpr int          k_map_cue_line_px_max     = 4;
inline constexpr map_cue_show k_default_map_cue_designer = { true, true, true, true, true, true, true, false, false, 2 };
inline constexpr map_cue_show k_default_map_cue_pilot    = { true, true, false, true, false, false, false, false, false, 2 };

inline constexpr int k_default_deck_opacity = 88;   // build 88: percent
inline constexpr int k_min_deck_opacity     = 20;   // 112 fix3: was 40 (Snagar)
inline constexpr int k_max_deck_opacity     = 100;  // 112 fix3: the limits in one place
inline constexpr int k_default_folded_opacity = 50;   // 112 fix2: the folded deck's header (percent)
inline constexpr int k_min_folded_opacity     = 10;

// build 88: one Overpass server (Settings > Generate)
struct overpass_server
{
  std::string url;
  bool        use{ true };
  bool operator==(const overpass_server& other) const { return url == other.url && use == other.use; }
};
inline constexpr int k_default_overpass_tries              = 2;    // per server
inline constexpr int k_default_overpass_retry_wait_sec     = 5;    // after "429 too many requests"
inline constexpr int k_default_overpass_search_limit_sec   = 30;   // one search, every server and try
// 102 fix3: the public servers that answer best (the OSM wiki's list, Dec 2026): the main one,
// VK Maps; kumi.systems and private.coffee kept as backups (not ticked)
inline std::vector<overpass_server> default_overpass_servers_cai()
{
  return { { "https://overpass-api.de/api/interpreter", true },
           { "https://maps.mail.ru/osm/tools/overpass/api/interpreter", true },
           { "https://overpass.kumi.systems/api/interpreter", false },
           { "https://overpass.private.coffee/api/interpreter", false } };
}
// 102 fix3: shown under the list (a paid service; others may need a free registration)
inline constexpr const char* k_overpass_paid_example_url = "https://overpass.geofabrik.de/YOUR_API_KEY/api/interpreter";

// 102 fix11: Generate's distance steps (the - / + of the distances) and the default one
inline constexpr int k_generate_step_choices_nm[] = { 1, 5, 10, 25, 50, 100, 500 };
inline constexpr int k_default_generate_step_nm   = 5;
inline constexpr int k_plan_map_off              = 0;    // 105: the Flight plan page's map modes (plan_map_mode)
inline constexpr int k_plan_map_beside           = 1;
inline constexpr int k_plan_map_wide             = 2;
inline constexpr int k_plan_map_full             = 3;
inline constexpr int k_plan_route_size_min       = -4;   // 103: the flight plan's route text, px from the body size
inline constexpr int k_plan_route_size_max       = 10;

struct settings_data
{
  bool                                   designer_mode{ false };
  unit_system                            units{ unit_system::metric };
  std::string                            missions_folder;   // empty = <X-Plane>/Custom Scenery/missionx_v4
  std::string                            last_mission;      // UTF-8 path
  std::vector<std::string>               recent_missions;   // newest first
  std::map<std::string, window_geometry> windows;           // window id -> geometry
  bool                                   log_to_xplane{ true };
  std::map<std::string, bool>            outline_sections;        // Designer outline: section id -> open (missing = open)
  int                                    text_size{ 1 };                    // 0 Small 15, 1 Normal 17, 2 Large 19, 3 Extra large 21 px (UI_GUIDELINES 3)
  bool                                   designer_suggest_names{ false };   // Designer: new legs get "Leg <n>" as title
  bool                                   designer_auto_markers{ false };    // Designer: a marker at a new leg's (location) target
  bool                                   show_windows_on_start{ k_default_show_windows_on_start };   // reopen the Missions / Designer windows at X-Plane start
  int                                    designer_problems_size{ k_default_designer_problems_size };   // Designer problems list: 0 short, 1 medium, 2 tall
  std::string                            log_level{ k_default_log_level };                // see k_default_log_level
  std::vector<std::string>               trace_categories{ "objects", "mission_files", "engine", "sound", "map_cues", "network", "ui" };   // all ticked
  bool                                   designer_preview_open{ k_default_designer_preview_open };   // Inspector: the 3D object preview open
  bool                                   map_show_plane{ k_default_map_show_plane };                   // world map: the plane symbol
  bool                                   map_follow_plane{ k_default_map_follow_plane };               // world map: centred on the plane
  bool                                   map_show_markers{ k_default_map_show_markers };               // world map: stars, task stars, start
  bool                                   map_show_labels{ k_default_map_show_labels };                 // world map: their labels
  bool                                   map_show_airports{ k_default_map_show_airports };             // world map: airports
  bool                                   map_show_strips{ k_default_map_show_strips };                 // world map: grass / dirt strips
  bool                                   map_show_heliports{ k_default_map_show_heliports };           // world map: heliports, sea bases
  bool                                   map_show_navaids{ k_default_map_show_navaids };               // build 72: world map: radio navaids
  bool                                   map_show_airways{ false };                                    // 116 fix5: the airways layer
  int                                    map_airways_levels{ 3 };                                      // 116 fix5: 1 low, 2 high, 3 both
  bool                                   map_airways_for_ifr{ false };                                 // 116 fix5: show the IFR level's airways while choosing IFR routes
  bool                                   map_show_status_bar{ true };
  bool                                   map_show_ils{ true };   // build 73: ILS / LOC course lines
  bool                                   map_show_weather{ false };   // build 73: METAR stations (external data, opt in)                                  // build 72 fix1: the map's status bar
  int                                    map_navaids_detail{ 0 };                                      // build 72: their "show from"
  std::string                            forced_plane_type;   // build 42: "" = from the plane in X-Plane; else "props", "jets", ...
  std::string                            nav_data_source{ "custom" };
  std::string                            plate_mode{ "map" };      // build 53: "map" (a sheet on the map) or "window"
  std::string                            plate_paper{ "white" };   // build 53: "white", "yellow" (pale), "black"
  float                                  plate_opacity{ 0.5f };
  bool                                   plate_cards_scale{ true };   // build 63: the plate's cards scale with the map (like a printed plate)
  bool                                   plate_auto_zoom{ true };     // 102 fix15: a plate opens centred on its airport at zoom 9 (off: the map stays)
  std::string                            plate_tags{ k_default_plate_tags };
  bool                                   simbrief_on{ true };          // 107: the Flight plan page's SimBrief button
  std::string                            simbrief_pilot_id;            // 107: digits; never logged
  bool                                   metar_internet{ k_default_metar_internet };   // build 69   // build 65: the plate details shown (see k_default_plate_tags)
  std::string                            theme{ "slate" };
  std::string                            main_window_size{ "normal" };   // build 80 fix1: the Mission-X window's default size: normal, smaller   // build 80: colour theme: slate, banana, night, high_contrast
  int                                    deck_opacity{ k_default_deck_opacity };   // build 88: the floating deck's background (percent)
  int                                    deck_folded_opacity{ k_default_folded_opacity };   // 112 fix2: folded to its header (percent)
  double                                 settle_after_load_sec{ 4.0 };   // 113: sim seconds after X-Plane loads a plane or scenery
  bool                                   deck_auto_hide{ true };
  bool                                   pause_at_mission_end{ false };   // build 91: pause X-Plane when a mission ends (never in VR)   // build 80: the flight deck hides itself (comes back when something needs you)
  std::string                            tooltip_style{ "yellow_black" };
  bool                                   focus_follows_mouse{ false };
  // build 87: the Mission-X map in a flight: the mission's targets (opt-in; the map button and
  // missionx_v4/toggle_map_targets hide / show them); moving the plane from the map (opt-in)
  bool                                   map_flight_targets{ false };
  bool                                   map_targets_visible{ true };
  bool                                   map_move_plane{ false };
  int                                    move_approach_agl_ft_plane{ k_default_move_approach_agl_ft_plane };
  int                                    move_approach_agl_ft_helo{ k_default_move_approach_agl_ft_helo };
  // build 88: Generate's Overpass servers (v3 kept them in its preferences): tried in this order,
  // unticked ones skipped; "only the first ticked" = v3's "lock to my pick". Tries, the wait after
  // "too many requests" (429), the time limit of one search.
  std::vector<overpass_server>           overpass_servers{ default_overpass_servers_cai() };
  bool                                   overpass_only_first{ false };
  int                                    overpass_tries{ k_default_overpass_tries };
  int                                    overpass_retry_wait_sec{ k_default_overpass_retry_wait_sec };
  int                                    overpass_search_limit_sec{ k_default_overpass_search_limit_sec };
  bool                                   overpass_v3_import_asked{ false };   // the v3 list was offered once
  // build 93: Generate (GA explore): the route's shape ("wander", "straight_on", "loop", "custom")
  // and the custom weights: straight on, turn, back (0..100 each)
  std::string                            generate_route_shape{ "wander" };
  std::vector<int>                       generate_route_weights{ 25, 70, 5 };
  // 102 fix10: the last Generate's choices (the mission type, the flight plan, the distances, the
  // start ...) as JSON text, so they come back after a restart ("" = the defaults)
  std::string                            generate_last_choices;
  // 102 fix11: Generate's distance step (the - / + of the distances), for every mission type
  int                                    generate_step_nm{ k_default_generate_step_nm };
  int                                    plan_route_size{ 0 };        // 103: the flight plan's route text (A- / A+)
  bool                                   plan_route_lines{ false };   // 103: one waypoint per line
  std::string                            plan_advanced;               // 109: Build a mission's Advanced settings (JSON text; "" = all off)
  std::string                            generate_advanced;           // 110: Generate's own Advanced settings (JSON text)
  // 105: the Flight plan page's map: 0 off, 1 beside the plan, 2 wide, 3 full screen
  // (before 105: "plan_map" true / false, read as 1 / 0)
  int                                    plan_map_mode{ 0 };
  bool                                   plan_on_map_page{ false };   // 104: the Map page: Route planning
  std::string                            notes_views;
  bool                                   notes_sync_scroll{ true };   // build 79 fix2: the editor and preview scroll together   // build 79: the Notes card view per host: "designer=both;map=preview"
  std::string                            tooltip_time{ "normal" };   // build 77: short / normal / longer / long (5 / 8 / 12 / 20 s)
  // build 55: the map's layers (on / off of the others: map_show_airports, map_show_markers, map_show_plane)
  bool                                   map_show_procedures{ true };
  bool                                   map_procedures_single{ true };
  int                                    map_airports_detail{ 0 };   // build 63: "show from" of the airports layer (-3 later .. +3 sooner)
  int                                    map_small_detail{ 0 };      // build 63: ... of the heliports & oil rigs layer   // build 58: one procedure on the map at a time
  std::map<std::string, float>           map_layer_opacity;   // layer id -> 0.1 .. 1 (missing = 1)
  std::vector<std::string>               map_layer_order;     // layer ids, bottom first (empty = the default order)   // build 54: "yellow_black", "blue", "note"    // build 53: the plate's background, 0.15 .. 1   // build 49: procedures from "custom" (Custom Data) or "xplane" (default data)
  bool                                   map_cues_designer{ k_default_map_cues_designer };   // 2D map cues while the Designer is active
  bool                                   map_cues_flight{ k_default_map_cues_flight };       // 2D map cues in a normal flight (opt-in)
  map_cue_show                           map_cue_designer{ k_default_map_cue_designer };    // what the Designer's map cues draw
  map_cue_show                           map_cue_pilot{ k_default_map_cue_pilot };          // what the pilot's map cues draw
  std::string                            sound_backend{ "xplane" };  // "xplane" (X-Plane's sound) or "miniaudio"
  bool                                   sound_on_com{ false };      // messages on the COM1 radio bus instead of the UI bus
  double                                 sound_volume{ 1.0 };        // 0..1, on top of X-Plane's own volume
  bool                                   read_messages_aloud{ true }; // build 97: messages without a sound file (X-Plane's speech)
  int                                    marker_show_nm{ k_default_marker_show_nm };   // build 98: target markers shown within (2, 5 or 10 nm)
  bool                                   nav_bar_folded{ false };    // 98 fix2: the Flight page's nav bar (open at first)
  bool                                   nav_arrow_turn{ false };    // 111 fix3: the nav bar's arrow: false = map north (default), true = turn (from the nose)
  bool                                   nav_chip_folded{ true };    // 98 fix2: the Map page's nav chip (folded at first)
  bool                                   header_show_fps{ false };       // 100 fix1: the window header: the frame rate
  bool                                   header_show_pc_time{ true };    // 100 fix1: the PC time
  bool                                   header_show_sim_time{ true };   // 100 fix1: the sim time
  // build 100: access to the Designer screens (core/activation). Never logged.
  std::string                            designer_email;
  std::string                            designer_code;

  // Reads the file. A missing file is fine (defaults). False + "error" on a broken file.
  bool load_cai(const std::filesystem::path& file, std::string& error);

  // Writes the file to where it was loaded from. False + "error" when it cannot.
  bool save_cai(std::string& error) const;

  // Puts a mission file first in the recent list (at most k_recent_limit).
  void add_recent_cai(const std::string& mission_file);

  // The remembered geometry of a window (created with zeros when missing).
  window_geometry& window_cai(const std::string& id) { return windows[id]; }

  std::filesystem::path  file;    // where load_cai() read from
  nlohmann::ordered_json extra;   // keys this version does not know, kept as they are
};

// Applies log_level and trace_categories to the log (at start and when changed). A Debug
// build never goes below "debug".
void apply_log_cai(const settings_data& s);

} // namespace mx::settings
