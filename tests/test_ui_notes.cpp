// =====================================================================================
// tests/test_ui_notes.cpp
// Developer: Snagar.Dev
//
// Role:
//   Build 79: the Notes card: one host at a time, the views per host, saved to its file, and
//   the card's size and place inside the host window. The VR dead zone of the map.
// =====================================================================================

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <sstream>

#include "core/settings/settings.hpp"
#include "ui_harness.hpp"
#include "ui/common/notes_panel.hpp"
#include "ui/common/widgets.hpp"
#include "ui/common/world_map_view.hpp"

namespace
{
std::string read_file_cai(const std::filesystem::path& file)
{
  std::ifstream     in(file, std::ios::binary);
  std::stringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}
} // namespace

TEST_CASE("notes: views per host, one host at a time, saved on close (build 79)")
{
  using mx::ui::notes_view;
  const auto views = mx::ui::parse_notes_views_cai("designer_outline=both;map=preview;bad;user=nothing");
  CHECK(views.size() == 2);
  CHECK(views.at("map") == notes_view::preview);
  CHECK(mx::ui::notes_views_text_cai(views) == "designer_outline=both;map=preview");

  const auto file = std::filesystem::temp_directory_path() / "missionx_v4_notes_test.md";
  std::filesystem::remove(file);
  mx::settings::settings_data settings;
  mx::ui::notes_panel_cai     notes;
  notes.set_file_cai(file);
  notes.set_settings_cai(&settings);

  // the first view: Both (Preview in VR); a choice is kept per host
  CHECK(notes.view_cai("map") == notes_view::both);
  notes.set_view_cai("map", notes_view::preview);
  CHECK(notes.view_cai("map") == notes_view::preview);
  CHECK(notes.view_cai("user") == notes_view::both);
  CHECK(settings.notes_views == "map=preview");

  // one host at a time
  notes.toggle_in_cai("map");
  CHECK(notes.is_open_in_cai("map"));
  notes.toggle_in_cai("user");
  CHECK(notes.is_open_in_cai("user"));
  CHECK_FALSE(notes.is_open_in_cai("map"));
  CHECK(notes.text_cai() == mx::ui::k_notes_first_text);   // no file yet: the starting text

  // drawn inside the host, kept inside it; closed = saved
  std::optional<std::pair<ImVec2, ImVec2>> rect;
  mx::test::ui_harness_cai ui([&] {
    ImGui::SetNextWindowPos(ImVec2(100.0f, 100.0f));
    ImGui::SetNextWindowSize(ImVec2(900.0f, 600.0f));
    ImGui::Begin("host");
    // build 79 fix1: content before the card (the host's cursor is past its content: ImGui's
    // "SetCursorPos extends the window" check at End() asserted in X-Plane)
    for (int line = 0; line < 3; ++line)
      ImGui::TextUnformatted("host content");
    rect = notes.ui_card_cai("user");
    ImGui::End();
  });
  ui.frames(3);
  REQUIRE(rect.has_value());
  CHECK(rect->first.x >= 100.0f);
  CHECK(rect->first.y >= 100.0f);
  CHECK(rect->second.x <= 1000.0f + 1.0f);
  CHECK(rect->second.y <= 700.0f + 1.0f);
  notes.toggle_in_cai("user");   // close
  CHECK(notes.owner_cai().empty());
  CHECK(notes.last_owner_cai() == "user");
  CHECK_FALSE(notes.is_dirty_cai());
  CHECK_FALSE(std::filesystem::exists(file));   // nothing typed: nothing to save
  notes.save_if_dirty_cai();
  CHECK(read_file_cai(file).empty());
  std::filesystem::remove(file);
}

TEST_CASE("map: the press dead zone is larger in VR (build 79)")
{
  mx::test::ui_harness_cai ui([] {});
  ui.frames(1);
  mx::ui::set_ui_in_vr_cai(false);
  CHECK(mx::ui::map_press_dead_zone_px_cai() == doctest::Approx(mx::ui::k_map_long_press_move_px));
  mx::ui::set_ui_in_vr_cai(true);
  CHECK(mx::ui::map_press_dead_zone_px_cai() >= mx::ui::k_map_vr_dead_zone_px);
  mx::ui::set_ui_in_vr_cai(false);
}

TEST_CASE("notes: the preview draws headings and bold text (build 79 fix2)")
{
  // fix2: without a bold font, "# Notes" and "**Bold**" drew nothing (X-Plane screenshot)
  mx::ui::notes_panel_cai notes;
  std::string             text;
  int                     indices = 0;
  mx::test::ui_harness_cai ui([&] {
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(600.0f, 400.0f));
    ImGui::Begin("preview");
    const int before = ImGui::GetWindowDrawList()->IdxBuffer.Size;
    notes.ui_markdown_cai(text);
    indices = ImGui::GetWindowDrawList()->IdxBuffer.Size - before;
    ImGui::End();
  });
  text = "plain";
  ui.frames(2);
  const int plain = indices;
  CHECK(plain > 0);
  text = "# Notes";
  ui.frames(2);
  CHECK(indices > plain);   // the heading's letters (plus its line), not only a line
  text = "**Bold**";
  ui.frames(2);
  CHECK(indices > 0);
}
