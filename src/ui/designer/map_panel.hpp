#pragma once
// =====================================================================================
// ui/designer/map_panel.hpp
// Developer: Snagar.Dev
//
// Role:
//   The Designer's Map window (M1a-1, build 32): the shared world map (world_map_view) in
//   its own window, because the Inspector is too narrow for it. On the map: the edited
//   mission as the 2D map cues see it (always on here, whatever the X-Plane map cue
//   setting): the route, task areas, a big star at each leg's mandatory target, small
//   stars at the other tasks, the start as a plane. The selected leg is bright.
//
//   show_leg_cai(): the Map icon of a leg (outline, Inspector) opens the window and
//   centres the map on that leg's target once its shapes are built.
// =====================================================================================

#include <optional>
#include <random>
#include <set>
#include <string>
#include <vector>

#include <IconsFontAwesome5.h>

#include "core/weather/metar_area.hpp"
#include "core/weather/metar_service.hpp"
#include "core/designer/edit_ops.hpp"
#include "core/map/airport_start.hpp"
#include "ui/designer/airport_targets.hpp"
#include "core/map/map_cue_source.hpp"
#include "core/map/world_data.hpp"
#include "core/settings/settings.hpp"
#include "core/sim/sim_interface.hpp"
#include "ui/common/airport_layer.hpp"
#include "ui/common/clipboard.hpp"
#include "ui/common/map_layer.hpp"
#include "ui/common/airway_layer.hpp"
#include "ui/common/navaid_layer.hpp"
#include "ui/common/weather_layer.hpp"
#include "core/engine/plane_move.hpp"
#include "ui/common/panel.hpp"
#include "ui/common/procedure_layer.hpp"
#include "ui/common/world_map_view.hpp"
#include "ui/designer/designer_session.hpp"

