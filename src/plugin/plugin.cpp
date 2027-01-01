// =====================================================================================
// plugin/plugin.cpp
// Developer: Snagar.Dev
//
// Role:
//   The plugin shell: the five X-Plane entry points, and plugin_app_cai, the one object
//   that owns everything the plugin runs (log, settings, schema, sim, fonts, windows,
//   menu, commands). The entry points only create, enable, disable and destroy it.
//
// Functions (plugin_app_cai):
//   start_cai()   - XPluginStart: log, settings, schema.
//   enable_cai()  - XPluginEnable: sim, fonts, windows, menu, command, flight loop.
//   disable_cai() - XPluginDisable: the reverse of enable_cai(), saves the settings.
//   stop_cai()    - XPluginStop: closes the log.
//   toggle_ui_check_cai() - shows / hides the UI check window (menu and command).
//   toggle_designer_cai() - shows the Designer outline / hides the Designer windows.
//
// Flow:
//   X-Plane loads the .xpl -> XPluginStart -> start_cai() -> XPluginEnable -> enable_cai()
//   -> (flight loop every second: log mirror flush) -> XPluginDisable -> disable_cai()
//   -> XPluginStop -> stop_cai()
//   Rule: no exception may leave any entry point or callback (CODING_STANDARD 8).
//   Names of menus and commands start with "missionx_v4/", so they never clash with v3.
// =====================================================================================

#include <chrono>
#include <cstring>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <map>

#include <fmt/format.h>

#include <XPLMDataAccess.h>
#include <XPLMDisplay.h>
#include <XPLMGraphics.h>
#include <XPLMMenus.h>
#include <XPLMScenery.h>
#include <XPLMPlugin.h>
#include <XPLMProcessing.h>
#include <XPLMUtilities.h>

#include "core/util/assets.hpp"
#include "core/util/http.hpp"
#include "core/activation/features.hpp"
#include "core/info.hpp"
#include "core/log/log.hpp"
#include "core/mission/io/schema_check.hpp"
#include "core/settings/settings.hpp"
#include "core/sim/xplane/xplane_datarefs.hpp"
#include "core/sim/xplane/xplane_objects.hpp"
#include "core/sound/xplane_sound.hpp"
#include "core/sim/xplane/xplane_sim.hpp"
#include "core/util/utf8_path.hpp"
#include "ui/common/notes_panel.hpp"
#include "ui/common/widgets.hpp"
#include "ui/common/xp_window.hpp"
#include "ui/ui_check/ui_check_panel.hpp"
#include "core/designer/mission_list.hpp"
#include "ui/common/window_list.hpp"
#include "ui/designer/designer_session.hpp"
#include "ui/designer/inspector_panel.hpp"
#include "ui/designer/map_panel.hpp"
#include "core/map/world_data.hpp"
#include "core/mission/io/random_pack.hpp"
#include "ui/designer/object_browser_panel.hpp"
#include "core/objects/object_browser.hpp"
#include "core/map/map_cue_source.hpp"
#include "plugin/xp_map_layer.hpp"
#include "core/objects/preview_service.hpp"
#include "core/db/xp_db_service.hpp"
#include "ui/common/gl_texture.hpp"
#include "ui/common/object_preview.hpp"
#include "ui/designer/outline_panel.hpp"
#include "ui/flight/flight_panel.hpp"
#include "ui/common/settings_panel.hpp"
#include "ui/user/user_panel.hpp"
#include "ui/user/flight_plan_page.hpp"
#include "ui/user/flight_plan_wiring.hpp"
#include "core/db/xp_queries.hpp"
#include "core/flightplan/flight_plan.hpp"
#include "core/nav/procedures.hpp"
#include "core/engine/flight_session.hpp"
#include "core/generate/generated_session.hpp"
#include "core/generate/osm_db_source.hpp"
#include "core/generate/overpass_source.hpp"
#include "core/generate/overpass_servers.hpp"
#include "core/generate/safe_spot.hpp"
#include "core/generate/place_source.hpp"
#include "core/generate/point_checks.hpp"
#include "core/generate/scenario_data.hpp"
#include "core/util/status_board.hpp"
#include "core/util/main_queue.hpp"
#include "core/util/loop_gears.hpp"

namespace
{

using mx::info::k_plugin_id;
using mx::info::k_plugin_name;
constexpr const char* k_plugin_sig  = "snagar.dev.missionx";
constexpr const char* k_plugin_desc = "missions and flight plans for X-Plane.";   // 102 fix21: after "Mission-X (alpha): "

// Copies a string into an X-Plane output buffer (X-Plane gives 256 bytes).
void copy_out_cai(char* out, const char* text)
{
  std::strncpy(out, text, 255);
  out[255] = '\0';
}

// The log mirror: X-Plane's Log.txt.
void xplane_log_sink_cai(const char* line)
{
  XPLMDebugString(line);
}

// plugin_app_cai
// Role: owns everything the plugin runs (see the file comment).
// build 75: times a stop sequence: each step's time (trace "ui"; a step over
// k_stop_slow_step_ms also as a warning), the total at the end (info). Kept for future work on
// a slow stop.
constexpr long long k_stop_slow_step_ms = 500;
// build 80: X-Plane is in VR now (sim/graphics/VR/enabled)
bool vr_enabled_cai()
{
  static XPLMDataRef vr_ref = XPLMFindDataRef("sim/graphics/VR/enabled");
  return vr_ref != nullptr && XPLMGetDatai(vr_ref) != 0;
}

struct stop_timer
{
  explicit stop_timer(const char* what) : name(what), started(std::chrono::steady_clock::now()), last(started) {}
  void step_cai(const char* step)
  {
    const auto      now = std::chrono::steady_clock::now();
    const long long ms  = std::chrono::duration_cast<std::chrono::milliseconds>(now - last).count();
    last                = now;
    if (ms >= k_stop_slow_step_ms)
      LOG_WARN("{}: {} took {} ms (slow)", name, step, ms);
    else
      LOG_TRACE(ui, "{}: {} took {} ms", name, step, ms);
  }
  void done_cai() const
  {
    LOG_INFO("{}: took {} ms in all", name, std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count());
  }
  const char*                           name;
  std::chrono::steady_clock::time_point started;
  std::chrono::steady_clock::time_point last;
};

class plugin_app_cai
{
public:
  // XPluginStart: log, settings, schema.
  bool start_cai()
  {
    // step 1: the plugin's folder: .../missionx_v4/<platform>/missionx_v4.xpl -> up two levels
    char path[2048] = {};
    XPLMGetPluginInfo(XPLMGetMyID(), nullptr, path, nullptr, nullptr);
    m_plugin_dir = mx::util::from_utf8_cai(path).parent_path().parent_path();

    // step 2: the log: <plugin folder>/missionx_v4.log (+ .1, .2), warnings mirrored to Log.txt
    mx::log::set_mirror_sink_cai(xplane_log_sink_cai, true);
    mx::log::set_mirror_level_cai(mx::log::level::warning);
    mx::log::set_level_cai(mx::log::default_level_cai());
    mx::log::init_cai(k_plugin_id, m_plugin_dir);
    mx::log::mirror_cai("start: " + mx::info::version_text_cai() + ", log " + mx::util::to_utf8_cai(mx::log::log_file_path_cai()));
    LOG_INFO("start: {}, folder {}", mx::info::version_text_cai(), mx::util::to_utf8_cai(m_plugin_dir));

    // step 3: the settings: <X-Plane>/Output/preferences/missionx_v4.json
    char prefs[2048] = {};
    XPLMGetPrefsPath(prefs);   // a file in the preferences folder
    const auto  settings_file = mx::util::from_utf8_cai(prefs).parent_path() / (std::string(k_plugin_id) + ".json");
    std::string error;
    if (!m_settings.load_cai(settings_file, error))
      LOG_WARN("{}", error);
    mx::log::set_mirror_to_xplane_cai(m_settings.log_to_xplane);
    mx::settings::apply_log_cai(m_settings);   // the log level and trace categories
    mx::ui::theme::set_theme_cai(m_settings.theme);   // build 80: before the windows are made
    LOG_INFO("settings: {}", mx::util::to_utf8_cai(settings_file));
    mx::activation::load_cai(m_settings, m_plugin_dir);   // build 100: access to the Designer screens

    // step 4: the schema (the file next to the plugin first, the built-in copy second)
    mx::mission::io::load_report report;
    m_schema.load_cai(mx::util::asset_path_cai(m_plugin_dir, "schema/mission.schema.json"), report);   // M1a-2: assets/schema
    LOG_INFO("schema: {}", m_schema.source_cai());
    {
      // build 69 fix1: HTTPS certificates: the bundle in assets/certs when there is one
      const auto ca = mx::util::asset_path_cai(m_plugin_dir, mx::util::k_http_ca_asset);
      LOG_INFO("internet: certificates {}", mx::util::set_http_ca_file_cai(ca) ? mx::util::to_utf8_cai(ca) : std::string("from the system"));
    }
    // build 79: the Notes card's file and its views
    mx::ui::notes_cai().set_file_cai(mx::util::asset_path_cai(m_plugin_dir, mx::ui::k_notes_file));
    mx::ui::notes_cai().set_settings_cai(&m_settings);
    for (const auto& r : report.results)
      LOG_WARN("schema: {}", r.text);
    return true;
  }

