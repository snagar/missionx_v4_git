// =====================================================================================
// tools/template_check/main.cpp
// Developer: Snagar.Dev
//
// Role:
//   Build 102 fix20: missionx_template_check, the designer's tool to test a template
//   (assets/templates/*.json, or a mission pack's template.json):
//     1. the JSON check, 2. the 3D objects in X-Plane's library, 3. scene sets drawn as circles.
//   With a window (GLFW + OpenGL 3, built with the test app) or on the command line:
//     missionx_template_check --validate <file> [--xplane <folder>]
//   prints the issues (and the objects, with an X-Plane folder) and ends with 1 on any error.
//   The window remembers the X-Plane folder and the file in missionx_template_check.json next
//   to the program.
// =====================================================================================

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

#include "core/generate/template_check.hpp"
#include "core/info.hpp"
#include "core/util/utf8_path.hpp"

#if defined(MX_TEMPLATE_CHECK_GUI)
#  include <GLFW/glfw3.h>
#  include <imgui.h>
#  include <imgui_impl_glfw.h>
#  include <imgui_impl_opengl3.h>
#  include "ui/tools/template_check_panel.hpp"
#endif

namespace
{

constexpr int k_exit_ok     = 0;
constexpr int k_exit_errors = 1;
constexpr int k_exit_usage  = 2;

void usage_cai()
{
  std::printf("missionx_template_check (Mission-X %s)\n"
              "  missionx_template_check                                   the window\n"
              "  missionx_template_check --validate <file> [--xplane <folder>]\n"
              "      the JSON check; with an X-Plane folder (or one found on this computer) the 3D objects too.\n"
              "      Ends with 1 when there is an error.\n",
              mx::info::version_text_cai().c_str());
}

int validate_cai(const std::string& file, std::string xplane)
{
  namespace mg     = mx::generate;
  const auto check = mg::check_template_file_cai(mx::util::from_utf8_cai(file));
  std::printf("== JSON check: %s\n", file.c_str());
  for (const auto& issue : check.issues)
    std::printf("  %-7s %s\n", mg::issue_level_text_cai(issue.level), issue.text.c_str());
  int errors = check.count_cai(mg::issue_level::error);
  std::printf("  %d errors, %d warnings\n", errors, check.count_cai(mg::issue_level::warning));

  if (xplane.empty())
    if (const auto found = mg::xplane_installs_cai(); !found.empty())
      xplane = mx::util::to_utf8_cai(found.front());
  if (!check.data || xplane.empty())
  {
    if (xplane.empty())
      std::printf("== 3D objects: skipped (no X-Plane folder: --xplane <folder>)\n");
    return errors > 0 ? k_exit_errors : k_exit_ok;
  }
  if (!mg::is_xplane_folder_cai(mx::util::from_utf8_cai(xplane)))
  {
    std::printf("== 3D objects: %s is not an X-Plane folder\n", xplane.c_str());
    return k_exit_errors;
  }
  const auto library = mg::build_library_cai(mx::util::from_utf8_cai(xplane));
  std::printf("== 3D objects: %s (%zu packs, %zu object paths)\n", xplane.c_str(), library.packs_read.size(), library.paths.size());
  for (const auto& pool : mg::objects_report_cai(*check.data, library))
  {
    std::printf("  %-28s %d / %zu%s\n", pool.pool.c_str(), pool.found, pool.files.size(), pool.used ? "" : "  (not used)");
    for (const auto& line : pool.files)
      if (line.status.state != mg::object_state::found)
        std::printf("      %-34s %s\n", mg::object_state_text_cai(line.status.state), line.file.c_str());
    if (pool.found == 0 && pool.used)
      ++errors;   // Generate would place nothing from it
  }
  return errors > 0 ? k_exit_errors : k_exit_ok;
}

#if defined(MX_TEMPLATE_CHECK_GUI)
constexpr int   k_window_w        = 1400;
constexpr int   k_window_h        = 900;
constexpr float k_clear_grey      = 0.12f;

constexpr float k_font_px         = 17.0f;

int window_cai(const std::filesystem::path& program_folder, const std::filesystem::path& settings_file)
{
  if (!glfwInit())
  {
    std::fprintf(stderr, "template check: glfwInit failed (use --validate on a computer without a screen)\n");
    return k_exit_usage;
  }
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#  ifdef __APPLE__
  glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#  endif
  const std::string title  = "Mission-X template check  -  " + mx::info::version_text_cai();
  GLFWwindow*       window = glfwCreateWindow(k_window_w, k_window_h, title.c_str(), nullptr, nullptr);
  if (window == nullptr)
  {
    glfwTerminate();
    return k_exit_usage;
  }
  glfwMakeContextCurrent(window);
  glfwSwapInterval(1);
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  ImGui::GetIO().IniFilename = nullptr;
  ImGui::StyleColorsDark();
  // Noto Sans when it is next to the program (as the test app's assets) or in the sources, else ImGui's own
  for (const auto& font : { program_folder / "assets" / "fonts" / "NotoSans-Regular.ttf",
                            std::filesystem::path(MX_SOURCE_DIR) / "libs" / "fonts" / "NotoSans-Regular.ttf" })
  {
    std::error_code error;
    if (std::filesystem::is_regular_file(font, error))
    {
      ImGui::GetIO().Fonts->AddFontFromFileTTF(mx::util::to_utf8_cai(font).c_str(), k_font_px);
      break;
    }
  }
  ImGui_ImplGlfw_InitForOpenGL(window, true);
  ImGui_ImplOpenGL3_Init("#version 330");
  {
    mx::ui::template_check_panel_cai panel(settings_file);
    while (!glfwWindowShouldClose(window))
    {
      glfwPollEvents();
      ImGui_ImplOpenGL3_NewFrame();
      ImGui_ImplGlfw_NewFrame();
      ImGui::NewFrame();
      const ImGuiViewport* view = ImGui::GetMainViewport();
      ImGui::SetNextWindowPos(view->WorkPos);
      ImGui::SetNextWindowSize(view->WorkSize);
      ImGui::Begin("##template_check", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
      panel.ui_draw_cai();
      ImGui::End();
      ImGui::Render();
      int width = 0, height = 0;
      glfwGetFramebufferSize(window, &width, &height);
      glViewport(0, 0, width, height);
      glClearColor(k_clear_grey, k_clear_grey, k_clear_grey, 1.0f);
      glClear(GL_COLOR_BUFFER_BIT);
      ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
      glfwSwapBuffers(window);
    }
  }
  ImGui_ImplOpenGL3_Shutdown();
  ImGui_ImplGlfw_Shutdown();
  ImGui::DestroyContext();
  glfwDestroyWindow(window);
  glfwTerminate();
  return k_exit_ok;
}
#endif

} // namespace

int main(int argc, char** argv)
{
  std::string file;
  std::string xplane;
  bool        validate = false;
  for (int i = 1; i < argc; ++i)
  {
    const std::string arg = argv[i];
    if (arg == "--validate" && i + 1 < argc)
    {
      validate = true;
      file     = argv[++i];
    }
    else if (arg == "--xplane" && i + 1 < argc)
      xplane = argv[++i];
    else
    {
      usage_cai();
      return arg == "--help" || arg == "-h" ? k_exit_ok : k_exit_usage;
    }
  }
  if (validate)
    return validate_cai(file, xplane);
#if defined(MX_TEMPLATE_CHECK_GUI)
  // the settings next to the program (else in the current folder)
  std::error_code error;
  auto            folder = std::filesystem::weakly_canonical(std::filesystem::path(argv[0]), error).parent_path();
  if (error || folder.empty())
    folder = std::filesystem::current_path();
  return window_cai(folder, folder / mx::ui::k_template_check_settings_file);
#else
  std::printf("This build has no window (it was built without the test app). Use --validate.\n\n");
  usage_cai();
  return k_exit_usage;
#endif
}