namespace mx::ui
{

inline constexpr double k_nearest_metar_box_deg = 1.0;   // build 97: the stations read around an airport without a METAR

inline constexpr float  k_map_focus_ppd = 400.0f;
inline constexpr double k_ramp_target_max_m = 60.0;    // build 62: a leg target this small is "park at a ramp"
inline constexpr double k_ramp_match_m      = 35.0;    // build 62: the ramp at a position: within this
inline constexpr double k_fit_margin    = 0.12;      // build 48: zoom to the flight plan: room around it (each side)
inline constexpr float  k_fit_max_ppd   = 4000.0f;   // build 48: one point (or close points): about an airport's size
inline constexpr double k_start_airport_radius_m        = 3000.0;
inline constexpr double k_default_waypoint_radius_nm    = 2.0;      // build 47 fix1: a waypoint leg's area
inline constexpr double k_mark_airport_radius_m         = 5000.0;   // build 45: a mission mark this close to an airport opens it   // build 43 fix1: a start without ICAO this close = at this airport   // build 41: no boundary and no runway: this circle   // the zoom a leg's Map icon uses (about 2 km across 760 px)

inline constexpr double k_reach_task_radius_nm = 1.0;    // build 77: "Reach this point" over an airport
inline constexpr double k_park_task_radius_m    = 30.0;   // build 77: "Park at" a ramp

// build 81 fix1: the airport card's size and stepping aside
inline constexpr float  k_card_map_part    = 0.33f;   // a third of the map ...
inline constexpr float  k_card_min_em      = 14.0f;   // ... between these (x the font size)
inline constexpr float  k_card_max_em      = 20.0f;
inline constexpr float  k_plan_card_scale  = 0.75f;   // 104: the airport card beside the flight plan (text, icons, spacing)
inline constexpr double k_card_tuck_pan_px = 150.0;   // a real pan (not a small nudge)
inline constexpr double k_card_tuck_zoom   = 1.9;     // about one zoom step
inline constexpr double k_card_pop_sec     = 0.35;    // rest on the tab

// 102 fix11: the airport card steps aside only during a mission, when the map was panned or
// zoomed by hand (moved_px, zoom_ratio: since the card came out, the plugin's own moves left out),
// never while the mouse is inside it. No timer.
[[nodiscard]] inline bool card_steps_aside_cai(bool mission_active, bool mouse_in, double moved_px, double zoom_ratio)
{
  if (!mission_active || mouse_in)
    return false;
  return moved_px > k_card_tuck_pan_px || zoom_ratio > k_card_tuck_zoom || zoom_ratio < 1.0 / k_card_tuck_zoom;
}
inline constexpr double k_zoom_to_plane_level   = 11.0;   // build 87: "Zoom to the plane" zooms in to this when further out
inline constexpr double k_flight_target_ring_nm = 2.0;    // build 87: the ring around the active target (the "2 nm" message)
inline constexpr float  k_flight_target_click_px = 14.0f; // build 87: a click this close to a target opens its move card
inline constexpr double k_move_arm_sec          = 4.0;    // build 87: a move needs a second click within this

class map_panel_cai : public panel_cai
{
public:
  // 103: the procedures / nav index service, for the flight plan page (the source set first)
  mx::nav::procedures_service_cai* procedures_service_cai();
  // 103: the Flight plan page's map: the route drawn on it; an airport's card offers From / To /
  // Alternate / Add to the route; a navaid click and a right-click ("a point here") add a word
  struct plan_line_point
  {
    double      lat{ 0.0 };
    double      lon{ 0.0 };
    std::string label;
    bool        next{ false };   // in flight: the next point
    int         line{ 0 };       // 106: 0 the route; 1, 2: another VFR option (faint, no labels)
  };
  enum class plan_role
  {
    from,
    to,
    alternate,
    waypoint,
  };
  void ui_plan_draw_cai(const std::vector<plan_line_point>& route, bool compact = false);   // 104: compact: a smaller airport card
  // 116 fix5: the plan's airways (drawn thicker) and, while IFR routes are shown, their level
  // (1 low, 2 high; 0 none: the layer's own setting)
  void set_plan_airways_cai(std::set<std::string> names, int ifr_level)
  {
    m_route_airways = std::move(names);
    m_ifr_airways   = ifr_level;
  }
  std::function<void(plan_role role, const std::string& icao)> plan_pick_airport;
  std::function<void(const std::string& word)>                  plan_add_word;
  map_panel_cai(mx::map::world_data_loader_cai& loader, designer_session_cai* session, const mx::sim::sim_interface_cai* sim)
    : m_view(loader), m_session(session), m_sim(sim), m_cues(m_cue_settings)
  {
    m_view.add_extra_tools   = [this](tool_row_cai& row) { add_plane_tools_cai(row); };   // build 36: plane / follow toggles (build 37: markers, labels)
    m_view.add_leading_tools = [this](tool_row_cai& row) {
      // 114 fix4: no "Flight" button here: the Mission-X window's header has it on every page
      // build 53: the ICAO search first (114 fix1: it narrows before any tool is hidden)
      row.add_cai({ "airport_search", 0, "Find an airport", [this] { return search_width_cai(false); },
                    [this, &row](bool /*in_menu*/) { ui_airport_search_cai(row.narrow_cai("airport_search")); }, false, search_shrink_cai() });
    };
    m_view.copy_text      = [](const std::string& text) { return copy_cai(text); };   // build 37: long press
    m_view.on_user_moved  = [this] {   // build 39
      if (m_session != nullptr)
        m_session->settings_cai().map_follow_plane = false;
    };
    m_view.draw_layers    = [this](ImDrawList* dl, bool hovered) {
      draw_airports_cai(dl, hovered, airport_pass::main);       // build 38: airports
      m_procs.draw_cai(m_view, dl, hovered);   // build 51: procedures, on top
    };
    // build 87: a long press: the move card (when moving the plane is allowed), else the copy
    m_view.on_long_press = [this](double lat, double lon) {
      if (m_session == nullptr || !m_session->settings_cai().map_move_plane)
        return false;
      open_move_menu_cai("a point on the map", lat, lon, std::nullopt);
      return true;
    };
    m_view.on_click = [this](double lat, double lon) {   // build 40; build 55: the layers first (top first)
      if (m_layers_ready && m_layers.click_cai(m_view, ImGui::GetIO().MousePos))
        return;
      on_map_click_cai(lat, lon);
    };
  }