  // XPluginEnable: sim, fonts, windows, menu, command, flight loop.
  bool enable_cai()
  {
    mx::util::set_http_stopping_cai(false);   // build 75: after a disable, requests work again
    // step 1: the sim
    m_sim = std::make_unique<mx::sim::xplane_sim_cai>();
    m_dataref_registry = std::make_unique<mx::sim::dataref_registry_cai>(m_dataref_backend);

    // step 2: fonts (Noto Sans next to the plugin, DejaVu Sans from X-Plane as the fallback)
    char sys[2048] = {};
    XPLMGetSystemPath(sys);
    const auto xplane_fonts = mx::util::from_utf8_cai(sys) / "Resources" / "fonts";
    // 102 fix4: the checkpoints: <missions folder>/saves/<mission id>/ (out of the plugin folder:
    // they survive a plugin update)
    const auto saves_folder = mx::designer::saves_folder_cai(m_settings.missions_folder.empty()
                                                               ? mx::designer::default_missions_folder_cai(mx::util::from_utf8_cai(sys))
                                                               : mx::util::from_utf8_cai(m_settings.missions_folder));
    LOG_INFO("fonts: {}", mx::ui::initialize_xp_fonts_cai(mx::util::asset_path_cai(m_plugin_dir, "fonts"), xplane_fonts));   // M1a-2: assets/fonts

    // step 3: windows (created hidden; shown when they were open last time)
    m_ui_check_panel  = std::make_unique<mx::ui::ui_check_panel_cai>(m_settings);
    // (the UI check gets the datarefs once the sim is ready: see frame_loop_cai)
    m_ui_check_window = std::make_unique<mx::ui::xp_window_cai>(*m_ui_check_panel, m_settings);
    m_ui_check_window->hide_cai();   // a developer tool: never opens by itself at start (D64)

    // step 3b: the Designer (outline + tools); missions in <X-Plane>/Custom Scenery/missionx_v4
    m_designer = std::make_unique<mx::ui::designer_session_cai>(m_settings, *m_sim, m_schema, m_sim.get(),
                                                                mx::designer::default_missions_folder_cai(mx::util::from_utf8_cai(sys)));
    m_outline_panel   = std::make_unique<mx::ui::outline_panel_cai>(*m_designer);
    m_outline_window  = std::make_unique<mx::ui::xp_window_cai>(*m_outline_panel, m_settings);
    m_objects       = std::make_unique<mx::sim::xplane_objects_cai>();
    m_flight        = std::make_unique<mx::engine::flight_session_cai>(*m_sim, m_objects.get(), m_sim.get());
    make_sound_cai();

    // the pilot's window
    m_user_panel  = std::make_unique<mx::ui::user_panel_cai>(m_settings, *m_flight, *m_sim, m_schema, m_sim.get(),
                                                             mx::designer::default_missions_folder_cai(mx::util::from_utf8_cai(sys)));
    // the shared Settings window (FIXES M3): from the Missions window and the Designer's ⚙
    m_settings_panel  = std::make_unique<mx::ui::settings_panel_cai>(m_settings, mx::designer::default_missions_folder_cai(mx::util::from_utf8_cai(sys)));
    m_settings_panel->on_sound_changed           = [this] { m_sound_changed = true; };
    m_settings_panel->plane_type_guess           = [this] { return m_sim->plane_type_guess_cai(); };   // build 45 fix1
    m_settings_panel->on_missions_folder_changed = [this, root = std::string(sys)] {
      if (m_random_pack)   // build 33: the random pack follows the missions folder
      {
        m_random_pack->set_missions_folder_cai(m_settings.missions_folder.empty()
                                                 ? mx::designer::default_missions_folder_cai(mx::util::from_utf8_cai(root))
                                                 : mx::util::from_utf8_cai(m_settings.missions_folder));
        m_random_pack->ensure_async_cai();
      }
      if (m_user_panel)
        m_user_panel->reload_missions_cai();
    };
    // DB1b: the airport database (<plugin>/db/xp_airports.db), checked and built on a worker
    // thread; the Settings "Database" tab and the Missions window show its progress.
    {
      int               xp_version   = 0;
      int               xplm_version = 0;
      XPLMHostApplicationID host     = 0;
      XPLMGetVersions(&xp_version, &xplm_version, &host);
      const int xp_major = xp_version >= 12000 ? 12 : 11;
      m_db_service       = std::make_unique<mx::db::xp_db_service_cai>(m_plugin_dir / mx::db::k_db_folder / mx::db::k_db_file_name,
                                                                       mx::util::from_utf8_cai(sys), xp_major);
      m_db_service->start_cai(false);
      m_settings_panel->set_database_cai(m_db_service.get());
      m_user_panel->set_database_cai(m_db_service.get());
      m_designer->database = m_db_service.get();   // M1a-2: the start page's line
      LOG_INFO("database: {} (X-Plane {}, version {})", mx::util::to_utf8_cai(m_db_service->db_file_cai()), xp_major, xp_version);
    }
    // build 85: Generate: places from the X-Plane database, the local OSM files ({plugin}/db/osm)
    // and Overpass (cache in {plugin}/cache/overpass); landing spots checked on this thread;
    // the Medevac data from assets/templates; generated missions saved in {plugin}/saves/generated
    {
      mx::generate::place_sources sources;
      if (m_db_service)
        sources.push_back(std::make_shared<mx::generate::db_place_source_cai>(m_db_service->db_file_cai()));
      sources.push_back(std::make_shared<mx::generate::osm_db_source_cai>(m_plugin_dir / mx::db::k_db_folder / "osm"));
      auto overpass = std::make_shared<mx::generate::overpass_source_cai>(m_plugin_dir / "cache" / mx::generate::k_overpass_cache_folder);
      sources.push_back(overpass);
      // build 88: Settings > Generate: the servers and tries; v3's list offered once
      m_overpass_tester = std::make_unique<mx::generate::overpass_server_tester_cai>(
        [](const mx::util::http_request& request) { return mx::util::http_request_cai(request); });
      char prefs_path[2048] = {};
      XPLMGetPrefsPath(prefs_path);   // a file in <X-Plane>/Output/preferences
      m_settings_panel->set_overpass_cai(overpass.get(), m_overpass_tester.get(),
                                         mx::util::from_utf8_cai(prefs_path).parent_path() / mx::generate::k_v3_preferences_file);
      m_generate = std::make_unique<mx::generate::generated_session_cai>(sources, mx::util::status_board_instance_cai(),
                                                                         mx::generate::main_thread_terrain_cai(m_main_queue, *m_sim), saves_folder);
      if (m_db_service)   // build 89: the scenes keep off runways, helipads and ramps
        m_generate->set_features_cai(mx::generate::db_airport_features_cai(m_db_service->db_file_cai()));
      load_generate_data_cai();
      m_user_panel->reload_generate_data = [this] { load_generate_data_cai(); };   // build 86 fix2: the page's sync button
    }
    // build 26: a page inside the Missions window and the Designer's outline (no window)
    m_user_panel->set_settings_page_cai(m_settings_panel.get());
    m_outline_panel->set_settings_page_cai(m_settings_panel.get());
    m_user_panel->set_checkpoints_cai(saves_folder, m_dataref_registry.get());
    m_user_window = std::make_unique<mx::ui::xp_window_cai>(*m_user_panel, m_settings);
    if (m_settings.show_windows_on_start && m_settings.window_cai("user").open)   // opt-in (default: hidden)
      m_user_window->show_cai();
    else
      m_user_window->hide_cai();
    // build 80: the flight deck: a small window at the top right (the first time), hidden until
    // a mission runs; it hides itself and comes back when something needs the pilot
    m_flight_panel  = std::make_unique<mx::ui::flight_panel_cai>(*m_flight, m_settings);
    m_flight_panel->set_checkpoints_cai(saves_folder, m_dataref_registry.get());
    m_flight_window = std::make_unique<mx::ui::xp_window_cai>(*m_flight_panel, m_settings);   // the top right (first_place_cai)
    m_flight_window->hide_cai();   // shown when a mission starts
    m_flight_panel->show_main  = [this] { m_user_window->show_cai(); };
    m_user_panel->hide_window  = [this] { m_user_window->hide_cai(); };   // build 90: Esc
    m_user_panel->esc_from_host = true;   // build 93: the key sniffer calls esc_cai()
    m_flight_panel->show_notes = [this] {   // build 87: a toggle
      mx::ui::notes_cai().toggle_in_cai("user");
      if (mx::ui::notes_cai().is_open_in_cai("user"))
        m_user_window->show_cai();
    };
    m_flight_panel->notes_open = [] { return mx::ui::notes_cai().is_open_in_cai("user"); };
    m_user_panel->draw_deck    = [this](bool big) { m_flight_panel->ui_deck_body_cai(big, true); };   // fix1: monitor and VR
    m_flight_panel->waiting_text = [this] { return m_generate ? m_generate->waiting_text_cai() : std::string{}; };   // build 85
    // build 86; build 92: also a generated mission flown from its pack (no session follows it)
    m_flight_panel->can_end_now = [this] { return m_flight && mx::generate::can_end_now_cai(m_generate.get(), m_flight->runner_cai()); };
    m_flight_panel->end_now     = [this] {
      if (m_flight)
        mx::generate::end_now_cai(m_generate.get(), m_flight->runner_cai());
    };
    // build 88: the deck asks about the next leg (no good place); the answer goes back
    m_flight_panel->question = [this]() -> std::optional<mx::ui::deck_question> {
      if (!m_generate || !m_generate->offer_cai())
        return std::nullopt;
      mx::ui::deck_question asked;
      asked.text = m_generate->offer_cai()->text;
      for (const auto choice : m_generate->offer_cai()->options)
        asked.options.emplace_back(mx::generate::leg_choice_label_cai(choice));
      return asked;
    };
    m_flight_panel->answer = [this](int index) {
      if (m_generate && m_generate->offer_cai() && index >= 0 && index < static_cast<int>(m_generate->offer_cai()->options.size()))
        m_generate->choose_cai(m_generate->offer_cai()->options[static_cast<std::size_t>(index)]);
    };
    m_user_panel->reset_window = [this] { m_user_window->reset_geometry_cai(); };
    m_user_panel->window_width = [this](float& width, ImVec2& screen, float& scale) {   // 102 fix12
      if (!m_user_window)
        return false;
      width = m_user_window->width_now_cai(screen, scale);
      return true;
    };
    m_settings_panel->reset_main_window = [this] { m_user_window->reset_geometry_cai(); };
    m_settings_panel->on_deck_opacity_changed = [this] {   // 88 fix2: show the change at once
      if (m_flight_panel)
        m_flight_panel->preview_cai();
    };
    m_designer->set_flight_cai(m_flight.get());
    m_inspector_panel  = std::make_unique<mx::ui::inspector_panel_cai>(*m_designer);
    m_inspector_window = std::make_unique<mx::ui::xp_window_cai>(*m_inspector_panel, m_settings);
    m_inspector_window->hide_cai();   // opens on the first selection (FIXES D3)
    // the 3D object browser (step 14a): packs are listed now, a pack is read when opened
    m_object_browser = std::make_unique<mx::objects::object_browser_cai>(m_plugin_dir / "cache" / "objects.json");
    m_object_browser->set_root_cai(mx::util::from_utf8_cai(sys));
    m_object_browser_panel  = std::make_unique<mx::ui::object_browser_panel_cai>(*m_designer, *m_object_browser);

    // the 3D object preview (step 14b-1): one worker thread; panes in the Inspector and
    // the browser. Textures through ImgWindow: with Panel Graphics an ImTextureID is a
    // Panel Graphics handle, never a GL number (a GL number crashed X-Plane, fix4).
    mx::ui::set_texture_hooks_cai(&ImgWindow::CreateTexture, &ImgWindow::DeleteTexture);
    m_preview_service   = std::make_unique<mx::objects::preview_service_cai>();
    m_inspector_preview = std::make_unique<mx::ui::object_preview_cai>(*m_preview_service);
    m_browser_preview   = std::make_unique<mx::ui::object_preview_cai>(*m_preview_service);
    m_inspector_preview->resolve_main = [this](const std::string& path) { return lookup_object_cai(path); };
    m_inspector_panel->set_preview_cai(m_inspector_preview.get());
    m_object_browser_panel->set_preview_cai(m_browser_preview.get());
    m_object_browser_window = std::make_unique<mx::ui::xp_window_cai>(*m_object_browser_panel, m_settings);
    m_object_browser_window->hide_cai();   // opened from the Inspector or the Windows list

    // build 33: the required random pack: assets/random_pack.zip unpacked into
    // <missions folder>/random when a key part is missing (never overwriting a file)
    {
      const auto missions = m_settings.missions_folder.empty() ? mx::designer::default_missions_folder_cai(mx::util::from_utf8_cai(sys))
                                                              : mx::util::from_utf8_cai(m_settings.missions_folder);
      m_random_pack = std::make_unique<mx::mission::io::random_pack_keeper_cai>(mx::util::asset_path_cai(m_plugin_dir, mx::mission::io::k_random_pack_zip), missions);
      m_random_pack->ensure_async_cai();
      m_designer->before_mission_use = [this] { m_random_pack->ensure_async_cai(); };
      m_user_panel->before_mission_use = [this] { m_random_pack->ensure_async_cai(); };
    }

    // step M1a-1: the world map (assets/world/world.bin, read on a worker thread) and the
    // Designer's Map window
    m_world_loader = std::make_unique<mx::map::world_data_loader_cai>();
    m_world_loader->start_cai(mx::util::asset_path_cai(m_plugin_dir, "world/world.bin"));
    m_map_panel  = std::make_unique<mx::ui::map_panel_cai>(*m_world_loader, m_designer.get(), m_sim.get());
    m_map_window = std::make_unique<mx::ui::xp_window_cai>(*m_map_panel, m_settings);
    m_map_window->hide_cai();   // opened from the toolbar, a leg's Map icon or the Windows list
    m_designer->show_leg_on_map = [this](const std::string& leg_id) {   // build 32
      m_map_window->show_cai();
      m_map_panel->show_leg_cai(leg_id);
    };
    m_designer->open_map = [this] { m_map_window->show_cai(); };   // build 40: "Pick on map"
    m_flight_panel->show_map = [this] {   // build 81: the Mission-X window's Map page (also in a flight)
      m_user_window->show_cai();
      m_user_panel->go_cai(mx::ui::user_panel_cai::nav::map);
    };
    m_user_panel->draw_map = [this] { m_map_panel->ui_flight_draw_cai(); };   // build 81
    m_user_panel->draw_flight_page_map = [this] { m_map_panel->ui_flight_page_draw_cai(); };   // 97 fix1
    m_user_panel->set_world_loader_cai(m_world_loader.get());   // build 95: the Result step's map
    m_user_panel->show_on_map = [this](const std::vector<std::pair<double, double>>& points) { m_map_panel->fit_points_cai(points); };
    m_map_panel->set_mover_cai(m_sim.get());   // build 87: "move the plane" from the map

    // 103: the Flight plan page (fix2: its connections in ui/user/flight_plan_wiring, shared with the test app)
    {
      mx::ui::flight_plan_wiring wiring;
      wiring.database                = [this]() -> const mx::db::xp_db_service_cai* { return m_db_service.get(); };
      wiring.map                     = m_map_panel.get();
      wiring.sim                     = m_sim.get();
      wiring.flight                  = m_flight.get();
      wiring.settings                = &m_settings;
      wiring.default_missions_folder = mx::designer::default_missions_folder_cai(mx::util::from_utf8_cai(sys));
      wiring.fms_folder              = [xp_root = mx::util::from_utf8_cai(sys)] { return xp_root / "Output" / "FMS plans"; };
      m_flight_plan_page = std::make_unique<mx::ui::flight_plan_page_cai>(m_settings, mx::ui::make_flight_plan_services_cai(wiring));
      m_user_panel->set_flight_plan_page_cai(m_flight_plan_page.get());
      mx::ui::connect_plan_map_cai(*m_map_panel, m_flight_plan_page.get());
    }
    m_designer->show_point_on_map = [this](double lat, double lon, const std::string& label) {   // build 42
      m_map_window->show_cai();
      m_map_panel->show_point_cai(lat, lon, label);
    };

    // the windows the Designer's "Windows" button opens and closes
    auto lmbda_add = [this](const char* id, const char* label, mx::ui::xp_window_cai* w) {
      m_windows.add_cai(
        id, label, [w] { return w->GetVisible(); },
        [w](bool open) {
          if (open)
            w->show_cai();
          else
            w->hide_cai();
        },
        [w] {   // build 54: on top (keyboard focus stays with X-Plane until a field is clicked)
          w->show_cai();
          w->BringWindowToFront();
        });
    };
    lmbda_add(mx::ui::designer_session_cai::k_outline_id, "Designer outline", m_outline_window.get());
    lmbda_add(mx::ui::designer_session_cai::k_inspector_id, "Inspector", m_inspector_window.get());
    lmbda_add(mx::ui::designer_session_cai::k_object_browser_id, "3D object browser", m_object_browser_window.get());
    lmbda_add(mx::ui::designer_session_cai::k_map_id, "Map", m_map_window.get());
    lmbda_add("user", "Missions", m_user_window.get());
    lmbda_add("ui_check", "UI check", m_ui_check_window.get());
    m_designer->set_windows_cai(&m_windows);
    // at X-Plane start the windows stay hidden unless the setting says to reopen them
    show_designer_cai(m_settings.show_windows_on_start && m_settings.designer_mode);

    // step 4: the command and the menu
    m_cmd_ui_check = XPLMCreateCommand("missionx_v4/ui_check", "Mission-X v4: show or hide the UI check window");
    XPLMRegisterCommandHandler(m_cmd_ui_check, command_cai, 1, this);
    m_cmd_missions = XPLMCreateCommand("missionx_v4/missions", "Mission-X v4: show or hide the missions window");
    XPLMRegisterCommandHandler(m_cmd_missions, command_cai, 1, this);
    m_cmd_designer = XPLMCreateCommand("missionx_v4/designer", "Mission-X v4: show or hide the Designer");
    XPLMRegisterCommandHandler(m_cmd_designer, command_cai, 1, this);
    m_cmd_map_cues = XPLMCreateCommand("missionx_v4/toggle_map_cues", "Mission-X v4: show or hide the mission on X-Plane's map");
    XPLMRegisterCommandHandler(m_cmd_map_cues, command_cai, 1, this);
    m_cmd_notes = XPLMCreateCommand("missionx_v4/toggle_notes", "Mission-X v4: show or hide the Notes card (in the window it was last in)");   // build 79
    XPLMRegisterCommandHandler(m_cmd_notes, command_cai, 1, this);
    m_cmd_map_targets = XPLMCreateCommand("missionx_v4/toggle_map_targets", "Mission-X v4: show or hide the mission's targets on the Mission-X map");   // build 87
    XPLMRegisterCommandHandler(m_cmd_map_targets, command_cai, 1, this);
    // build 80 fix1: window size and place back to the defaults
    m_cmd_reset_main = XPLMCreateCommand("missionx_v4/reset_main_window", "Mission-X v4: reset the Mission-X window's size and place");
    XPLMRegisterCommandHandler(m_cmd_reset_main, command_cai, 1, this);
    m_cmd_reset_deck = XPLMCreateCommand("missionx_v4/reset_deck", "Mission-X v4: put the flight deck back at the top right");
    XPLMRegisterCommandHandler(m_cmd_reset_deck, command_cai, 1, this);
    m_cmd_reset_all = XPLMCreateCommand("missionx_v4/reset_all_windows", "Mission-X v4: reset every Mission-X window's size and place");
    XPLMRegisterCommandHandler(m_cmd_reset_all, command_cai, 1, this);

    // the 2D map cues (step 15): the layer is added whenever X-Plane's map opens
    m_map_cues = std::make_unique<mx::map::map_cue_source_cai>(m_settings);
    m_map_layer = std::make_unique<mx::plugin::xp_map_layer_cai>(*m_map_cues);
    m_map_layer->create_cai();

    const int item = XPLMAppendMenuItem(XPLMFindPluginsMenu(), k_plugin_name, nullptr, 0);
    m_menu         = XPLMCreateMenu(k_plugin_name, XPLMFindPluginsMenu(), item, nullptr, nullptr);
    XPLMAppendMenuItemWithCommand(m_menu, "Missions", m_cmd_missions);
    XPLMAppendMenuItemWithCommand(m_menu, "Designer", m_cmd_designer);
    XPLMAppendMenuItemWithCommand(m_menu, "UI check", m_cmd_ui_check);
    XPLMAppendMenuItemWithCommand(m_menu, "Map cues on / off", m_cmd_map_cues);
    {
      const int windows_item = XPLMAppendMenuItem(m_menu, "Windows", nullptr, 0);   // build 80 fix1
      m_windows_menu         = XPLMCreateMenu("Windows", m_menu, windows_item, nullptr, nullptr);
      XPLMAppendMenuItemWithCommand(m_windows_menu, "Reset the Mission-X window", m_cmd_reset_main);
      XPLMAppendMenuItemWithCommand(m_windows_menu, "Reset the flight deck", m_cmd_reset_deck);
      XPLMAppendMenuItemWithCommand(m_windows_menu, "Reset all windows", m_cmd_reset_all);
    }

    // build 91: Esc hides the Mission-X window (as v3: a key sniffer sees keys before the windows)
    XPLMRegisterKeySniffer(key_sniffer_cai, 1, this);

    // step 5 (112): one logic loop with gears: once a second normally, faster while something
    // asks (a worker waiting, a start's steps); it returns its next interval to X-Plane
    XPLMRegisterFlightLoopCallback(logic_loop_cai, -1.0f, this);
    LOG_INFO("enable: done");
    return true;
  }

