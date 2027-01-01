#pragma once
// =====================================================================================
// ui/user/user_panel.hpp
// Developer: Snagar.Dev
//
// Role:
//   The pilot's window "Mission-X" (UI_GUIDELINES 6; works in VR: big buttons, every
//   piece of information visible without hovering).
//
// Pages:
//   missions  - the missions in the missions folder; pick one
//   briefing  - title, facts, start, the briefer text, problems (errors block the start),
//               [Move the plane to the start] [Start the mission]
//   flying    - the leg now, [Stop]; tasks and messages are in the Mission window
//   end       - success / fail, the end screen text, the score, [Back to the missions]
//   generate  - build 85: Medevac or Cargo: the choices, leg 1 built, review, fly (the next legs
//               are built in flight); checkpoints of generated missions
//   (Settings: the shared Settings window, ui/common/settings_panel; FIXES M3)
//
// build 80: the window is a shell: a rail on the left (Home, Missions, Generate, Flight plan,
// Approaches, Stats, Notes, Settings, About; "Flight" while a mission runs), the page, and
// the status bar at the bottom (core/util/status_board: 0 to 3 lines). While a mission runs,
// the pages that would start another one are locked. In VR the flight deck is drawn here
// (draw_deck); on a monitor it is its own small window (show_deck).
//
// Functions:
//   ui_draw_cai()   - the page.
//   on_sound_changed - called after a sound setting changed (the plugin makes a new backend).
// =====================================================================================

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/designer/mission_list.hpp"
#include "ui/user/mission_cards.hpp"
#include "core/engine/flight_session.hpp"
#include "core/generate/generated_session.hpp"
#include "core/generate/start_finder.hpp"
#include "core/mission/io/mission_io.hpp"
#include "core/settings/settings.hpp"
#include "core/info.hpp"
#include "ui/common/panel.hpp"
#include "core/map/search_sketch.hpp"
#include "ui/common/world_map_view.hpp"
#include "ui/common/settings_panel.hpp"
#include "ui/common/advanced_panel.hpp"   // 110
#include "core/util/after_queue.hpp"       // 112

namespace mx::ui
{

// build 94: the - / + steps (102 fix11: the settings' list)
inline constexpr const auto& k_gen_step_choices_nm = mx::settings::k_generate_step_choices_nm;
inline constexpr float k_flight_map_keep_em   = 14.0f;   // 108 fix9: the Flight page's map is never lower than this; the page scrolls

// build 80 fix1: the Mission-X window's default size ("normal": a part of the screen within
// these limits, x the text scale; "smaller": two thirds of it)
inline constexpr int   k_filter_all         = -1;      // build 90: the list's filter chips
inline constexpr int   k_filter_saved       = -2;
inline constexpr float k_list_pane_min_em   = 17.0f;
inline constexpr float k_header_min_em      = 3.5f;    // 108 fix7: the picture/route header's least height
inline constexpr float k_header_height_part = 0.25f;   // 108 fix7: the header's share of the pane's height
inline constexpr float k_tiles_min_em       = 22.0f;   // 108 fix7: narrower: the facts on one line
inline constexpr float k_bar_stack_below_em = 26.0f;   // 108 fix7: narrower: the start box above the button
inline constexpr float k_list_pane_max_em   = 21.0f;
inline constexpr float k_start_button_em    = 2.8f;    // build 90: the big buttons' height
inline constexpr const char* k_briefing_placeholder = "Write the briefing here.";   // the Designer's new briefing: shown as none
inline constexpr float k_main_screen_part_x = 0.75f;
inline constexpr float k_main_screen_part_y = 0.80f;
inline constexpr float k_main_min_width     = 900.0f;
inline constexpr float k_main_min_height    = 620.0f;
inline constexpr float k_main_max_width     = 1500.0f;
inline constexpr float k_main_max_height    = 1000.0f;
inline constexpr float k_main_smaller_part  = 2.0f / 3.0f;
inline constexpr double k_start_close_m     = 20.0;   // fix4: the plane this close to the start is not moved

// user_panel_cai
// Role: the pilot's window (see the file comment).
// 102 fix12: is the window at its "smaller" size? The closer of the two widths (a window resized
// by hand too); X-Plane brings the window back at its last size, so this is read from the window
[[nodiscard]] inline bool window_is_smaller_cai(float width_now, float normal_width, float smaller_width)
{
  return std::abs(width_now - smaller_width) < std::abs(width_now - normal_width);
}

class flight_plan_page_cai;   // 103

class user_panel_cai : public panel_cai
{
public:
  // 112: one logic-loop tick (the start's steps); the loop runs faster while this is true
  void tick_cai();
  [[nodiscard]] bool wants_fast_ticks_cai() const;
  [[nodiscard]] bool starting_cai() const { return m_starting.has_value(); }   // the "Get ready" card is up