  const char* id_cai() const override { return designer_session_cai::k_map_id; }
  bool hosts_notes_cai() const override { return true; }   // build 79
  void notes_card_rect_cai(ImVec2 min, ImVec2 max) override { m_view.add_blocked_rect_cai(min, max); }   // build 79
  std::string title_cai() const override { return "Map"; }
  ImVec2      default_size_cai() const override { return ImVec2(760.0f, 480.0f); }
  ImVec2      min_size_cai() const override { return ImVec2(320.0f, 240.0f); }
  void        ui_draw_cai() override;
  void        ui_flight_draw_cai();
  void        ui_flight_page_draw_cai();   // 97 fix1: under the deck on the Flight page (no "Flight" button)   // build 81: the same map for a flight (no Designer tools, no Designer mission on it)

  // Centre on this leg's target (selects the leg too).
  void show_leg_cai(const std::string& leg_id);

  // build 42: centre on a point, close in, and mark it (ring + label)
  void show_point_cai(double lat, double lon, const std::string& label);
  void fit_points_cai(const std::vector<std::pair<double, double>>& points);   // build 48
  void update_insets_cai();   // build 54: the panels' width -> the view (centring / fitting)
  void follow_plane_type_cai();   // build 54: re-sort the ramps when the plane type changes
  void setup_layers_cai();        // build 55
  // build 62 (N5): ramps (Start / leg targets) that may not suit the plane type
  struct ramp_issue
  {
    mx::designer::item_ref item;
    mx::db::ramp_row       ramp;
    std::string            text;
  };
  void check_ramps_cai();
  void ui_ramp_warnings_cai();
  void fix_ramp_cai(const ramp_issue& is);
  std::vector<ramp_issue> m_ramp_issues;
  std::string             m_ramp_key;
  int                     m_ramp_fix_index{ -1 };

  world_map_view_cai& view_cai() { return m_view; }
  // build 87: the sim that moves the plane (the map reads through a const sim); nullptr = no moves
  void set_mover_cai(mx::sim::sim_interface_cai* mover) { m_mover = mover; }
  // 88 fix2: a move chosen on the map runs here, called by the host's frame loop (outside any
  // window drawing: X-Plane loads the scenery there at once, which hung when done in a draw)
  void run_pending_move_cai();
  [[nodiscard]] bool move_pending_cai() const { return m_pending_move.has_value(); }

private:
  void update_overlay_cai();
  void update_flight_overlay_cai();   // build 87
  void zoom_to_plane_cai();
  // 102 fix16: a new mission run: the airport card and any plate / procedures close (the view is
  // centred on the plane and follows it, as before)
  void reset_for_new_run_cai();           // build 87
  void open_move_menu_cai(const std::string& label, double lat, double lon, std::optional<mx::engine::geo_point> before);   // build 87
  void ui_move_menu_cai();            // build 87
  void update_plane_cai();
  void add_plane_tools_cai(tool_row_cai& row);   // 114 fix1
  void ui_details_button_cai(bool in_menu = false);
  void ui_fit_plan_tools_cai(bool in_menu);   // 114 fix2
  [[nodiscard]] std::string ramp_warning_label_cai() const;
  [[nodiscard]] float search_shrink_cai() const;
  [[nodiscard]] float search_width_cai(bool narrow) const;   // 114 fix2: the box and its icon
  void draw_airports_cai(ImDrawList* dl, bool hovered, airport_pass pass);
  void ui_airport_search_cai(bool narrow = false);
  void go_to_airport_cai(const mx::db::airport_row& row);
  // build 40: the airport panel and "Pick on map"
  void on_map_click_cai(double lat, double lon);
  void open_airport_cai(const mx::db::airport_row& row, bool zoom = true);   // build 45: zoom = false keeps the view
  void ui_airport_panel_cai();
  void ui_pick_banner_cai();
  void set_start_cai(const mx::map::start_choice& choice);
  // build 41
  void set_start_at_cai(const mx::db::airport_row& row, const mx::map::start_choice& choice);
  void apply_target_cai(const mx::db::airport_row& row, const mx::designer::ops::target_area& area, const std::string& what);
  void set_target_land_cai();
  void add_leg_here_cai();       // build 47: a leg that lands here
  void add_waypoint_here_cai();  // build 48: a waypoint task in the selected leg
  enum class task_here
  {
    land,
    reach,
    park
  };   // build 77
  void add_task_here_cai(task_here kind);   // build 77: land / reach / park task at this airport
  void set_target_park_cai(const mx::db::airport_row& row, std::optional<mx::db::ramp_row> ramp);
  void ui_ramp_menu_cai();
  void select_ramp_cai(const std::string& name, double lat, double lon);   // build 42
  void read_metar_cai();
  // build 43: "use this position" for the node selected in the outline
  [[nodiscard]] std::string use_label_cai() const;
  [[nodiscard]] bool        is_start_airport_cai(const mx::db::airport_row& airport) const;   // build 43 fix1
  [[nodiscard]] std::optional<std::pair<double, double>> selected_position_cai() const;          // build 45
  std::optional<mx::db::airport_row>                     airport_at_mark_cai(double lat, double lon);
  void use_point_cai(const std::string& label, double lat, double lon, double heading_deg, const mx::db::airport_row& airport);
  [[nodiscard]] std::optional<airport_layer_cai::mark> target_mark_cai() const;
  [[nodiscard]] std::optional<mx::db::plane_category> mission_category_cai() const;
  [[nodiscard]] mx::map::plane_type_choice            plane_type_cai() const;   // build 42