  // build 86 fix2: the Generate data: assets/templates/custom_medevac.json when there is one (the
  // user's own copy, never overwritten by a deploy), else medevac.json. 107: the old generate/
  // folder is not read any more
  void load_generate_data_cai()
  {
    if (!m_generate)
      return;
    std::string data_error;
    const auto  file = mx::generate::scenario_data_file_cai(mx::util::asset_path_cai(m_plugin_dir, mx::generate::k_medevac_data_file));
    m_generate_data  = mx::generate::load_scenario_data_cai(file, data_error);
    m_generate->set_scenario_data_cai(m_generate_data ? &*m_generate_data : nullptr);
    // 102 fix7: a pool's object that X-Plane's library lacks (a library not installed): another one.
    // The answers are kept for the session; asked on the main thread only (else: taken as there).
    {
      auto       known       = std::make_shared<std::map<std::string, bool>>();
      const auto main_thread = std::this_thread::get_id();
      m_generate->set_object_exists_cai([this, known, main_thread](const std::string& object_file) {
        if (const auto found = known->find(object_file); found != known->end())
          return found->second;
        if (!m_sim || std::this_thread::get_id() != main_thread)
          return true;
        const bool there = m_sim->find_virtual_cai(object_file);
        known->emplace(object_file, there);
        if (!there)
          LOG_INFO("generate: object \"{}\" is not in X-Plane's library", object_file);
        return there;
      });
    }
    if (m_user_panel)
      m_user_panel->set_generate_cai(m_generate.get(), m_generate_data ? &*m_generate_data : nullptr);
    mx::util::status_board_instance_cai().post_cai(m_generate_data ? mx::util::status_kind::info : mx::util::status_kind::warning,
                                                    m_generate_data ? fmt::format("Generate: {} read ({} scenarios)", m_generate_data->source_name,
                                                                                  m_generate_data->scenarios.size())
                                                                    : fmt::format("Generate: {}", data_error));
  }

