// =====================================================================================
// tests/test_ui_template_check.cpp
// Developer: Snagar.Dev
//
// Build 102 fix20: the template check tool's window, run in the UI harness: a fake X-Plane
// with most of the Medevac template's objects, the three pages, the 4 sets, a hover over an
// object, and the remembered folder and file. With MX_UI_SNAPSHOT_DIR set, each page is saved
// as a picture (to look at).
// =====================================================================================

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <set>

#include <imgui_internal.h>

#include "ui/tools/template_check_panel.hpp"
#include "ui_harness.hpp"
#include "ui_snapshot.hpp"

namespace
{

constexpr int k_missing_every = 4;   // every 4th object file of the fake library is missing

std::filesystem::path fake_xplane_for_ui_cai(const mx::generate::scenario_data& data)
{
  const auto xp = std::filesystem::temp_directory_path() / "mx_test_ui_fake_xplane";
  std::error_code error;
  std::filesystem::remove_all(xp, error);
  std::filesystem::create_directories(xp / "Resources" / "default scenery");
  std::filesystem::create_directories(xp / "Custom Scenery" / "mx_library");
  std::ofstream(xp / "Custom Scenery" / "scenery_packs.ini") << "I\n1000 Version\nSCENERY\n\nSCENERY_PACK Custom Scenery/mx_library/\n";
  std::ofstream library(xp / "Custom Scenery" / "mx_library" / "library.txt");
  library << "A\n800\nLIBRARY\n\n";
  std::set<std::string> files;
  for (const auto& [pool, list] : data.pools)
    files.insert(list.begin(), list.end());
  int count = 0;
  for (const auto& file : files)
  {
    if (++count % k_missing_every == 0)
      continue;
    const auto real = std::filesystem::path("objects") / std::to_string(count);
    library << "EXPORT " << file << " " << real.generic_string() << ".obj\n";
    std::filesystem::create_directories(xp / "Custom Scenery" / "mx_library" / "objects");
    std::ofstream(xp / "Custom Scenery" / "mx_library" / (real.string() + ".obj")) << "obj";
  }
  return xp;
}

void snapshot_cai(const char* name)
{
  const auto dir = mx::test::snapshot_dir_cai();
  if (!dir.empty())
    CHECK(mx::test::write_snapshot_cai(std::filesystem::path(dir) / (std::string(name) + ".ppm")));
}

} // namespace

TEST_CASE("ui: the template check tool: pages, sets, hover and the remembered paths (102 fix20)")
{
  const auto template_file = std::filesystem::path(MX_SOURCE_DIR) / "assets" / "templates" / "medevac.json";
  const auto check         = mx::generate::check_template_file_cai(template_file);
  REQUIRE(check.data.has_value());
  const auto xp            = fake_xplane_for_ui_cai(*check.data);
  const auto settings_file = std::filesystem::temp_directory_path() / "mx_test_template_check.json";
  std::filesystem::remove(settings_file);

  mx::ui::template_check_panel_cai panel(settings_file);
  panel.use_xplane_folder_cai(xp.string());
  panel.load_template_cai(template_file.string());
  REQUIRE(panel.check_cai().has_value());
  CHECK(panel.check_cai()->count_cai(mx::generate::issue_level::error) == 0);
  CHECK(panel.library_cai().packs_read.size() == 1);

  mx::test::ui_harness_cai ui([&panel] {
    const ImGuiViewport* view = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(view->WorkPos);
    ImGui::SetNextWindowSize(view->WorkSize);
    ImGui::Begin("##template_check", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    panel.ui_draw_cai();
    ImGui::End();
  });
  ui.frames(3);
  snapshot_cai("template_check_1_json");

  panel.set_page_cai(mx::ui::template_check_page::objects);
  ui.frames(3);
  snapshot_cai("template_check_2_objects");

  panel.set_page_cai(mx::ui::template_check_page::sets);
  ui.frames(3);
  // the 4 sets are made when the page opens; each has objects, and each its own seed
  std::set<unsigned int> seeds;
  for (const auto& set : panel.sets_cai())
  {
    CHECK_FALSE(set.objects.empty());
    CHECK_FALSE(set.scene_name.empty());
    seeds.insert(set.seed);
    for (const auto& object : set.objects)   // as in X-Plane: never a missing file
      CHECK(mx::generate::object_status_cai(panel.library_cai(), object.file).state == mx::generate::object_state::found);
  }
  CHECK(seeds.size() == mx::ui::k_template_check_sets);
  snapshot_cai("template_check_3_sets");

  // the mouse over the first set's first object: its tooltip
  const auto& first = panel.sets_cai()[0];
  REQUIRE_FALSE(first.objects.empty());
  const auto at = panel.object_screen_cai(0, 0);
  REQUIRE(at.has_value());
  ui.move(*at);
  ui.frames(2);
  bool tooltip = false;
  for (ImGuiWindow* window : ImGui::GetCurrentContext()->Windows)
    tooltip = tooltip || ((window->Flags & ImGuiWindowFlags_Tooltip) != 0 && window->Active);
  CHECK(tooltip);
  snapshot_cai("template_check_4_hover");

  panel.make_sets_cai();   // "Make 4 new sets": new seeds
  std::set<unsigned int> new_seeds;
  for (const auto& set : panel.sets_cai())
    new_seeds.insert(set.seed);
  CHECK(new_seeds != seeds);
  ui.frames(2);

  // the folder and the file are remembered for the next start
  const auto remembered = mx::ui::load_tool_settings_cai(settings_file);
  CHECK(remembered.xplane_folder == xp.string());
  CHECK(remembered.template_file == template_file.string());
  mx::ui::template_check_panel_cai again(settings_file);
  CHECK(again.check_cai().has_value());
  CHECK(again.library_cai().packs_read.size() == 1);
}
