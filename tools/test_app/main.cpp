// =====================================================================================
// tools/test_app/main.cpp
// Developer: Snagar.Dev
//
// Role:
//   The standalone GUI test program (missionx_test_app): ImGui in a GLFW window, with
//   no X-Plane. It hosts the same screens as the plugin (through ui/common/test_host),
//   with the fake sim. Only the Designer outline opens at first; its "Windows" button
//   opens the Inspector, Missions, UI check, the load report and the Fake sim window
//   (which moves the plane and the camera). Each window remembers if it was open.
//
// Functions:
//   main()                  - creates the window and runs the frame loop.
//   report_panel_cai        - a panel that shows the load report of one mission file.
//
// Flow:
//   main -> glfw + ImGui setup -> fonts -> settings -> loop { host each panel }
//   Run: missionx_test_app [mission.json]   (default: examples/random.json)
//   Settings: missionx_test_app.json in the current folder (window positions, units).
// =====================================================================================

#include <cstdlib>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>
#if defined(_WIN32)
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#endif
#include <memory>
#include <map>
#include <cstdio>
#include <string>

#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include "core/activation/activation.hpp"
#include "core/info.hpp"
#include "core/mission/io/mission_io.hpp"
#include "core/mission/io/random_pack.hpp"
#include "core/settings/settings.hpp"
#include "core/util/utf8_path.hpp"
#include "ui/common/clipboard.hpp"
#include "ui/common/fonts.hpp"
#include "ui/common/test_host.hpp"
#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"
#include "ui/ui_check/ui_check_panel.hpp"
#include "ui/common/window_list.hpp"
#include "ui/designer/designer_session.hpp"
#include "ui/designer/inspector_panel.hpp"
#include "ui/designer/map_panel.hpp"
#include "ui/designer/object_browser_panel.hpp"
#include "ui/designer/map_cues_panel.hpp"
#include "ui/common/settings_panel.hpp"
#include "core/map/map_cue_source.hpp"
#include "ui/common/object_preview.hpp"
#include "core/objects/preview_service.hpp"
#include "core/objects/object_browser.hpp"
#include "ui/designer/outline_panel.hpp"
#include "ui/flight/flight_panel.hpp"
#include "core/generate/generated_session.hpp"
#include "core/generate/osm_db_source.hpp"
#include "core/generate/overpass_source.hpp"
#include "core/generate/overpass_servers.hpp"
#include "core/generate/safe_spot.hpp"
#include "core/generate/place_source.hpp"
#include "core/generate/scenario_data.hpp"
#include "core/util/status_board.hpp"
#include "ui/user/user_panel.hpp"
#include "core/db/xp_db_service.hpp"
#include "core/db/xp_sources.hpp"
#include "core/sim/fake/fake_objects.hpp"
#include "core/log/log.hpp"
#include "core/util/assets.hpp"
#include "core/util/http.hpp"
#include "fake_sim_panel.hpp"
#include "ui/user/flight_plan_page.hpp"
#include "ui/user/flight_plan_wiring.hpp"
#include "test_app_paths.hpp"

#include <misc/cpp/imgui_stdlib.h>

namespace
{

// report_panel_cai
// Role: shows the load report of one mission file as a table.
class report_panel_cai : public mx::ui::panel_cai
{
public:
  // Keeps the file name, the schema source and the load result to show.
  report_panel_cai(std::string file, std::string schema, mx::mission::io::load_result result)
    : m_file(std::move(file)), m_schema(std::move(schema)), m_result(std::move(result))
  {
  }

  const char* id_cai() const override { return "test_report"; }
  std::string title_cai() const override { return "Mission load report"; }
  ImVec2      default_size_cai() const override { return ImVec2(700.0f, 320.0f); }

  // Draws the report.
  void ui_draw_cai() override
  {
    ImGui::Text("Schema: %s", m_schema.c_str());
    ImGui::Text("File: %s", m_file.c_str());
    mx::ui::ui_badge_cai(std::to_string(m_result.report.error_count()).append(" errors").c_str(), mx::ui::theme::k_error);
    ImGui::SameLine();
    mx::ui::ui_badge_cai(std::to_string(m_result.report.warning_count()).append(" warnings").c_str(), mx::ui::theme::k_warn_yellow, mx::ui::theme::k_text_on_warn);
    ImGui::SameLine();
    ImGui::Text("Legs: %zu", m_result.data.flight_plan.legs.size());

    if (ImGui::BeginTable("report", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY))
    {
      ImGui::TableSetupColumn("Level", ImGuiTableColumnFlags_WidthFixed, 70.0f);
      ImGui::TableSetupColumn("Path", ImGuiTableColumnFlags_WidthFixed, 260.0f);
      ImGui::TableSetupColumn("Text");
      ImGui::TableHeadersRow();
      for (const auto& r : m_result.report.results)
      {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(r.level == mx::mission::io::severity::error ? "error" : "warning");
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(r.path.c_str());
        ImGui::TableNextColumn();
        ImGui::TextWrapped("%s", r.text.c_str());
      }
      ImGui::EndTable();
    }
  }

private:
  std::string                  m_file;
  std::string                  m_schema;
  mx::mission::io::load_result m_result;
};

} // namespace