  // XPluginDisable: the reverse of enable_cai(), and saves the settings.
  void disable_cai()
  {
    // build 75: internet requests in flight end at once (no wait for their time limit), and the
    // time each slow step takes is logged (trace "ui": every step; info: the total)
    mx::util::set_http_stopping_cai(true);
    stop_timer timer("disable");
    XPLMUnregisterKeySniffer(key_sniffer_cai, 1, this);   // build 91
    XPLMUnregisterFlightLoopCallback(logic_loop_cai, this);
    if (m_cmd_ui_check != nullptr)
      XPLMUnregisterCommandHandler(m_cmd_ui_check, command_cai, 1, this);
    if (m_cmd_designer != nullptr)
      XPLMUnregisterCommandHandler(m_cmd_designer, command_cai, 1, this);
    if (m_cmd_missions != nullptr)
      XPLMUnregisterCommandHandler(m_cmd_missions, command_cai, 1, this);
    if (m_cmd_map_cues != nullptr)
      XPLMUnregisterCommandHandler(m_cmd_map_cues, command_cai, 1, this);
    if (m_cmd_notes != nullptr)
      XPLMUnregisterCommandHandler(m_cmd_notes, command_cai, 1, this);
    if (m_cmd_map_targets != nullptr)
      XPLMUnregisterCommandHandler(m_cmd_map_targets, command_cai, 1, this);
    for (XPLMCommandRef command : { m_cmd_reset_main, m_cmd_reset_deck, m_cmd_reset_all })   // build 80 fix1
      if (command != nullptr)
        XPLMUnregisterCommandHandler(command, command_cai, 1, this);
    mx::ui::notes_cai().save_if_dirty_cai();   // build 79
    timer.step_cai("notes");
    m_map_layer.reset();   // before the source it draws
    m_map_cues.reset();
    if (m_windows_menu != nullptr)
      XPLMDestroyMenu(m_windows_menu);
    m_windows_menu = nullptr;
    if (m_menu != nullptr)
      XPLMDestroyMenu(m_menu);
    m_menu = nullptr;

    // Windows first, then the font atlas they use.

    m_main_queue.cancel_all_cai();
    if (m_user_panel)
      m_user_panel->set_generate_cai(nullptr, nullptr);
    m_generate.reset();   // build 85: stops a leg being built and joins its worker
    if (m_settings_panel)
      m_settings_panel->set_overpass_cai(nullptr, nullptr, {});   // build 88
    m_overpass_tester.reset();
    m_generate_data.reset();
    if (m_designer)
      m_designer->save_recovery_cai();   // unsaved changes are never lost
    m_windows.clear_cai();   // its functions point at the windows below
    m_flight_window.reset();
    m_flight_panel.reset();
    if (m_user_panel)
    {
      m_user_panel->set_settings_page_cai(nullptr);
      m_user_panel->set_database_cai(nullptr);
    }
    if (m_flight_plan_page)   // 103: current.json now; the page goes before the database and the map
    {
      m_flight_plan_page->save_current_cai();
      if (m_user_panel)
        m_user_panel->set_flight_plan_page_cai(nullptr);
      if (m_map_panel)
        mx::ui::connect_plan_map_cai(*m_map_panel, nullptr);
      m_flight_plan_page.reset();
    }
    if (m_settings_panel)
      m_settings_panel->set_database_cai(nullptr);
    if (m_designer)
      m_designer->database = nullptr;
    m_db_service.reset();   // stops a running build (the real database is never half written) and joins
    timer.step_cai("database service");
    if (m_outline_panel)
      m_outline_panel->set_settings_page_cai(nullptr);
    m_settings_panel.reset();
    m_user_window.reset();
    m_user_panel.reset();
    m_object_browser_window.reset();
    if (m_designer)
    {
      m_designer->show_leg_on_map    = nullptr;
      m_designer->open_map           = nullptr;
      m_designer->show_point_on_map  = nullptr;
      m_designer->before_mission_use = nullptr;
    }
    if (m_user_panel)
      m_user_panel->before_mission_use = nullptr;
    m_random_pack.reset();   // joins an unpacking still running
    timer.step_cai("random pack");
    m_map_window.reset();
    m_map_panel.reset();
    timer.step_cai("map (requests, reads)");
    m_world_loader.reset();   // joins its thread (a few MB: short)
    timer.step_cai("world loader");
    m_object_browser_panel.reset();
    if (m_inspector_panel)
      m_inspector_panel->set_preview_cai(nullptr);
    m_inspector_preview.reset();
    m_browser_preview.reset();
    m_preview_service.reset();   // stops the worker thread
    timer.step_cai("preview service");
    m_object_browser.reset();   // waits for a running scan to stop
    timer.step_cai("object browser");
    m_inspector_window.reset();
    m_inspector_panel.reset();
    m_outline_window.reset();
    m_outline_panel.reset();
    m_designer.reset();
    m_flight.reset();
    m_objects.reset();   // after the flight: its scene destroys instances first
    timer.step_cai("objects");
    m_sound.reset();
    m_ui_check_window.reset();
    m_ui_check_panel.reset();
    mx::ui::shutdown_xp_fonts_cai();
    m_dataref_registry.reset();
    m_sim.reset();

    save_settings_cai();
    timer.step_cai("settings saved");
    timer.done_cai();
    mx::log::flush_mirror_cai();
    LOG_INFO("disable: done");
  }

