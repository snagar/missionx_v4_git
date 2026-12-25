// =====================================================================================
// tests/test_ui_shell.cpp
// Developer: Snagar.Dev
//
// Role:
//   Build 80: the colour themes and the status bar (0 to 3 lines).
// =====================================================================================

#include <doctest/doctest.h>

#include "ui/common/status_bar.hpp"
#include "ui/common/theme.hpp"
#include "ui_harness.hpp"

TEST_CASE("theme: the colour names follow the chosen theme (build 80)")
{
  namespace theme = mx::ui::theme;
  const ImVec4 slate_button = theme::k_button;
  const int    revision     = theme::theme_revision_cai();
  CHECK(theme::set_theme_cai("banana"));
  CHECK(theme::theme_key_cai() == "banana");
  CHECK(theme::theme_revision_cai() > revision);
  CHECK(theme::k_button.x != doctest::Approx(slate_button.x));   // the same name, the new colour
  CHECK_FALSE(theme::palette_cai().dark);
  CHECK(theme::set_theme_cai("night"));
  CHECK(theme::palette_cai().dark);
  CHECK_FALSE(theme::set_theme_cai("no_such_theme"));   // unknown: the default
  CHECK(theme::theme_key_cai() == "slate");
  CHECK(theme::k_button.x == doctest::Approx(slate_button.x));
}

TEST_CASE("status bar: as many lines as there are messages, at most three (build 80)")
{
  mx::util::status_board_cai board;
  float                      empty_height = -1.0f;
  float                      idle_height  = -1.0f;
  float                      full_height  = -1.0f;
  float                      two_height   = -1.0f;
  mx::test::ui_harness_cai   ui([&] {
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(900.0f, 300.0f));
    ImGui::Begin("bar");
    const auto view = board.view_cai();
    empty_height    = mx::ui::status_bar_height_cai(mx::util::status_view{}, false);
    idle_height     = mx::ui::status_bar_height_cai(mx::util::status_view{}, true);
    if (view.line_count() == 3)
      full_height = mx::ui::status_bar_height_cai(view, true);
    if (view.line_count() == 2)
      two_height = mx::ui::status_bar_height_cai(view, true);
    mx::ui::ui_status_bar_cai(view, "Ready", board);
    ImGui::End();
  });
  ui.frames(2);
  CHECK(empty_height == doctest::Approx(0.0f));
  CHECK(idle_height > 0.0f);
  board.info_cai("SimBrief: 200 in 840 ms");
  board.warn_cai("overpass-api.de: Timeout was reached (try 1 of 3)");
  ui.frames(2);
  CHECK(two_height > idle_height);
  const auto job = board.begin_job_cai("Generating", true);
  ui.frames(2);
  CHECK(full_height > two_height);
  board.end_job_cai(job, true);
}