  user_panel_cai(mx::settings::settings_data& settings, mx::engine::flight_session_cai& flight, mx::sim::sim_interface_cai& sim,
                 const mx::mission::io::schema_checker_cai& checker, const mx::mission::io::object_finder_cai* finder,
                 std::filesystem::path default_missions_folder);

  const char* id_cai() const override { return "user"; }
  bool hosts_notes_cai() const override { return true; }   // build 79
  std::string title_cai() const override { return "Mission-X" + mx::info::stage_suffix_cai(); }   // 102 fix21: "Mission-X (alpha)"
  ImVec2      default_size_cai() const override { return ImVec2(k_main_min_width, k_main_min_height); }   // build 80: room for the rail
  ImVec2      min_size_cai() const override { return ImVec2(460.0f, 360.0f); }
  ImVec2      max_size_cai() const override { return ImVec2(k_main_max_width, k_main_max_height); }   // build 80 fix1
  // build 80 fix1: "normal": 75 % x 80 % of the screen within the limits; "smaller": two thirds of it
  ImVec2      default_pixels_cai(ImVec2 screen, float scale) const override;

  void ui_draw_cai() override;

  // The Settings page drawn in this window while Settings is on (build 26). nullptr = no button.
  void set_settings_page_cai(settings_panel_cai* settings_page) { m_settings_page = settings_page; }
  // 103: the Flight plan page (owned by the plugin)
  void set_flight_plan_page_cai(flight_plan_page_cai* plan_page);   // 108: its Build opens the briefing here
  void ui_map_plan_row_cai();   // 104: the Map page's Route planning toggle
  // The airport database worker: while it builds (or when it failed) one line shows under
  // the top row (DB1b). nullptr = no line.
  void set_database_cai(const mx::db::xp_db_service_cai* service) { m_database = service; }
  // build 33: called before a mission is flown (the host makes sure the random pack is there)
  std::function<void()> before_mission_use;
  // build 90: Esc hides this window (the host hides it; the command or the menu brings it back)
  std::function<void()> hide_window;
  // build 91: the plugin's key sniffer asks before it hides the window on Esc: a text field is
  // being edited or a popup is open (Esc closes those first)
  bool keyboard_busy_cai() const { return m_keyboard_busy; }
  // build 93: Esc takes one step back: stop typing (the text stays), close the popup, a step back
  // (Generate's steps, the details, About, Settings), else hide the window (top-level pages).
  // The host calls esc_cai() on Esc going down (X-Plane: the key sniffer) and hides the window on
  // "hide"; esc_from_host = true: Esc seen by ImGui is not used again.
  enum class esc_result { handled, hide };
  esc_result esc_cai();
  bool       esc_from_host{ false };
  // build 91: a mission ended: the Flight page (its result)
  void show_end_cai() { m_nav = nav::flight; m_page = page::end; }
  // build 80: the flight deck drawn inside this window ("big": VR)
  std::function<void(bool big)> draw_deck;
  // build 81: the map (the Map page, also during a flight)
  std::function<void()> draw_map;
  std::function<void()> draw_flight_page_map;   // 97 fix1: the map under the deck (else draw_map)
  // build 95: the Result step's small map (the world lines come from the host's loader); "Open on
  // the big map" fits these points on the Map page
  void set_world_loader_cai(mx::map::world_data_loader_cai* loader);
  std::function<void(const std::vector<std::pair<double, double>>& points)> show_on_map;
  // build 86 fix2: read the Generate data again (custom_medevac.json first); the host calls
  // set_generate_cai() again with the new data
  std::function<void()> reload_generate_data;
  // build 80 fix1: puts this window back to its default size and place
  std::function<void()> reset_window;
  // 102 fix12: the window's width now, and the screen and scale (false: not known, as in the test app)
  std::function<bool(float& width, ImVec2& screen, float& scale)> window_width;
  // the window's size for "normal" or "smaller" (default_pixels_cai picks by the setting)
  [[nodiscard]] ImVec2 window_pixels_cai(ImVec2 screen, float scale, bool smaller) const;

  // build 85: Generate (nullptr = the page says it is not available here); data may be nullptr
  void set_generate_cai(mx::generate::generated_session_cai* session, const mx::generate::scenario_data* data)
  {
    m_generate      = session;
    m_generate_data = data;
  }

  // The missions folder changed: list it again next frame.
  void reload_missions_cai() { m_listed = false; }