  // XPluginStop: closes the log.
  void stop_cai()
  {
    mx::util::set_http_stopping_cai(true);   // build 75
    LOG_INFO("stop: done");
    mx::log::shutdown_cai();
  }

  // Shows the Designer (the outline only, FIXES D2) or hides it (outline and Inspector);
  // remembered as designer_mode in the settings.
  void show_designer_cai(bool show)
  {
    m_settings.designer_mode = show;
    if (m_outline_window)
    {
      if (show)
        m_outline_window->show_cai();
      else
        m_outline_window->hide_cai();
    }
    if (!show && m_inspector_window)
      m_inspector_window->hide_cai();
    if (!show && m_map_window)
      m_map_window->hide_cai();
  }

  void toggle_designer_cai()
  {
    if (m_outline_window)
      show_designer_cai(!m_outline_window->GetVisible());
  }

  // The sound backend from the settings (X-Plane's sound or miniaudio).
  void make_sound_cai()
  {
    if (!m_flight)
      return;
    m_flight->set_sound_cai(nullptr, 1.0);
    if (m_settings.sound_backend == "miniaudio")
      m_sound = std::make_unique<mx::sound::miniaudio_sound_cai>();
    else
      m_sound = std::make_unique<mx::sound::xplane_sound_cai>(m_settings.sound_on_com);
    m_flight->set_sound_cai(m_sound.get(), m_settings.sound_volume);
    m_flight->speak      = [](const std::string& text) { XPLMSpeakString(text.c_str()); };   // build 97
    m_flight->read_aloud = [this] { return m_settings.read_messages_aloud; };
    m_flight->marker_show_m = [this] { return static_cast<double>(m_settings.marker_show_nm) * mx::engine::k_m_per_nm; };   // build 98
    LOG_INFO("sound: {}{}, volume {:.2f}", m_settings.sound_backend, m_settings.sound_on_com ? " on COM1" : "", m_settings.sound_volume);
  }

  // The user's plane changed: find every dataref again.
  void plane_loaded_cai()
  {
    if (m_dataref_registry)
      m_dataref_registry->refresh_all_cai();
    if (m_sim)
      m_sim->loaded_cai();   // 113: settle before starts and moves
    LOG_INFO("plane loaded: datarefs found again; plane type: {}", m_sim ? (m_sim->plane_type_guess_cai().empty() ? std::string("not known") : m_sim->plane_type_guess_cai()) : std::string("-"));
  }

