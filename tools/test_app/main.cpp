// =====================================================================================
// tools/test_app/main.cpp
// Developer: Snagar.Dev
//
// Role:
//   The standalone GUI test program (missionx_test_app): ImGui in a GLFW window, with
//   no X-Plane. For now it loads one mission file and shows the load report, as a first
//   check that core/ and ImGui work together outside X-Plane. Screens from ui/ will be
//   hosted here later.
//
// Functions:
//   main()             - creates the window and runs the frame loop.
//   ui_report_cai()    - draws the load report as a table.
//
// Flow:
//   main -> glfw + ImGui setup -> load schema + mission -> loop { ui_report_cai() }
//   Run: missionx_test_app [mission.json]   (default: examples/random.json)
// =====================================================================================

#include <cstdio>
#include <string>

#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include "core/mission/io/mission_io.hpp"
#include "core/util/utf8_path.hpp"

namespace
{

// Draws the load report as a table: severity, JSON path, text.
void ui_report_cai(const std::string& file, const mx::mission::io::load_result& res)
{
  ImGui::Text("File: %s", file.c_str());
  ImGui::Text("Errors: %zu   Warnings: %zu", res.report.error_count(), res.report.warning_count());
  ImGui::Text("Legs: %zu", res.data.flight_plan.legs.size());
  ImGui::Separator();

  if (ImGui::BeginTable("report", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable))
  {
    ImGui::TableSetupColumn("Level", ImGuiTableColumnFlags_WidthFixed, 70.0f);
    ImGui::TableSetupColumn("Path", ImGuiTableColumnFlags_WidthFixed, 280.0f);
    ImGui::TableSetupColumn("Text");
    ImGui::TableHeadersRow();
    for (const auto& r : res.report.results)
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

} // namespace


// Creates the window and runs the frame loop.
int main(int argc, char** argv)
{
  // step 1: load the schema and the mission
  const std::string file = argc > 1 ? argv[1] : std::string(MX_SOURCE_DIR) + "/examples/random.json";

  mx::mission::io::schema_checker_cai checker;
  mx::mission::io::load_report        schema_report;
  checker.load_cai(mx::util::from_utf8_cai(std::string(MX_SOURCE_DIR) + "/schema/mission.schema.json"), schema_report);
  const auto result = mx::mission::io::load_mission_cai(mx::util::from_utf8_cai(file), checker);

  // step 2: window and OpenGL 3.3 context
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

  // step 3: ImGui
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGui::StyleColorsDark();
  ImGui_ImplGlfw_InitForOpenGL(window, true);
  ImGui_ImplOpenGL3_Init("#version 330");

  // step 4: frame loop
  while (!glfwWindowShouldClose(window))
  {
    glfwPollEvents();
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();

    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
    ImGui::Begin("Mission load report", nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse);
    ImGui::Text("Schema: %s", checker.source_cai().c_str());
    ui_report_cai(file, result);
    ImGui::End();

    ImGui::Render();
    int width  = 0;
    int height = 0;
    glfwGetFramebufferSize(window, &width, &height);
    glViewport(0, 0, width, height);
    glClearColor(0.1f, 0.1f, 0.12f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    glfwSwapBuffers(window);
  }

  // step 5: clean up
  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplGlfw_Shutdown();
  ImGui::DestroyContext();
  glfwDestroyWindow(window);
  glfwTerminate();
  return 0;
}