  // Where checkpoints are, and the datarefs to restore (registry may be nullptr).
  void set_checkpoints_cai(std::filesystem::path saves_folder, mx::sim::dataref_registry_cai* datarefs)
  {
    m_saves_folder = std::move(saves_folder);
    m_datarefs     = datarefs;
  }

  // build 80: the rail's pages
  enum class nav
  {
    flight,
    map,   // build 81
    home,
    missions,
    generate,
    flight_plan,
    approaches,
    stats,
    settings,
    about
  };
  nav  nav_cai() const { return m_nav; }
  void go_cai(nav target);   // with Back history

private:
  enum class page { missions, briefing, flying, end };

  // build 80: the shell
  void  ui_rail_cai(float height, std::optional<ImVec2> floating_at = std::nullopt);   // fix1: floating = over the map
  void  ui_page_header_cai();
  void  ui_page_header_row_cai();   // 98 fix1: the header row (inside the thin padding)
  void  ui_home_cai();
  void  ui_flight_page_cai();
  void  ui_coming_cai(const char* title, const char* text);
  void  ui_about_cai();
  void  follow_database_cai();
  bool  locked_cai(nav target) const;   // locked while a mission runs

  void ui_generate_cai();             // build 85
  void ui_generate_types_cai();       // build 86 fix1: step 1, what to fly
  void ui_generate_choices_cai();     // build 85: the choices (fix1: step 2)
  void start_generate_cai();          // build 86 fix1: the bar's Generate
  void ui_generate_review_cai();      // build 85: leg 1 is ready: review, then fly
  void ui_generated_saves_cai();      // build 85: checkpoints of generated missions
  void fly_generated_cai();           // build 85
  void ui_missions_cai();             // build 90: list and details side by side, or one page at a time
  void ui_mission_list_cai();         // build 90: search, chips, rows
  void ui_briefing_cai();             // build 90: the details (D1): header, tiles, briefing, buttons
  void ui_details_header_cai(const mx::designer::mission_entry& entry);
  void ui_flying_cai();
  void ui_end_cai();

  std::filesystem::path missions_folder_cai() const;
  void                  refresh_cai();
  void                  open_cai(const std::filesystem::path& file);
  std::string           text_of_cai(const mx::mission::text_block& tb) const;

  mx::settings::settings_data&              m_settings;
  std::string                               m_save_delete_file;   // 102 fix1: the checkpoint armed for deleting ("" = none)
  double                                    m_save_delete_at{ -100.0 };
  std::string                               m_cheat_input;   // build 101: the cheat card (never saved, never logged)
  mx::engine::flight_session_cai&           m_flight;
  mx::sim::sim_interface_cai&               m_sim;
  const mx::mission::io::schema_checker_cai& m_checker;
  const mx::mission::io::object_finder_cai* m_finder;
  std::filesystem::path                     m_default_folder;