// Creates the window and runs the frame loop.
// build 61: the main window's remembered geometry (settings "windows" entry)
constexpr const char* k_main_window_id        = "test_app_main";
constexpr int         k_main_window_default_w = 1280;
constexpr int         k_main_window_default_h = 720;
constexpr int         k_main_window_min_w     = 640;
constexpr int         k_main_window_min_h     = 400;
constexpr double      k_test_app_autosave_s   = 60.0;   // build 69: the settings are saved this often too
constexpr const char* k_test_app_log_name     = "missionx_v4_test_app";   // build 69 fix3: <plugin folder>/<this>.log

constexpr const char* k_test_app_log_folder   = "logs";   // build 70: next to the executable

// build 70: the folder of the running executable (argv[0] when the system cannot say)
std::filesystem::path executable_dir_cai(const char* argv0)
{
  std::error_code ec;
#if defined(_WIN32)
  std::wstring buffer(32768, L'\0');
  const DWORD  length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
  if (length > 0 && length < buffer.size())
    return std::filesystem::path(buffer.substr(0, length)).parent_path();
#elif defined(__APPLE__)
  std::uint32_t size = 0;
  _NSGetExecutablePath(nullptr, &size);
  std::string buffer(size, '\0');
  if (_NSGetExecutablePath(buffer.data(), &size) == 0)
    return std::filesystem::weakly_canonical(std::filesystem::path(buffer.c_str()), ec).parent_path();
#else
  const auto self = std::filesystem::read_symlink("/proc/self/exe", ec);
  if (!ec)
    return self.parent_path();
#endif
  return std::filesystem::absolute(argv0 != nullptr ? argv0 : ".", ec).parent_path();
}

// build 69 fix3: the log's mirror: warnings and errors in the terminal too
void terminal_log_sink_cai(const char* line)
{
  std::fprintf(stderr, "%s\n", line);
}
constexpr int         k_main_window_fill_slack_px = 80;   // fix1: this close to the work area = maximized (title bar, panels)