  world_map_view_cai                m_view;
  designer_session_cai*             m_session{ nullptr };
  const mx::sim::sim_interface_cai* m_sim{ nullptr };
  mx::settings::settings_data       m_cue_settings;   // own copy: cues always on in this window
  mx::map::map_cue_source_cai       m_cues;
  std::string                       m_focus_leg;      // waiting to centre on it
  double                            m_clock{ 0.0 };
  airport_layer_cai                 m_airports;         // build 38 (M1b)
  procedure_layer_cai               m_procs;            // build 51: approaches, SIDs, STARs
  // build 55: the map's layers
  map_layer_list_cai m_layers;
  bool               m_layers_ready{ false };
  map_layer_fn_cai   m_layer_airports{ "airports", "Airports", ICON_FA_PLANE_DEPARTURE, "Airports; runways, ramps and boundaries as you zoom in" };
  map_layer_fn_cai   m_layer_small{ "small_places", "Heliports & oil rigs", ICON_FA_HELICOPTER, "Heliports, seaplane bases and oil rigs (build 63)" };
  map_layer_fn_cai   m_layer_navaids{ "navaids", "Navaids", ICON_FA_BROADCAST_TOWER, "VOR, NDB and DME: symbols, then idents, then names and frequencies as you zoom in (build 72)" };
  navaid_layer_cai   m_navaids;   // build 72
  airway_layer_cai   m_airways;   // 116 fix5
  map_layer_fn_cai   m_layer_airways{ "airways", "Airways", ICON_FA_PROJECT_DIAGRAM, "The airways (low: green, high: amber) from your navigation data; names and one-way arrows as you zoom in (116 fix5)" };
  std::set<std::string> m_route_airways;   // 116 fix5: the plan's airways (drawn thicker)
  int                   m_ifr_airways{ 0 };   // 116 fix5: the IFR level shown while choosing IFR routes (0: none)
  map_layer_fn_cai   m_layer_weather{ "weather", "Weather (METAR)", ICON_FA_CLOUD_SUN, "Weather stations from aviationweather.gov: flight category and wind (external data; X-Plane's own weather may differ) (build 73)" };
  weather_layer_cai                   m_weather;        // build 73
  mx::weather::metar_area_service_cai m_weather_area;   // build 73
  mx::weather::metar_area_service_cai m_nearest_area;   // build 97: the stations around an airport without a METAR
  map_layer_fn_cai   m_layer_ils{ "ils", "ILS / LOC lines", ICON_FA_LONG_ARROW_ALT_RIGHT, "Localizer course lines with their ident, frequency and course as you zoom in (build 73)" };
  map_layer_fn_cai   m_layer_procs{ "procedures", "Procedures (charts)", ICON_FA_ROUTE, "Approaches, SIDs and STARs you show, and the plate on the map" };
  map_layer_fn_cai   m_layer_mission{ "mission", "Mission markers", ICON_FA_MAP_MARKER_ALT, "The start, targets, tasks and their areas" };
  map_layer_fn_cai   m_layer_plane{ "plane", "Plane", ICON_FA_PLANE, "Your plane (to scale when zoomed in close)" };
  std::string                       m_search;           // the search box
  std::string                       m_searched;         // the text the results are for
  bool m_focus_search{ false };   // 108 fix9: put the cursor in the search box next frame
  std::vector<mx::db::airport_row>  m_found;
  bool                              m_show_found{ false };
  const mx::engine::mission_runner_cai* m_zoomed_for{ nullptr };   // 97 fix1: the mission the map last zoomed to the plane for
  bool                              m_on_flight_page{ false };
  void                              ui_nav_chip_cai();   // 98 fix2
  std::optional<airport_details>    m_details;          // build 40: the airport panel (none = closed)
  std::vector<mx::map::start_choice> m_starts;          // its start positions, suggested first
  std::optional<mx::db::ramp_row>    m_ramp_menu;       // build 41: the ramp clicked on the map
  std::optional<mx::db::airport_row> m_ramp_menu_airport;
  bool                               m_open_ramp_menu{ false };
  bool                               m_scroll_to_selected{ false };   // build 45: show the marked ramp's row
  mx::map::plane_type_choice         m_starts_type;      // build 42: the plane type m_starts was sorted for
  std::optional<mx::db::ramp_row>    m_random_ramp;
  std::optional<mx::map::plane_type_choice> m_type_seen;   // build 54: the plane type last frame
  std::string                        m_metar;            // build 42: the airport panel's METAR
  std::string                        m_metar_source;
  double                             m_metar_at{ 0.0 };
  mx::weather::metar_service_cai     m_metar_net;        // build 69: the METAR from the internet
  bool                               m_metar_force{ false };   // build 69: the next read skips the cache      // the "Random ramp" pick, waiting for Start / Park
  std::optional<airport_layer_cai::mark> m_selected_ramp; // marked on the map
  std::mt19937                       m_rng{ std::random_device{}() };
  // build 81: a mission is being designed here (false in flight mode)
  bool designing_cai() const { return !m_flight_mode && m_session != nullptr && m_session->has_mission_cai(); }
  bool m_flight_mode{ false };
  // build 87: the flight's targets drawn (for clicks), the move card
  struct flight_target
  {
    std::string                          label;
    double                               lat{ 0.0 };
    double                               lon{ 0.0 };
    std::optional<mx::engine::geo_point> before;   // the target before it (the way in)
  };
  std::vector<flight_target>               m_flight_targets;
  std::optional<mx::engine::move_request> m_move_menu;
  bool                                     m_open_move_menu{ false };
  int                                      m_move_armed{ -1 };
  double                                   m_move_armed_at{ -100.0 };
  mx::sim::sim_interface_cai*              m_mover{ nullptr };
  std::optional<mx::engine::move_request>  m_pending_move;   // 88 fix2: run by run_pending_move_cai()
  // build 81 fix1: the airport card steps aside (see update_card_tuck_cai)
  bool                      update_card_tuck_cai(ImVec2 origin, ImVec2 size);
  void                      pop_card_cai();
  std::uint64_t             m_reset_for_run{ 0 };   // 102 fix16: the run the map was last reset for
  std::uint64_t             m_zoomed_run{ 0 };      // .. and centred on the plane for
  bool                      m_card_tucked{ false };
  bool                      m_card_pop_pending{ false };   // 90 fix2: its airport was clicked again: the card comes back
  map_view_state            m_card_anchor;             // the map when the card came out
  const void*               m_card_plate{ nullptr };   // the plate shown last frame
  decltype(mx::db::airport_row::id) m_card_airport{};  // the airport whose card is out
  std::uint64_t             m_card_hand_moves{ 0 };   // 102 fix11: the view's hand moves seen
  double                    m_card_tab_hover_at{ -1.0 };
  std::pair<ImVec2, ImVec2> m_card_rect{ ImVec2(0, 0), ImVec2(0, 0) };
  bool                                        m_plan_mode{ false };   // 103: drawn by the Flight plan page
  bool                                        m_plan_compact{ false };   // 104: the airport card at 75%
  std::vector<plan_line_point>                m_plan_line;
  std::optional<mx::nav::resolved_fix>        m_plan_fix;             // the navaid / fix clicked
  std::optional<std::pair<double, double>>    m_plan_point;           // the right-clicked place
  bool                                        m_plan_open_fix{ false };
  bool                                        m_plan_open_point{ false };
  void draw_plan_line_cai();
  void ui_plan_menus_cai();
};

} // namespace mx::ui