  // The local coordinates moved: every shown 3D object probes its ground again and moves,
  // 30 per frame (FIXES E1); the others probe when they are shown (within their show
  // distance, 10 nm by default). build 91: the probe is in two steps (xplane_sim).
  void scenery_loaded_cai()
  {
    if (m_sim)
    {
      m_sim->set_ready_cai();
      m_sim->loaded_cai();   // 113: settle before starts and moves
      LOG_INFO("scenery loaded: plane type: {}", m_sim->plane_type_guess_cai().empty() ? std::string("not known") : m_sim->plane_type_guess_cai());   // build 76
    }
    if (m_flight && m_flight->scene_ptr_cai() != nullptr)
      m_flight->scene_ptr_cai()->refresh_visible_cai();
  }

  void toggle_ui_check_cai()
  {
    if (!m_ui_check_window)
      return;
    if (m_ui_check_window->GetVisible())
      m_ui_check_window->hide_cai();
    else
      m_ui_check_window->show_cai();
    save_settings_cai();
  }

private:
  // Saves the settings and logs a problem.
  void save_settings_cai()
  {
    std::string error;
    if (!m_settings.save_cai(error))
      LOG_WARN("{}", error);
  }

  // Every frame: main-thread jobs, the mission being flown, the Mission window.
  // build 91: a mission just ended: the Mission-X window opens on the Flight page (its result);
  // X-Plane pauses when the pilot opted in (never in VR)
  void follow_mission_end_cai()
  {
    const auto* runner   = m_flight ? m_flight->runner_cai() : nullptr;
    const bool  finished = runner != nullptr && runner->is_finished_cai();
    if (finished && !m_mission_ended)
    {
      const bool in_vr = vr_enabled_cai();
      LOG_INFO("mission: ended ({}): the Mission-X window shows the result{}", mx::engine::run_state_name_cai(runner->state_cai()),
               m_settings.pause_at_mission_end && !in_vr ? "; X-Plane is paused" : "");
      if (m_user_panel)
        m_user_panel->show_end_cai();
      if (m_user_window)
        m_user_window->show_cai();
      if (m_settings.pause_at_mission_end && !in_vr && m_sim)
        m_sim->set_paused_cai(true);
      // build 97: the result read aloud (the pilot's setting)
      if (m_settings.read_messages_aloud)
      {
        const auto state = runner->state_cai();
        XPLMSpeakString(state == mx::engine::run_state::success ? "Mission complete."
                        : state == mx::engine::run_state::fail  ? "The mission failed."
                                                                : "The mission ended.");
      }
    }
    m_mission_ended = finished;
    follow_vr_landing_cai(runner);   // build 97
  }

  // build 97: in VR, a leg done on the ground (a landing at its target) opens the Mission-X window
  // on the Flight page (in 2D the deck shows itself, as before)
  void follow_vr_landing_cai(const mx::engine::mission_runner_cai* runner)
  {
    if (runner != m_followed_runner)
    {
      m_followed_runner = runner;
      m_legs_done_seen  = 0;
    }
    if (runner == nullptr)
      return;
    std::size_t done = 0;
    for (const auto& leg : runner->legs_cai())
      done += leg.state == mx::engine::leg_state::success ? 1u : 0u;
    if (done > m_legs_done_seen && !runner->is_finished_cai() && runner->sim_cai().plane_cai().on_ground && vr_enabled_cai())
    {
      LOG_INFO("ui: VR: a leg was done on the ground: the Mission-X window shows the Flight page");
      if (m_user_panel)
        m_user_panel->go_cai(mx::ui::user_panel_cai::nav::flight);
      if (m_user_window)
        m_user_window->show_cai();
    }
    m_legs_done_seen = done;
  }
  const mx::engine::mission_runner_cai* m_followed_runner{ nullptr };
  std::size_t                           m_legs_done_seen{ 0 };

  // build 91: Esc (going down) hides the Mission-X window while it is shown, not in VR, and no
  // text field or popup of it wants the key; returns 0 to keep the key (1 = pass it on)
  static int key_sniffer_cai(char /*key_char*/, XPLMKeyFlags flags, char virtual_key, void* ref)
  {
    auto* app = static_cast<plugin_app_cai*>(ref);
    if (app == nullptr || static_cast<unsigned char>(virtual_key) != XPLM_VK_ESCAPE || (flags & xplm_DownFlag) == 0)
      return 1;
    if (!app->m_user_window || !app->m_user_window->GetVisible() || app->m_user_window->IsInVR() || !app->m_user_panel)
      return 1;
    // build 93: a text field of another Mission-X window (Designer, Inspector, Map ...) keeps its Esc
    for (const auto* other : { app->m_outline_window.get(), app->m_inspector_window.get(), app->m_object_browser_window.get(),
                               app->m_map_window.get(), app->m_flight_window.get(), app->m_ui_check_window.get() })
      if (other != nullptr && other->GetVisible() && other->typing_cai())
        return 1;
    // build 93: one step back (stop typing, close a popup, a page back), else hide
    if (app->m_user_panel->esc_cai() == mx::ui::user_panel_cai::esc_result::hide)
      app->m_user_window->hide_cai();
    return 0;
  }

  // 112: the one logic loop (was: a loop every frame and one every second). Gears: once a second;
  // every frame for 2 s after a worker posts a job (Generate's terrain probes); twice a second
  // while the user panel's start runs. The once-a-second chores (the log, the sim clock) run when
  // a second has passed.
  static float logic_loop_cai(float /*since_last*/, float /*since_loop*/, int /*counter*/, void* ref)
  {
    auto*        app = static_cast<plugin_app_cai*>(ref);
    const double now = static_cast<double>(XPLMGetElapsedTime());
    try
    {
      if (now - app->m_last_second_chores >= 1.0)
      {
        app->m_last_second_chores = now;
        mx::log::flush_mirror_cai();
        if (app->m_sim)
          mx::ui::set_sim_time_text_cai(mx::ui::sim_time_text_from_cai(app->m_sim->time_of_day_cai()));
        app->log_loop_timing_cai(now);
        if (app->m_sim)
          app->m_sim->set_settle_sec_cai(app->m_settings.settle_after_load_sec);   // 113
      }
      const auto loop_started = std::chrono::steady_clock::now();
      if (const auto posted = app->m_main_queue.posted_cai(); posted != app->m_posted_seen)
      {
        app->m_posted_seen = posted;
        app->m_gears.hold_cai(mx::util::loop_gear::every_frame, now + k_worker_fast_sec);
      }
      if (app->m_user_panel)
      {
        app->m_user_panel->tick_cai();
        if (app->m_user_panel->wants_fast_ticks_cai())
          app->m_gears.hold_cai(mx::util::loop_gear::fast, now + 0.6);
      }
      app->logic_loop_body_cai();
      // 114 fix1: a tick that waited for X-Plane (a plane move loads scenery inside the call) is
      // counted apart, so the average shows the loop's own cost
      const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - loop_started).count();
      if (took >= k_loop_blocked_sec)
      {
        app->m_loop_blocked += 1;
        app->m_loop_blocked_sec = std::max(app->m_loop_blocked_sec, took);
      }
      else
      {
        app->m_loop_ticks += 1;
        app->m_loop_busy_sec += took;
      }
    }
    catch (const std::exception& ex)
    {
      LOG_ERROR("logic loop: {}", ex.what());
    }
    return app->m_gears.next_interval_cai(now);
  }

  // 112: once a minute: how often the loop ran and how long it took
  void log_loop_timing_cai(double now)
  {
    if (now - m_loop_timing_from < 60.0)
      return;
    if (m_loop_ticks > 0)
      LOG_INFO("logic loop: {} ticks in the last minute, {:.3f} ms each on average{}", m_loop_ticks, m_loop_busy_sec * 1000.0 / m_loop_ticks,
               m_loop_blocked > 0 ? fmt::format("; {} waited for X-Plane (a plane move or a load), the longest {:.1f} s", m_loop_blocked, m_loop_blocked_sec) : std::string{});
    m_loop_timing_from = now;
    m_loop_ticks       = 0;
    m_loop_busy_sec    = 0.0;
    m_loop_blocked     = 0;
    m_loop_blocked_sec = 0.0;
  }