  page                                      m_page{ page::missions };
  bool                                      m_listed{ false };
  std::string                               m_delete_armed;        // build 89 fix1: the row asked to delete (two clicks)
  double                                    m_delete_armed_at{ 0.0 };
  std::vector<mx::designer::mission_entry>  m_list;
  // build 90: the D1-D3 look
  std::optional<mx::designer::mission_entry> m_entry;             // the open mission as a list row (route, picture)
  mx::ui::picture_cache_cai                 m_pictures;
  std::string                               m_search;
  int                                       m_filter{ k_filter_all };   // k_filter_all, k_filter_saved, or a mission_category
  std::string                               m_open_tile;          // the tile read in full ("" = none)
  bool                                      m_show_route{ false };   // the header: the route, not the picture
  bool                                      m_two_pane{ false };     // the list and the details side by side now
  enum class esc_step { none, end_typing, close_popup };
  esc_step                                  m_esc_pending{ esc_step::none };   // build 93: run at the next frame's start
  bool                                      m_text_active{ false };            // last frame: a text field had the keyboard
  bool                                      m_popup_open{ false };             // last frame: a popup, combo or menu was open
  bool                                      step_back_cai(bool from_esc);
  bool                                      m_keyboard_busy{ false };   // build 91: see keyboard_busy_cai()   // an item had the keyboard last frame (Esc leaves it first)
  std::filesystem::path                     m_file;
  std::optional<mx::mission::io::load_result> m_loaded;
  std::string                               m_note;          // the result of "Move the plane"
  std::filesystem::path                     m_saves_folder;
  mx::sim::dataref_registry_cai*            m_datarefs{ nullptr };
  std::vector<mx::engine::checkpoint_entry> m_saves;
  bool                                      m_saves_listed{ false };
  settings_panel_cai* m_settings_page{ nullptr };
  const mx::db::xp_db_service_cai* m_database{ nullptr };
  nav                 m_nav{ nav::home };          // build 80
  std::vector<nav>    m_back;                      // build 80: Back history (newest last)
  bool                m_was_running{ false };      // build 80: a mission ran last frame
  std::uint64_t       m_database_job{ 0 };         // build 80: the status bar's database job (0 = none)
  bool                m_map_focus{ false };        // build 81 fix1: the Map page uses (almost) the whole window
  double              m_rail_peek_at{ -1.0 };      // fix1: the mouse came to the folded rail's edge
  bool                m_rail_peek{ false };        // fix1: the rail shows over the map
  mx::generate::generated_session_cai*       m_generate{ nullptr };        // build 85
  const mx::generate::scenario_data*         m_generate_data{ nullptr };
  mx::generate::generate_choices             m_gen_choices;
  std::string                                m_gen_note;
  mx::generate::start_kind                   m_gen_start_kind{ mx::generate::start_kind::plane_position };   // build 86
  std::string                                m_gen_icao;            // build 86: "a chosen airport"
  bool                                       m_gen_choices_restored{ false };   // 102 fix10: the last Generate's choices read once
  std::string                                m_gen_start_text;      // build 86: the review's "Starts at"
  bool                                       m_gen_air{ false };    // build 86: an air start
  bool                                       m_gen_type_chosen{ false };   // fix1: step 1 done (what to fly)
  // build 93: the step bar: with a result, steps 1 and 2 can be seen again (the result stays
  // until Generate runs again); the result's mission is "new" in the Missions list
  bool                                       m_gen_show_choices{ false };
  int                                        m_gen_last_phase{ -1 };
  std::filesystem::path                      m_new_mission_file;
  void                                       ui_generate_steps_cai();
  void                                       ui_generate_advanced_cai();   // 110: step 3
  const mx::flightplan::advanced_options&    gen_advanced_cai();
  mx::flightplan::advanced_options           m_gen_advanced;               // 110: kept in the settings (generate_advanced)
  bool                                       m_gen_advanced_read{ false };
  bool                                       m_gen_on_advanced{ false };   // 110: step 3 is shown
  advanced_panel_state                       m_gen_adv_state;
  // build 94: the landings choice, the airports opt-out, the - / + step (and what its default is for)
  bool                                       m_gen_landings_random{ true };
  bool                                       m_nav_by_button{ false };   // build 94 (Esc rule B): this page was reached by a button
  bool                                       m_gen_any_airfield{ false };
  int                                        m_gen_step_nm{ 5 };
  std::string                                m_gen_step_for;
  bool ui_range_steps_cai(const char* id, double& low, double& high, double lowest, double highest, double gap);
  // build 95: the Result step's map
  void                                       ui_result_map_cai();
  // build 96: the one start; "Start where the plane is" (not saved)
  void                                       start_mission_cai(const mx::mission::mission& m, const std::filesystem::path& file);
  void                                       start_flight_now_cai();       // 112: the start's second step
  void                                       ui_get_ready_cai();           // 112: the card
  static constexpr double                    k_start_card_min_sec  = 1.5;  // 112: the card's least time
  static constexpr double                    k_start_move_wait_sec = 3.0;  // 112: wait this long for X-Plane to show the plane moved
  static constexpr double                    k_start_near_m        = 200.0;
  struct starting_state
  {
    mx::mission::mission             m;
    std::filesystem::path            file;
    double                           began_at{ 0.0 };
    mx::designer::mission_category   category{ mx::designer::mission_category::any };
    bool                             flight_started{ false };
  };
  std::optional<starting_state>              m_starting;
  mx::util::after_queue_cai                  m_after;
  bool                                       m_start_where_plane_is{ false };
  mx::map::world_data_loader_cai*            m_world_loader{ nullptr };
  std::unique_ptr<world_map_view_cai>        m_result_map;
  std::string                                m_result_key;      // the result the map was fitted to
  std::optional<mx::map::search_sketch>      m_result_sketch;   // Medevac: the first call's search area
  std::vector<std::pair<double, double>>     m_result_points;   // for the fit and "Open on the big map"
  std::string                                m_gen_pack_note;              // fix4: "Saved as ..." (Keep it as its own mission pack)
  std::vector<mx::engine::checkpoint_entry>  m_gen_saves;
  bool                                       m_gen_saves_listed{ false };
  flight_plan_page_cai*                      m_flight_plan_page{ nullptr };   // 103
};

} // namespace mx::ui
