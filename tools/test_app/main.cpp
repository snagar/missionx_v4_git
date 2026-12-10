// =====================================================================================
// tools/test_app/main.cpp
// Developer: Snagar.Dev
//
// Role:
//   The standalone GUI test program (missionx_test_app): ImGui in a GLFW window, with
//   no X-Plane. It hosts the same screens as the plugin (through ui/common/test_host),
//   with the fake sim: the UI check screen, a mission load report, the Designer (outline,
//   tools) and the Fake sim window that moves the plane and the camera.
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

#include <cstdio>
#include <string>

#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include "core/mission/io/mission_io.hpp"
#include "core/settings/settings.hpp"
#include "core/util/utf8_path.hpp"
#include "ui/common/clipboard.hpp"
#include "ui/common/fonts.hpp"
#include "ui/common/test_host.hpp"
#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"
#include "ui/ui_check/ui_check_panel.hpp"
#include "ui/designer/capture_toolbar.hpp"
#include "ui/designer/designer_session.hpp"
#include "ui/designer/inspector_panel.hpp"
#include "ui/designer/outline_panel.hpp"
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
  GLFWwindow* window = glfwCreateWindow(1280, 720, "Mission-X test app", nullptr, nullptr);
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
  mx::ui::theme::apply_base_style_cai(settings.large_text);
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
  mx::ui::capture_toolbar_cai    toolbar(designer);
  mx::ui::inspector_panel_cai    inspector(designer);

  // step 5: frame loop
  while (!glfwWindowShouldClose(window))
  {
    glfwPollEvents();
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();

    mx::ui::theme::apply_text_size_cai(settings.large_text);
    mx::ui::ui_host_panel_cai(ui_check, settings.window_cai(ui_check.id_cai()), settings.large_text);
    mx::ui::ui_host_panel_cai(report, settings.window_cai(report.id_cai()), settings.large_text);
    mx::ui::ui_host_panel_cai(fake_sim_panel, settings.window_cai(fake_sim_panel.id_cai()), settings.large_text);
    mx::ui::ui_host_panel_cai(outline, settings.window_cai(outline.id_cai()), settings.large_text);
    mx::ui::ui_host_panel_cai(toolbar, settings.window_cai(toolbar.id_cai()), settings.large_text);
    mx::ui::ui_host_panel_cai(inspector, settings.window_cai(inspector.id_cai()), settings.large_text);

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