  void logic_loop_body_cai()
  {
    auto* app = this;
    {
      // flight loops only run in a running sim: the world is there now
      if (app->m_sim && !app->m_sim->is_ready_cai())
      {
        app->m_sim->set_ready_cai();
        if (app->m_ui_check_panel)
          app->m_ui_check_panel->set_datarefs_cai(app->m_dataref_registry.get());
        LOG_INFO("sim ready: reading the plane, the camera and datarefs from now on");
      }
      app->m_main_queue.run_pending_cai();
      // 88 fix2: a plane move chosen on the map runs here, not inside a window's drawing (it hung
      // X-Plane there); before the flight and Generate updates, so they see the new place
      if (app->m_map_panel && !(app->m_sim && app->m_sim->settling_cai()))   // 113: not while X-Plane settles
        app->m_map_panel->run_pending_move_cai();
      // a sound setting changed: a new backend once no mission is flown
      if (app->m_sound_changed && app->m_flight && app->m_flight->runner_cai() == nullptr)
      {
        app->m_sound_changed = false;
        app->make_sound_cai();
      }
      if (app->m_flight)
      {
        app->m_flight->update_cai();
        if (app->m_generate)   // build 85: the next leg of a generated mission
          app->m_generate->update_cai(app->m_flight->runner_cai());
        app->follow_mission_end_cai();   // build 91
        // build 80: the deck shows itself for something new and hides itself when nothing is;
        // in VR it lives in the Mission-X window instead
        const bool in_vr = vr_enabled_cai();
        if (app->m_flight_panel && app->m_flight_window)
        {
          app->m_flight_panel->set_in_vr_cai(in_vr);
          // fix1: the Mission-X window open = its Flight page is the deck
          app->m_flight_panel->set_main_open_cai(app->m_user_window && app->m_user_window->GetVisible() && !app->m_user_window->is_minimized_cai());
          if (app->m_flight->take_show_request_cai())
          {
            if (in_vr && app->m_user_window)
              app->m_user_window->show_cai();
            else
              app->m_flight_window->show_cai();
          }
          if (const auto want = app->m_flight_panel->visibility_request_cai(app->m_flight_window->GetVisible()))
          {
            if (*want)
              app->m_flight_window->show_cai();
            else
              app->m_flight_window->hide_cai();
          }
        }
      }
      app->update_map_cues_cai();
    }
  }

  // X-Plane command handler: runs on "begin" only.
  // build 79: the Notes command: closes the card, or opens it in the window it was last in
  // (the Mission-X window the first time) and shows that window
  void toggle_notes_cai()
  {
    auto& notes = mx::ui::notes_cai();
    if (!notes.owner_cai().empty())
    {
      notes.close_cai();
      return;
    }
    const std::string host = notes.last_owner_cai().empty() ? std::string("user") : notes.last_owner_cai();
    mx::ui::xp_window_cai* window = m_user_window.get();
    if (host == "designer_outline")
      window = m_outline_window.get();
    else if (host == "designer_inspector")
      window = m_inspector_window.get();
    else if (host == mx::ui::designer_session_cai::k_map_id)
      window = m_map_window.get();
    if (window == nullptr)
      return;
    notes.toggle_in_cai(host);
    window->show_cai();
  }

  static int command_cai(XPLMCommandRef cmd, XPLMCommandPhase phase, void* ref)
  {
    try
    {
      auto* app = static_cast<plugin_app_cai*>(ref);
      if (phase == xplm_CommandBegin && cmd == app->m_cmd_ui_check)
        app->toggle_ui_check_cai();
      else if (phase == xplm_CommandBegin && cmd == app->m_cmd_designer)
        app->toggle_designer_cai();
      else if (phase == xplm_CommandBegin && cmd == app->m_cmd_map_cues)
        app->toggle_map_cues_cai();
      else if (phase == xplm_CommandBegin && cmd == app->m_cmd_notes)
        app->toggle_notes_cai();
      else if (phase == xplm_CommandBegin && cmd == app->m_cmd_map_targets)   // build 87
      {
        app->m_settings.map_targets_visible = !app->m_settings.map_targets_visible;
        mx::util::status_board_instance_cai().info_cai(app->m_settings.map_flight_targets
                                                         ? (app->m_settings.map_targets_visible ? "Map: the mission's targets are shown" : "Map: the mission's targets are hidden")
                                                         : "Map: the mission's targets are off (Settings > Mission map)");
      }
      else if (phase == xplm_CommandBegin && cmd == app->m_cmd_reset_main && app->m_user_window)
        app->m_user_window->reset_geometry_cai();
      else if (phase == xplm_CommandBegin && cmd == app->m_cmd_reset_deck && app->m_flight_window)
        app->m_flight_window->reset_geometry_cai();
      else if (phase == xplm_CommandBegin && cmd == app->m_cmd_reset_all)
      {
        // fix2: braces: without them the "else" below belonged to this loop's "if", so the
        // Missions command never ran (-Wdangling-else)
        for (auto* window : { app->m_user_window.get(), app->m_flight_window.get(), app->m_outline_window.get(), app->m_inspector_window.get(),
                              app->m_object_browser_window.get(), app->m_map_window.get(), app->m_ui_check_window.get() })
        {
          if (window != nullptr)
            window->reset_geometry_cai();
        }
      }
      else if (phase == xplm_CommandBegin && cmd == app->m_cmd_missions && app->m_user_window)
      {
        if (app->m_user_window->GetVisible())
          app->m_user_window->hide_cai();
        else
          app->m_user_window->show_cai();
      }
    }
    catch (const std::exception& ex)
    {
      LOG_ERROR("command: {}", ex.what());
    }
    return 0;   // handled
  }

  // A virtual path through X-Plane's library (main thread): the first real file, or "".
  // X-Plane gives paths from its own folder; a relative one is made full here.
  std::filesystem::path lookup_object_cai(const std::string& path)
  {
    std::filesystem::path found;
    auto lmbda_each = [](const char* file, void* ref) {
      auto* out = static_cast<std::filesystem::path*>(ref);
      if (out->empty() && file != nullptr)
        *out = mx::util::from_utf8_cai(file);
    };
    double lat = 0.0, lon = 0.0;
    if (m_sim && m_sim->is_ready_cai())
    {
      const auto p = m_sim->plane_cai();
      lat          = p.lat;
      lon          = p.lon;
    }
    const int count = XPLMLookupObjects(path.c_str(), static_cast<float>(lat), static_cast<float>(lon), lmbda_each, &found);
    if (!found.empty() && found.is_relative())
    {
      char sys[2048] = {};
      XPLMGetSystemPath(sys);
      found = mx::util::from_utf8_cai(sys) / found;
    }
    LOG_TRACE(objects, "X-Plane library '{}': {} file(s), first {}", path, count, mx::util::to_utf8_cai(found));
    return found;
  }

  // The 2D map cues: what X-Plane's map shows now (rebuilt twice a second at most).
  void update_map_cues_cai()
  {
    if (!m_map_cues || !m_sim || !m_sim->is_ready_cai())
      return;
    mx::map::cue_inputs in;
    in.now_sec        = static_cast<double>(XPLMGetElapsedTime());
    in.designer_shown = m_outline_window && m_outline_window->GetVisible();
    if (m_designer)
    {
      if (m_designer->has_mission_cai())   // build 26: no mission open, no cues
        in.edited = &m_designer->doc_cai().mission_cai();
      in.selected_leg = m_designer->doc_cai().selected_cai().leg;
    }
    if (m_flight && m_flight->runner_cai() != nullptr)
    {
      in.flight         = m_flight->runner_cai();
      in.flight_is_test = m_flight->is_test_cai();
    }
    in.sim = m_sim.get();
    m_map_cues->update_cai(in);
  }

