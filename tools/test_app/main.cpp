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
#include <filesystem>
#include <memory>
#include <map>
#include <cstdio>
#include <string>

#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include "core/info.hpp"
#include "core/mission/io/mission_io.hpp"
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
#include "ui/user/user_panel.hpp"
#include "core/db/xp_db_service.hpp"
#include "core/db/xp_sources.hpp"
#include "core/sim/fake/fake_objects.hpp"
#include "fake_sim_panel.hpp"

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
int main(int argc, char** argv)
{
  // step 1: the schema and the mission
  const std::string file = argc > 1 ? argv[1] : std::string(MX_SOURCE_DIR) + "/examples/random.json";
  mx::mission::io::schema_checker_cai checker;
  mx::mission::io::load_report        schema_report;
  checker.load_cai(mx::util::from_utf8_cai(std::string(MX_SOURCE_DIR) + "/schema/mission.schema.json"), schema_report);
  report_panel_cai report(file, checker.source_cai(), mx::mission::io::load_mission_cai(mx::util::from_utf8_cai(file), checker));

  // step 2: the settings (window positions and units, like in X-Plane)
  mx::settings::settings_data settings;
  std::string                 error;
  if (!settings.load_cai("missionx_test_app.json", error))
    std::fprintf(stderr, "test app: %s\n", error.c_str());
  mx::settings::apply_log_cai(settings);   // the log level and trace categories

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
  GLFWwindow*       window       = glfwCreateWindow(1280, 720, window_title.c_str(), nullptr, nullptr);
  if (window == nullptr)
  {
    std::fprintf(stderr, "test app: cannot create the window\n");
    glfwTerminate();
    return 1;
  }
  glfwMakeContextCurrent(window);
  glfwSwapInterval(1);

  // step 4: ImGui, the Mission-X style, fonts, clipboard
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGui::GetIO().IniFilename = nullptr;
  mx::ui::theme::apply_base_style_cai(settings.text_size);
  const std::string fonts = mx::ui::fonts::load_fonts_cai(*ImGui::GetIO().Fonts,
                                                          mx::util::from_utf8_cai(std::string(MX_SOURCE_DIR) + "/libs/fonts"), {});
  std::printf("test app: fonts: %s\n", fonts.c_str());
  ImGui_ImplGlfw_InitForOpenGL(window, true);
  ImGui_ImplOpenGL3_Init("#version 330");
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
  if (const char* root = std::getenv("MX_XPLANE_ROOT"); root != nullptr && *root != '\0')
    object_browser.set_root_cai(mx::util::from_utf8_cai(root));
  mx::ui::object_browser_panel_cai  object_browser_panel(designer, object_browser);

  // the 3D object preview (step 14b-1): virtual paths through the library.txt files of
  // MX_XPLANE_ROOT, read once on the worker thread (the test app has no X-Plane library)
  std::filesystem::path preview_root;
  if (const char* root = std::getenv("MX_XPLANE_ROOT"); root != nullptr && *root != '\0')
    preview_root = mx::util::from_utf8_cai(root);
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
  mx::ui::user_panel_cai         user(settings, flight, sim, checker, &sim, mx::util::from_utf8_cai(std::string(MX_SOURCE_DIR) + "/examples"));
  user.set_checkpoints_cai("missionx_test_saves", nullptr);
  // the shared Settings window (FIXES M3)
  mx::ui::settings_panel_cai settings_panel(settings, mx::util::from_utf8_cai(std::string(MX_SOURCE_DIR) + "/examples"));
  settings_panel.on_missions_folder_changed = [&user] { user.reload_missions_cai(); };
  // build 26: a page inside the Missions window and the Designer's outline (no window)
  user.set_settings_page_cai(&settings_panel);
  outline.set_settings_page_cai(&settings_panel);
  // DB1b: the airport database from MX_XPLANE_ROOT (X-Plane 12 when it has Global Scenery/
  // Global Airports, else 11), written to missionx_test_db/missionx.db. Lets the build be
  // timed outside X-Plane.
  std::unique_ptr<mx::db::xp_db_service_cai> db_service;
  if (!preview_root.empty())
  {
    std::error_code db_ec;
    const int       xp_major = std::filesystem::exists(mx::db::xp12_global_apt_dat_cai(preview_root), db_ec) ? 12 : 11;
    db_service = std::make_unique<mx::db::xp_db_service_cai>(std::filesystem::path("missionx_test_db") / mx::db::k_db_file_name, preview_root, xp_major);
    db_service->start_cai(false);
    settings_panel.set_database_cai(db_service.get());
    user.set_database_cai(db_service.get());
    designer.database = db_service.get();
  }
  mx::ui::flight_panel_cai       flight_panel(flight);
  flight_panel.set_checkpoints_cai("missionx_test_saves", nullptr);
  designer.set_flight_cai(&flight);
  // the 2D map cues (step 15): the same shapes the plugin draws on X-Plane's map
  mx::map::map_cue_source_cai map_cues(settings);
  mx::ui::map_cues_panel_cai  map_cues_panel(map_cues, settings, sim);
  // step M1a-1: the world map from <source>/assets/world/world.bin
  mx::map::world_data_loader_cai world_loader;
  {
    // the repository keeps it at assets/world/world.bin (or assets/world.bin)
    auto world_file = mx::util::from_utf8_cai(std::string(MX_SOURCE_DIR) + "/assets/world/world.bin");
    std::error_code world_ec;
    if (!std::filesystem::exists(world_file, world_ec))
      world_file = mx::util::from_utf8_cai(std::string(MX_SOURCE_DIR) + "/assets/world.bin");
    world_loader.start_cai(world_file);
  }
  mx::ui::map_panel_cai map_panel(world_loader, &designer, &sim);

  // the windows: only the Designer outline opens at first; the others from its "Windows"
  // button (FIXES D2, D3). Each one remembers whether it was open.
  mx::ui::window_list_cai windows;
  auto lmbda_add = [&](const char* id, const char* label) {
    windows.add_cai(id, label, [&settings, id] { return settings.window_cai(id).open; },
                    [&settings, id](bool open) { settings.window_cai(id).open = open; });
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

  // a panel is drawn only while it is open
  auto lmbda_host = [&](mx::ui::panel_cai& panel) {
    auto& g = settings.window_cai(panel.id_cai());
    if (g.open)
      mx::ui::ui_host_panel_cai(panel, g, settings.text_size);
  };

  // step 5: frame loop
  while (!glfwWindowShouldClose(window))
  {
    glfwPollEvents();
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();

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
    flight.update_cai();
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
    if (flight.runner_cai() != nullptr)
      mx::ui::ui_host_panel_cai(flight_panel, settings.window_cai(flight_panel.id_cai()), settings.text_size);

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

  // step 6: unsaved Designer changes to the recovery folder, save the settings, clean up
  designer.save_recovery_cai();
  if (!settings.save_cai(error))
    std::fprintf(stderr, "test app: %s\n", error.c_str());
  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplGlfw_Shutdown();
  ImGui::DestroyContext();
  glfwDestroyWindow(window);
  glfwTerminate();
  return 0;
}