int main(int argc, char** argv)
{
  // step 0 (build 39): the folders, from missionx_test_paths.json next to the executable.
  // The plugin folder is laid out like the real one (CMake copies the repository's assets).
  mx::test_app::test_app_paths paths;
  paths.load_cai(argc > 0 ? argv[0] : nullptr);
  const std::filesystem::path plugin_dir = paths.plugin_dir_cai();
  std::printf("test app: plugin folder %s, X-Plane %s\n", mx::util::to_utf8_cai(plugin_dir).c_str(),
              paths.xplane_root.empty() ? "(not set)" : paths.xplane_root.c_str());
  // an asset from the plugin folder; the repository's copy when the folder lacks it
  auto lmbda_asset = [&plugin_dir](std::string_view rel, const std::string& repo_file) {
    const auto      in_plugin = mx::util::asset_path_cai(plugin_dir, rel);
    std::error_code ec;
    return std::filesystem::exists(in_plugin, ec) ? in_plugin : mx::util::from_utf8_cai(repo_file);
  };

  // step 1: the schema and the mission
  const std::string file = argc > 1 ? argv[1] : std::string(MX_SOURCE_DIR) + "/examples/random.json";
  mx::mission::io::schema_checker_cai checker;
  mx::mission::io::load_report        schema_report;
  checker.load_cai(lmbda_asset("schema/mission.schema.json", std::string(MX_SOURCE_DIR) + "/schema/mission.schema.json"), schema_report);
  report_panel_cai report(file, checker.source_cai(), mx::mission::io::load_mission_cai(mx::util::from_utf8_cai(file), checker));

  // build 69 fix3: the log file, like the plugin's (rotated, the last ones kept); warnings and
  // errors in the terminal too. The settings' level and trace categories apply (step 2).
  mx::log::set_mirror_sink_cai(terminal_log_sink_cai, true);
  mx::log::set_mirror_level_cai(mx::log::level::warning);
  mx::log::set_mirror_to_xplane_cai(true);
  mx::log::set_level_cai(mx::log::default_level_cai());
  // build 70: in <the executable's folder>/logs/
  if (mx::log::init_cai(k_test_app_log_name, executable_dir_cai(argc > 0 ? argv[0] : nullptr) / k_test_app_log_folder))
    std::printf("test app: log %s\n", mx::util::to_utf8_cai(mx::log::log_file_path_cai()).c_str());
  LOG_INFO("test app: start: {}", mx::info::version_text_cai());

  // build 69 fix1: HTTPS certificates: the bundle in assets/certs (plugin folder, else the repository's)
  {
    const auto ca = lmbda_asset(mx::util::k_http_ca_asset, std::string(MX_SOURCE_DIR) + "/assets/" + mx::util::k_http_ca_asset);
    std::printf("test app: internet certificates %s\n", mx::util::set_http_ca_file_cai(ca) ? mx::util::to_utf8_cai(ca).c_str() : "from the system");
  }
  // build 79: the Notes card (the plugin folder's assets, else the repository's)
  mx::ui::notes_cai().set_file_cai(lmbda_asset(mx::ui::k_notes_file, std::string(MX_SOURCE_DIR) + "/assets/" + mx::ui::k_notes_file));

  // step 2: the settings (window positions and units, like in X-Plane)
  mx::settings::settings_data settings;
  std::string                 error;
  if (!settings.load_cai("missionx_test_app.json", error))
    std::fprintf(stderr, "test app: %s\n", error.c_str());
  mx::settings::apply_log_cai(settings);   // the log level and trace categories
  mx::activation::open_for_tools_cai();      // build 100: the test app always has the Designer
  mx::ui::notes_cai().set_settings_cai(&settings);   // build 79: the Notes card views

  // step 3: window and OpenGL 3.3 context
  if (!glfwInit())
  {
    std::fprintf(stderr, "test app: glfwInit failed\n");
    return 1;
  }
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
  glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#endif
  // the version in the title: you see at once which build runs (FIXES D43)
  const std::string window_title = "Mission-X test app  -  " + mx::info::version_text_cai();
  // build 61: the main window opens where and as big as it was when the test app closed
  auto&             main_geo     = settings.window_cai(k_main_window_id);
  const int         main_w       = main_geo.width >= k_main_window_min_w ? main_geo.width : k_main_window_default_w;
  const int         main_h       = main_geo.height >= k_main_window_min_h ? main_geo.height : k_main_window_default_h;
  // fix1: maximized is asked for at creation (Wayland: part of the window's first state; a
  // glfwMaximizeWindow() right after creation can be ignored by the desktop)
  glfwWindowHint(GLFW_MAXIMIZED, main_geo.maximized ? GLFW_TRUE : GLFW_FALSE);
  std::fprintf(stderr, "test app: main window from the settings: %dx%d at %d,%d%s\n", main_w, main_h, main_geo.left, main_geo.top,
               main_geo.maximized ? ", maximized" : "");
  GLFWwindow*       window       = glfwCreateWindow(main_w, main_h, window_title.c_str(), nullptr, nullptr);
  if (window == nullptr)
  {
    std::fprintf(stderr, "test app: cannot create the window\n");
    glfwTerminate();
    return 1;
  }
  if (main_geo.width > 0)
  {
    // a position that is still on a monitor (a monitor may be gone since)
    int        count    = 0;
    GLFWmonitor** mons  = glfwGetMonitors(&count);
    bool       on_screen = false;
    for (int i = 0; i < count; ++i)
    {
      int mx = 0, my = 0, mw = 0, mh = 0;
      glfwGetMonitorWorkarea(mons[i], &mx, &my, &mw, &mh);
      on_screen = on_screen || (main_geo.left >= mx - 50 && main_geo.left < mx + mw - 100 && main_geo.top >= my - 50 && main_geo.top < my + mh - 100);
    }
    if (on_screen)
      glfwSetWindowPos(window, main_geo.left, main_geo.top);   // (Wayland ignores it: the compositor places windows)
  }
  glfwMakeContextCurrent(window);
  glfwSwapInterval(1);

  // step 4: ImGui, the Mission-X style, fonts, clipboard
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGui::GetIO().IniFilename = nullptr;
  mx::ui::theme::set_theme_cai(settings.theme);   // build 80
  mx::ui::theme::apply_base_style_cai(settings.text_size);
  int theme_revision = mx::ui::theme::theme_revision_cai();
  const std::string fonts = mx::ui::fonts::load_fonts_cai(*ImGui::GetIO().Fonts,
                                                          lmbda_asset("fonts/NotoSans-Regular.ttf", std::string(MX_SOURCE_DIR) + "/libs/fonts/NotoSans-Regular.ttf").parent_path(), {});
  std::printf("test app: fonts: %s\n", fonts.c_str());
  ImGui_ImplGlfw_InitForOpenGL(window, true);
  ImGui_ImplOpenGL3_Init("#version 330");
  mx::ui::use_backend_clipboard_cai(true);   // build 40: GLFW's clipboard (Wayland and X11)
  mx::ui::install_clipboard_cai();

  mx::ui::ui_check_panel_cai ui_check(settings);

  // the Designer with the fake sim; the missions folder is examples/ unless the settings say otherwise
  mx::sim::fake_sim_cai          sim;
  mx::ui::fake_sim_panel_cai     fake_sim_panel(sim);
  mx::ui::designer_session_cai   designer(settings, sim, checker, &sim, mx::util::from_utf8_cai(std::string(MX_SOURCE_DIR) + "/examples"));
  mx::ui::outline_panel_cai      outline(designer);
  mx::ui::inspector_panel_cai    inspector(designer);
  // the 3D object browser (step 14a): X-Plane's folder from MX_XPLANE_ROOT, else the window asks
  mx::objects::object_browser_cai   object_browser("missionx_test_cache/objects.json");
  if (!paths.xplane_root.empty())
    object_browser.set_root_cai(paths.xplane_root_cai());
  mx::ui::object_browser_panel_cai  object_browser_panel(designer, object_browser);

  // the 3D object preview (step 14b-1): virtual paths through the library.txt files of
  // MX_XPLANE_ROOT, read once on the worker thread (the test app has no X-Plane library)
  const std::filesystem::path preview_root = paths.xplane_root_cai();   // read at start (a change needs a restart)
  auto library_index = std::make_shared<std::map<std::string, std::filesystem::path>>();
  auto index_built   = std::make_shared<bool>(false);
  mx::objects::preview_service_cai preview_service([preview_root, library_index, index_built](const std::string& path) {
    if (!*index_built && !preview_root.empty())   // worker thread only
    {
      for (const auto& pack : mx::objects::list_packs_cai(preview_root))
        if (pack.has_library && !pack.disabled)
          for (const auto& e : mx::objects::read_library_cai(pack.folder / "library.txt"))
            library_index->emplace(e.virtual_path, pack.folder / mx::util::from_utf8_cai(e.real_file));
      *index_built = true;
    }
    const auto it = library_index->find(path);
    return it == library_index->end() ? std::filesystem::path{} : it->second;
  });
  mx::ui::object_preview_cai inspector_preview(preview_service);
  mx::ui::object_preview_cai browser_preview(preview_service);
  inspector.set_preview_cai(&inspector_preview);
  object_browser_panel.set_preview_cai(&browser_preview);
  mx::sim::fake_objects_cai      fake_objects;   // 3D objects "load" at once; the Mission window shows the count
  mx::sound::fake_sound_cai      fake_sound;     // "plays" 4 s per sound (declared before "flight": it outlives it)
  mx::engine::flight_session_cai flight(sim, &fake_objects, &sim);
  flight.set_sound_cai(&fake_sound, settings.sound_volume);
  flight.speak      = [](const std::string& text) { LOG_INFO("sound: (would read aloud) {}", text); };   // build 97: no speech here
  flight.read_aloud = [&settings] { return settings.read_messages_aloud; };
  mx::ui::user_panel_cai         user(settings, flight, sim, checker, &sim, mx::util::from_utf8_cai(std::string(MX_SOURCE_DIR) + "/examples"));
  user.set_checkpoints_cai("missionx_test_saves", nullptr);
  // the shared Settings window (FIXES M3)
  mx::ui::settings_panel_cai settings_panel(settings, mx::util::from_utf8_cai(std::string(MX_SOURCE_DIR) + "/examples"));
  // build 42 fix5: the random pack, as in the plugin: <plugin folder>/assets/random_pack.zip
  // unpacked into <missions folder>/random when a key part is missing (never overwriting).
  // The missions folder: the setting, else the repository's examples/ folder.
  auto lmbda_missions_folder = [&settings]() {
    return settings.missions_folder.empty() ? mx::util::from_utf8_cai(std::string(MX_SOURCE_DIR) + "/examples")
                                            : mx::util::from_utf8_cai(settings.missions_folder);
  };
  mx::mission::io::random_pack_keeper_cai random_pack(lmbda_asset(mx::mission::io::k_random_pack_zip,
                                                                  std::string(MX_SOURCE_DIR) + "/assets/random_pack.zip"),
                                                      lmbda_missions_folder());
  random_pack.ensure_async_cai();
  designer.before_mission_use = [&random_pack] { random_pack.ensure_async_cai(); };
  user.before_mission_use     = [&random_pack] { random_pack.ensure_async_cai(); };
  settings_panel.on_missions_folder_changed = [&user, &random_pack, lmbda_missions_folder] {
    random_pack.set_missions_folder_cai(lmbda_missions_folder());
    random_pack.ensure_async_cai();
    user.reload_missions_cai();
  };
  // build 26: a page inside the Missions window and the Designer's outline (no window)
  user.set_settings_page_cai(&settings_panel);
  outline.set_settings_page_cai(&settings_panel);
  // DB1b: the airport database from MX_XPLANE_ROOT (X-Plane 12 when it has Global Scenery/
  // Global Airports, else 11), written to <plugin folder>/db/xp_airports.db (build 39). Lets the build be
  // timed outside X-Plane.
  // build 39: <plugin folder>/db/xp_airports.db, as in X-Plane. Started again when the
  // Database tab's folders are applied.
  std::unique_ptr<mx::db::xp_db_service_cai> db_service;
  auto lmbda_start_db = [&] {
    settings_panel.set_database_cai(nullptr);
    user.set_database_cai(nullptr);
    designer.database = nullptr;
    db_service.reset();   // stops a running build first
    const auto root = paths.xplane_root_cai();
    if (root.empty())
      return;
    std::error_code db_ec;
    const int       xp_major = std::filesystem::exists(mx::db::xp12_global_apt_dat_cai(root), db_ec) ? 12 : 11;
    db_service = std::make_unique<mx::db::xp_db_service_cai>(paths.plugin_dir_cai() / mx::db::k_db_folder / mx::db::k_db_file_name, root, xp_major);
    db_service->start_cai(false);
    settings_panel.set_database_cai(db_service.get());
    user.set_database_cai(db_service.get());
    designer.database = db_service.get();
  };
  lmbda_start_db();

  // build 39: the folders, at the top of the Database tab (test app only)
  std::string edit_root   = paths.xplane_root;
  std::string edit_plugin = paths.plugin_dir;
  std::string paths_note;
  settings_panel.ui_database_extra = [&] {
    mx::ui::ui_separator_help_cai("Test app folders", nullptr, true);
    mx::ui::ui_wrapped_text_cai(("Kept in " + mx::util::to_utf8_cai(paths.file_cai())).c_str());
    const float w = ImGui::GetContentRegionAvail().x - ImGui::GetFontSize() * 8.0f;
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("X-Plane folder");
    ImGui::SameLine(ImGui::GetFontSize() * 8.0f);
    ImGui::SetNextItemWidth(w);
    ImGui::InputTextWithHint("##xp_root", "e.g. /mnt/2tlin/xp12", &edit_root);
    std::error_code ec;
    const auto      r = mx::util::from_utf8_cai(edit_root);
    if (!edit_root.empty())
    {
      const bool xp12 = std::filesystem::exists(mx::db::xp12_global_apt_dat_cai(r), ec);
      const bool xp   = std::filesystem::exists(r / "Resources", ec);
      ImGui::SameLine();
      ImGui::TextColored(xp ? mx::ui::theme::k_saved_text : mx::ui::theme::k_warn_text, "%s", xp ? (xp12 ? "X-Plane 12" : "X-Plane 11") : "not X-Plane");
    }
    if (paths.root_from_env)
      ImGui::TextColored(mx::ui::theme::k_text_dim, "MX_XPLANE_ROOT is set: it wins over this field.");
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Plugin folder");
    ImGui::SameLine(ImGui::GetFontSize() * 8.0f);
    ImGui::SetNextItemWidth(w);
    const std::string def = mx::util::to_utf8_cai(paths.exe_dir);
    ImGui::InputTextWithHint("##plugin_dir", def.c_str(), &edit_plugin);
    ImGui::TextColored(mx::ui::theme::k_text_dim, "Empty = %s. The database is <plugin folder>/db/%s.", def.c_str(), mx::db::k_db_file_name);
    const bool changed = edit_root != paths.xplane_root || edit_plugin != paths.plugin_dir;
    ImGui::BeginDisabled(!changed || (db_service && db_service->busy_cai()));
    if (mx::ui::ui_button_cai("Apply and save"))
    {
      paths.xplane_root   = edit_root;
      paths.plugin_dir    = edit_plugin;
      paths.root_from_env = false;
      paths_note          = paths.save_cai() ? "Saved. The database was opened again; restart for the 3D previews and fonts."
                                             : "Could not write " + mx::util::to_utf8_cai(paths.file_cai());
      object_browser.set_root_cai(paths.xplane_root_cai());
      lmbda_start_db();
    }
    ImGui::EndDisabled();
    if (!paths_note.empty())
    {
      ImGui::SameLine();
      ImGui::TextColored(mx::ui::theme::k_text_dim, "%s", paths_note.c_str());
    }
    ImGui::Spacing();
  };
  mx::ui::flight_panel_cai       flight_panel(flight, settings);
  flight_panel.set_checkpoints_cai("missionx_test_saves", nullptr);
  designer.set_flight_cai(&flight);
  // the 2D map cues (step 15): the same shapes the plugin draws on X-Plane's map
  mx::map::map_cue_source_cai map_cues(settings);
  mx::ui::map_cues_panel_cai  map_cues_panel(map_cues, settings, sim);
  // step M1a-1: the world map from <source>/assets/world/world.bin
  mx::map::world_data_loader_cai world_loader;
  {
    // the repository keeps it at assets/world/world.bin (or assets/world.bin)
    // build 39: <plugin folder>/assets/world/world.bin, else the repository's
    auto world_file = lmbda_asset("world/world.bin", std::string(MX_SOURCE_DIR) + "/assets/world/world.bin");
    world_loader.start_cai(world_file);
  }
  mx::ui::map_panel_cai map_panel(world_loader, &designer, &sim);
  map_panel.set_mover_cai(&sim);   // build 87: "move the plane" from the map moves the fake plane

  // the windows: only the Designer outline opens at first; the others from its "Windows"
  // button (FIXES D2, D3). Each one remembers whether it was open.
  mx::ui::window_list_cai windows;
  auto lmbda_add = [&](const char* id, const char* label) {
    windows.add_cai(id, label, [&settings, id] { return settings.window_cai(id).open; },
                    [&settings, id](bool open) { settings.window_cai(id).open = open; },
                    [&settings, id] {   // build 54: on top, with the focus
                      settings.window_cai(id).open    = true;
                      mx::ui::pending_focus_id_cai() = id;
                    });
  };
  lmbda_add(outline.id_cai(), "Designer outline");
  lmbda_add(inspector.id_cai(), "Inspector");
  lmbda_add(object_browser_panel.id_cai(), "3D object browser");
  lmbda_add(map_panel.id_cai(), "Map");
  lmbda_add(map_cues_panel.id_cai(), "Map cues (test)");
  lmbda_add(user.id_cai(), "Missions");
  lmbda_add(ui_check.id_cai(), "UI check");
  lmbda_add(report.id_cai(), "Load report");
  lmbda_add(fake_sim_panel.id_cai(), "Fake sim (plane and camera)");
  designer.set_windows_cai(&windows);
  designer.show_leg_on_map = [&](const std::string& leg_id) {   // build 32
    settings.window_cai(map_panel.id_cai()).open = true;
    map_panel.show_leg_cai(leg_id);
  };
  designer.open_map = [&] { settings.window_cai(map_panel.id_cai()).open = true; };   // build 40: "Pick on map"
  designer.show_point_on_map = [&](double lat, double lon, const std::string& label) {   // build 42
    settings.window_cai(map_panel.id_cai()).open = true;
    map_panel.show_point_cai(lat, lon, label);
  };

  // build 80: the deck (shows and hides itself) and the shell's buttons
  bool mission_ended = false;   // build 91
  bool deck_visible        = false;
  flight_panel.show_main   = [&] { settings.window_cai(user.id_cai()).open = true; };
  user.hide_window         = [&] { settings.window_cai(user.id_cai()).open = false; };   // build 90: Esc
  flight_panel.show_map    = [&] {   // build 81: the Mission-X window's Map page
    settings.window_cai(user.id_cai()).open = true;
    user.go_cai(mx::ui::user_panel_cai::nav::map);
  };
  user.draw_map = [&] { map_panel.ui_flight_draw_cai(); };   // build 81
  user.draw_flight_page_map = [&] { map_panel.ui_flight_page_draw_cai(); };   // 97 fix1
  user.set_world_loader_cai(&world_loader);   // build 95: the Result step's map
  user.show_on_map = [&](const std::vector<std::pair<double, double>>& points) { map_panel.fit_points_cai(points); };
  map_panel.back_to_flight = [&] { user.go_cai(mx::ui::user_panel_cai::nav::flight); };   // build 91
  // 103 fix2: the Flight plan page, wired as in X-Plane (ui/user/flight_plan_wiring); the X-Plane
  // FMS export goes to <X-Plane folder>/Output/FMS plans, or to Output/FMS plans here
  mx::ui::flight_plan_wiring plan_wiring;
  plan_wiring.database                = [&db_service]() -> const mx::db::xp_db_service_cai* { return db_service.get(); };
  plan_wiring.map                     = &map_panel;
  plan_wiring.sim                     = &sim;
  plan_wiring.flight                  = &flight;
  plan_wiring.settings                = &settings;
  plan_wiring.default_missions_folder = mx::util::from_utf8_cai(std::string(MX_SOURCE_DIR) + "/examples");
  plan_wiring.fms_folder              = [&paths] {
    const auto root = paths.xplane_root_cai();
    return (root.empty() ? std::filesystem::current_path() : root) / "Output" / "FMS plans";
  };
  mx::ui::flight_plan_page_cai flight_plan_page(settings, mx::ui::make_flight_plan_services_cai(plan_wiring));
  user.set_flight_plan_page_cai(&flight_plan_page);
  mx::ui::connect_plan_map_cai(map_panel, &flight_plan_page);
  flight_panel.show_notes  = [&] {   // build 87: a toggle
    mx::ui::notes_cai().toggle_in_cai(user.id_cai());
    if (mx::ui::notes_cai().is_open_in_cai(user.id_cai()))
      settings.window_cai(user.id_cai()).open = true;
  };
  flight_panel.notes_open = [&] { return mx::ui::notes_cai().is_open_in_cai(user.id_cai()); };
  user.draw_deck    = [&](bool big) { flight_panel.ui_deck_body_cai(big, true); };   // fix1: monitor and VR

  // build 86 fix1: Generate, as in the plugin: the X-Plane database, the local OSM files and
  // Overpass from the test app's plugin folder; the Medevac data from assets/templates (no
  // terrain checks: the fake sim has no scenery)
  auto gen_overpass = std::make_shared<mx::generate::overpass_source_cai>(plugin_dir / "cache" / mx::generate::k_overpass_cache_folder);
  mx::generate::place_sources gen_sources = {
    std::make_shared<mx::generate::db_place_source_cai>(plugin_dir / mx::db::k_db_folder / mx::db::k_db_file_name),
    std::make_shared<mx::generate::osm_db_source_cai>(plugin_dir / mx::db::k_db_folder / "osm"),
    gen_overpass,
  };
  // build 88: Settings > Generate (no v3 file in the test app)
  mx::generate::overpass_server_tester_cai overpass_tester(
    [](const mx::util::http_request& request) { return mx::util::http_request_cai(request); });
  settings_panel.set_overpass_cai(gen_overpass.get(), &overpass_tester, {});
  mx::generate::generated_session_cai generate(gen_sources, mx::util::status_board_instance_cai(), {}, "missionx_test_saves");
  generate.set_features_cai(mx::generate::db_airport_features_cai(plugin_dir / mx::db::k_db_folder / mx::db::k_db_file_name));   // build 89
  std::optional<mx::generate::scenario_data> gen_data;
  // fix2: custom_medevac.json first; the page's sync button reads it again
  auto lmbda_load_generate_data = [&] {
    std::string gen_error;
    const auto  data_file = mx::generate::scenario_data_file_cai(
      lmbda_asset(mx::generate::k_medevac_data_file, std::string(MX_SOURCE_DIR) + "/assets/" + mx::generate::k_medevac_data_file));
    gen_data = mx::generate::load_scenario_data_cai(data_file, gen_error);
    generate.set_scenario_data_cai(gen_data ? &*gen_data : nullptr);
    user.set_generate_cai(&generate, gen_data ? &*gen_data : nullptr);
  };
  lmbda_load_generate_data();
  user.reload_generate_data = lmbda_load_generate_data;
  flight_panel.waiting_text = [&generate] { return generate.waiting_text_cai(); };
  flight_panel.can_end_now  = [&generate, &flight] { return mx::generate::can_end_now_cai(&generate, flight.runner_cai()); };   // build 92
  flight_panel.end_now      = [&generate, &flight] { mx::generate::end_now_cai(&generate, flight.runner_cai()); };
  // build 88: the deck asks about the next leg (no good place); the answer goes back
  flight_panel.question = [&generate]() -> std::optional<mx::ui::deck_question> {
    if (!generate.offer_cai())
      return std::nullopt;
    mx::ui::deck_question asked;
    asked.text = generate.offer_cai()->text;
    for (const auto choice : generate.offer_cai()->options)
      asked.options.emplace_back(mx::generate::leg_choice_label_cai(choice));
    return asked;
  };
  flight_panel.answer = [&generate](int index) {
    if (generate.offer_cai() && index >= 0 && index < static_cast<int>(generate.offer_cai()->options.size()))
      generate.choose_cai(generate.offer_cai()->options[static_cast<std::size_t>(index)]);
  };
  user.reset_window = [&] { mx::ui::pending_reset_id_cai() = user.id_cai(); };

  settings_panel.reset_main_window = [&] { mx::ui::pending_reset_id_cai() = user.id_cai(); };
  settings_panel.on_deck_opacity_changed = [&] { flight_panel.preview_cai(); };   // 88 fix2

  // a panel is drawn only while it is open
  auto lmbda_host = [&](mx::ui::panel_cai& panel) {
    auto& g = settings.window_cai(panel.id_cai());
    if (g.open)
      mx::ui::ui_host_panel_cai(panel, g, settings.text_size);
  };

  // step 5: frame loop
  double last_autosave = 0.0;   // build 69 (ImGui time)
  while (!glfwWindowShouldClose(window))
  {
    glfwPollEvents();
    // build 61 fix1: follow the main window every frame (not only at exit): maximized, or its
    // normal size and place. A window that fills its monitor's work area counts as maximized
    // too (some Wayland desktops do not report the maximized state to GLFW).
    if (glfwGetWindowAttrib(window, GLFW_ICONIFIED) == 0)
    {
      int ww = 0, wh = 0;
      glfwGetWindowSize(window, &ww, &wh);
      bool fills = false;
      if (GLFWmonitor* mon = glfwGetPrimaryMonitor())
      {
        int ax = 0, ay = 0, aw = 0, ah = 0;
        glfwGetMonitorWorkarea(mon, &ax, &ay, &aw, &ah);
        fills = aw > 0 && ah > 0 && ww >= aw - k_main_window_fill_slack_px && wh >= ah - k_main_window_fill_slack_px;
      }
      const bool maximized = glfwGetWindowAttrib(window, GLFW_MAXIMIZED) != 0 || fills;
      if (maximized != main_geo.maximized)
        std::fprintf(stderr, "test app: main window %s\n", maximized ? "maximized" : "restored");
      main_geo.maximized = maximized;
      if (!maximized && ww >= k_main_window_min_w && wh >= k_main_window_min_h)
      {
        glfwGetWindowPos(window, &main_geo.left, &main_geo.top);
        main_geo.width  = ww;
        main_geo.height = wh;
      }
    }
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
    if (theme_revision != mx::ui::theme::theme_revision_cai())   // build 80: the theme changed
    {
      theme_revision = mx::ui::theme::theme_revision_cai();
      mx::ui::theme::apply_theme_colors_cai();
    }
    mx::ui::set_tooltip_style_cai(settings.tooltip_style);   // build 54
    mx::ui::set_tooltip_time_cai(settings.tooltip_time);     // build 77

    // the outline is the main window: always open
    settings.window_cai(outline.id_cai()).open = true;
    mx::ui::ui_host_panel_cai(outline, settings.window_cai(outline.id_cai()), settings.text_size);
    lmbda_host(inspector);
    lmbda_host(object_browser_panel);
    lmbda_host(map_panel);
    lmbda_host(ui_check);
    lmbda_host(report);
    lmbda_host(fake_sim_panel);

    // the fake sim's clock follows real time; the mission engine runs every frame
    sim.m_time_sec += ImGui::GetIO().DeltaTime;
    map_panel.run_pending_move_cai();   // 88 fix2: a move from the map, outside the drawing
    user.tick_cai();                    // 112: the start's steps ("Get ready")
    flight.update_cai();
    generate.update_cai(flight.runner_cai());   // build 86 fix1: the next leg of a generated mission
    {
      mx::map::cue_inputs in;
      in.now_sec        = ImGui::GetTime();
      // the outline is always open here: a mission from the Missions window counts as a
      // normal flight, so the pilot view (opt-in) can be checked too
      in.designer_shown = flight.runner_cai() == nullptr || flight.is_test_cai();
      if (designer.has_mission_cai())   // build 26: no mission open, no cues
        in.edited = &designer.doc_cai().mission_cai();
      in.selected_leg   = designer.doc_cai().selected_cai().leg;
      in.flight         = flight.runner_cai();
      in.flight_is_test = flight.is_test_cai();
      in.sim            = &sim;
      map_cues.update_cai(in);
    }
    lmbda_host(map_cues_panel);
    lmbda_host(user);
    if (flight.take_show_request_cai())
      deck_visible = true;
    // build 91: a mission just ended: the Mission-X window opens on its result (and the fake
    // sim pauses when the pilot opted in)
    {
      const bool finished = flight.runner_cai() != nullptr && flight.runner_cai()->is_finished_cai();
      if (finished && !mission_ended)
      {
        user.show_end_cai();
        settings.window_cai(user.id_cai()).open = true;
        if (settings.pause_at_mission_end)
          sim.set_paused_cai(true);
      }
      mission_ended = finished;
    }
    flight_panel.set_main_open_cai(settings.window_cai(user.id_cai()).open && !settings.window_cai(user.id_cai()).minimized);
    if (const auto want = flight_panel.visibility_request_cai(deck_visible))
      deck_visible = *want;
    if (deck_visible && flight.runner_cai() != nullptr)
      mx::ui::ui_host_panel_cai(flight_panel, settings.window_cai(flight_panel.id_cai()), settings.text_size);

    mx::log::flush_mirror_cai();   // build 69 fix3: other threads' warnings to the terminal

    // build 69: the settings (windows, map, plate ...) saved now and then too, so a crash
    // or a killed app loses at most k_test_app_autosave_s of changes
    if (ImGui::GetTime() - last_autosave >= k_test_app_autosave_s)
    {
      last_autosave = ImGui::GetTime();
      std::string autosave_error;
      if (!settings.save_cai(autosave_error))
        std::fprintf(stderr, "test app: autosave: %s\n", autosave_error.c_str());
    }

    ImGui::Render();
    int width  = 0;
    int height = 0;
    glfwGetFramebufferSize(window, &width, &height);
    glViewport(0, 0, width, height);
    glClearColor(0.32f, 0.34f, 0.40f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    glfwSwapBuffers(window);
  }

  std::fprintf(stderr, "test app: main window saved: %dx%d at %d,%d%s\n", main_geo.width, main_geo.height, main_geo.left, main_geo.top,
               main_geo.maximized ? ", maximized" : "");
  // step 6: unsaved Designer changes to the recovery folder, save the settings, clean up
  // build 75: internet requests in flight end at once; the stop is timed (the log)
  mx::util::set_http_stopping_cai(true);
  mx::ui::notes_cai().save_if_dirty_cai();   // build 79
  const auto stop_started = std::chrono::steady_clock::now();
  designer.before_mission_use = nullptr;   // build 42 fix5: random_pack goes before designer and user
  user.before_mission_use     = nullptr;
  designer.save_recovery_cai();
  flight_plan_page.save_current_cai();   // 103 fix2: current.json
  user.set_flight_plan_page_cai(nullptr);
  mx::ui::connect_plan_map_cai(map_panel, nullptr);
  if (!settings.save_cai(error))
    std::fprintf(stderr, "test app: %s\n", error.c_str());
  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplGlfw_Shutdown();
  ImGui::DestroyContext();
  glfwDestroyWindow(window);
  glfwTerminate();
  LOG_INFO("test app: end: the stop took {} ms (the panels close after this)",
           std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - stop_started).count());
  mx::log::shutdown_cai();   // build 69 fix3
  return 0;
}