  // missionx_v4/toggle_map_cues: flips the setting of the current context (Designer or
  // flight). Build 100: open to everybody.
  void toggle_map_cues_cai()
  {
    if (!m_map_cues)
      return;
    update_map_cues_cai();   // the context now
    const bool designer = m_map_cues->designer_context_cai();
    // build 100: the map cues are open to everybody (only the Designer screens need a code)
    const auto [on, context] = m_map_cues->toggle_cai();
    const std::string text   = fmt::format("Mission-X map cues ({}): {}", context, on ? "on" : "off");
    LOG_INFO("{}", text);
    if (designer && m_designer)
      m_designer->set_status_cai(text, false);
    else
      XPLMSpeakString(text.c_str());
    save_settings_cai();   // remembered at once
  }

  // X-Plane flight loop: writes log lines other threads left for Log.txt.

  std::filesystem::path                       m_plugin_dir;
  mx::settings::settings_data                 m_settings;
  mx::mission::io::schema_checker_cai         m_schema;
  std::unique_ptr<mx::sim::xplane_sim_cai>    m_sim;
  mx::sim::xplane_datarefs_cai                m_dataref_backend;
  std::unique_ptr<mx::sim::dataref_registry_cai> m_dataref_registry;
  std::unique_ptr<mx::ui::ui_check_panel_cai> m_ui_check_panel;
  std::unique_ptr<mx::ui::xp_window_cai>      m_ui_check_window;
  XPLMCommandRef                              m_cmd_ui_check{ nullptr };
  XPLMCommandRef                              m_cmd_designer{ nullptr };
  XPLMCommandRef                              m_cmd_missions{ nullptr };
  XPLMCommandRef                              m_cmd_map_cues{ nullptr };
  XPLMCommandRef                              m_cmd_notes{ nullptr };   // build 79
  XPLMCommandRef                              m_cmd_map_targets{ nullptr };   // build 87
  XPLMCommandRef                              m_cmd_reset_main{ nullptr };   // build 80 fix1
  XPLMCommandRef                              m_cmd_reset_deck{ nullptr };
  XPLMCommandRef                              m_cmd_reset_all{ nullptr };
  std::unique_ptr<mx::map::map_cue_source_cai> m_map_cues;
  std::unique_ptr<mx::plugin::xp_map_layer_cai> m_map_layer;
  std::unique_ptr<mx::ui::user_panel_cai>     m_user_panel;
  std::unique_ptr<mx::ui::flight_plan_page_cai> m_flight_plan_page;   // 103
  std::unique_ptr<mx::ui::settings_panel_cai> m_settings_panel;
  std::unique_ptr<mx::ui::xp_window_cai>      m_user_window;
  bool                                        m_sound_changed{ false };
  std::unique_ptr<mx::ui::designer_session_cai> m_designer;
  std::unique_ptr<mx::ui::outline_panel_cai>    m_outline_panel;
  std::unique_ptr<mx::ui::xp_window_cai>        m_outline_window;
  mx::ui::window_list_cai                       m_windows;   // for the Designer's "Windows" button
  mx::util::main_queue_cai                      m_main_queue;   // jobs from worker threads
  mx::util::loop_gears_cai                      m_gears;                  // 112
  std::uint64_t                                 m_posted_seen{ 0 };
  double                                        m_last_second_chores{ -10.0 };
  double                                        m_loop_timing_from{ 0.0 };
  long                                          m_loop_ticks{ 0 };
  double                                        m_loop_busy_sec{ 0.0 };
  int                                           m_loop_blocked{ 0 };         // 114 fix1: ticks that waited for X-Plane
  double                                        m_loop_blocked_sec{ 0.0 };   // the longest of them
  static constexpr double                       k_loop_blocked_sec{ 0.25 };  // a tick this long waited for X-Plane
  static constexpr double                       k_worker_fast_sec = 2.0;   // every frame this long after a worker posts
  std::unique_ptr<mx::sim::xplane_objects_cai>  m_objects;
  std::unique_ptr<mx::sound::sound_backend_cai> m_sound;
  std::unique_ptr<mx::engine::flight_session_cai> m_flight;
  std::unique_ptr<mx::generate::generated_session_cai> m_generate;        // build 85
  std::unique_ptr<mx::generate::overpass_server_tester_cai> m_overpass_tester;
  bool m_mission_ended{ false };   // build 91: the mission was over last frame   // build 88: Settings > Generate "Test"
  std::optional<mx::generate::scenario_data>          m_generate_data;   // build 85: assets/templates/medevac.json (102 fix19)
  std::unique_ptr<mx::ui::flight_panel_cai>     m_flight_panel;
  std::unique_ptr<mx::ui::xp_window_cai>        m_flight_window;
  std::unique_ptr<mx::ui::inspector_panel_cai>  m_inspector_panel;
  std::unique_ptr<mx::ui::xp_window_cai>        m_inspector_window;
  std::unique_ptr<mx::objects::object_browser_cai>   m_object_browser;
  std::unique_ptr<mx::ui::object_browser_panel_cai>  m_object_browser_panel;
  std::unique_ptr<mx::ui::xp_window_cai>             m_object_browser_window;
  std::unique_ptr<mx::objects::preview_service_cai>  m_preview_service;
  std::unique_ptr<mx::db::xp_db_service_cai>          m_db_service;
  std::unique_ptr<mx::map::world_data_loader_cai>     m_world_loader;
  std::unique_ptr<mx::mission::io::random_pack_keeper_cai> m_random_pack;
  std::unique_ptr<mx::ui::map_panel_cai>              m_map_panel;
  std::unique_ptr<mx::ui::xp_window_cai>              m_map_window;
  std::unique_ptr<mx::ui::object_preview_cai>        m_inspector_preview;
  std::unique_ptr<mx::ui::object_preview_cai>        m_browser_preview;
  XPLMMenuID                                  m_menu{ nullptr };
  XPLMMenuID                                  m_windows_menu{ nullptr };   // build 80 fix1
};

// The plugin's one object, created in XPluginStart and destroyed in XPluginStop.
std::unique_ptr<plugin_app_cai> g_app;

} // namespace


// Names the plugin and starts it.
PLUGIN_API int XPluginStart(char* out_name, char* out_sig, char* out_desc)
{
  try
  {
    copy_out_cai(out_name, k_plugin_name);
    copy_out_cai(out_sig, k_plugin_sig);
    copy_out_cai(out_desc, fmt::format("Mission-X{}: {}", mx::info::stage_suffix_cai(), k_plugin_desc).c_str());   // 102 fix21
    XPLMEnableFeature("XPLM_USE_NATIVE_PATHS", 1);   // UTF-8 paths on all platforms

    g_app = std::make_unique<plugin_app_cai>();
    return g_app->start_cai() ? 1 : 0;
  }
  catch (const std::exception& ex)
  {
    XPLMDebugString((std::string("missionx_v4: start: failed: ") + ex.what() + "\n").c_str());
    return 0;
  }
  catch (...)
  {
    XPLMDebugString("missionx_v4: start: failed with an unknown error\n");
    return 0;
  }
}

// Stops the plugin.
PLUGIN_API void XPluginStop(void)
{
  try
  {
    if (g_app)
      g_app->stop_cai();
    g_app.reset();
  }
  catch (...)
  {
  }
}

// Enables the plugin.
PLUGIN_API int XPluginEnable(void)
{
  try
  {
    return g_app && g_app->enable_cai() ? 1 : 0;
  }
  catch (const std::exception& ex)
  {
    LOG_ERROR("enable: failed: {}", ex.what());
    return 0;
  }
  catch (...)
  {
    return 0;
  }
}

// Disables the plugin.
PLUGIN_API void XPluginDisable(void)
{
  try
  {
    if (g_app)
      g_app->disable_cai();
  }
  catch (...)
  {
  }
}

// No messages handled yet.
PLUGIN_API void XPluginReceiveMessage(XPLMPluginID /*from*/, int message, void* param)
{
  try
  {
    // a new plane (the user's plane, index 0): datarefs of the old one may be gone
    if (g_app && message == XPLM_MSG_PLANE_LOADED && reinterpret_cast<intptr_t>(param) == 0)
      g_app->plane_loaded_cai();
    // new scenery area: the local coordinates moved, place the 3D objects again
    if (g_app && message == XPLM_MSG_SCENERY_LOADED)
      g_app->scenery_loaded_cai();
  }
  catch (const std::exception& ex)
  {
    LOG_ERROR("receive message: {}", ex.what());
  }
}
