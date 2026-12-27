// =====================================================================================
// tests/test_ui_shell.cpp
// Developer: Snagar.Dev
//
// Role:
//   Build 80: the colour themes and the status bar (0 to 3 lines).
// =====================================================================================

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>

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

// build 90: every theme (Teal and Sand too) keeps its text readable on the new mission screens
TEST_CASE("theme: readable text in every theme, the mission screens' colours too (build 90)")
{
  namespace theme = mx::ui::theme;
  auto lmbda_luminance = [](const ImVec4& colour) {
    auto lmbda_channel = [](float value) { return value <= 0.03928f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f); };
    return 0.2126f * lmbda_channel(colour.x) + 0.7152f * lmbda_channel(colour.y) + 0.0722f * lmbda_channel(colour.z);
  };
  auto lmbda_contrast = [&](const ImVec4& first, const ImVec4& second) {
    const float light = std::max(lmbda_luminance(first), lmbda_luminance(second));
    const float dark  = std::min(lmbda_luminance(first), lmbda_luminance(second));
    return (light + 0.05f) / (dark + 0.05f);
  };
  for (const char* key : theme::k_theme_keys)
  {
    const std::string theme_name = key;
    CAPTURE(theme_name);
    REQUIRE(theme::set_theme_cai(key));
    const auto& colours = theme::palette_cai();
    CHECK(lmbda_contrast(colours.text, colours.panel_bg) >= 4.5f);
    CHECK(lmbda_contrast(colours.text_dim, colours.panel_bg) >= 4.5f);
    CHECK(lmbda_contrast(colours.card_text, colours.card_bg) >= 4.5f);
    CHECK(lmbda_contrast(colours.rail_text, colours.rail_bg) >= 4.5f);
    CHECK(lmbda_contrast(colours.row_chosen_text, colours.row_chosen) >= 4.5f);
    CHECK(lmbda_contrast(colours.soft_button_text, colours.soft_button) >= 4.5f);
    CHECK(lmbda_contrast(colours.tile_label, colours.tile_bg) >= 4.5f);
    CHECK(lmbda_contrast(colours.primary_tile_text, colours.primary_tile) >= 4.5f);
    CHECK(lmbda_contrast(colours.deck_text, colours.deck_bg) >= 4.5f);
  }
  CHECK(theme::set_theme_cai(theme::k_default_theme));
  // build 91: "Last messages": its own warm panel, at least 7:1 for every text colour
  for (const ImVec4* colour : { &mx::ui::k_history_time, &mx::ui::k_history_info, &mx::ui::k_history_warn, &mx::ui::k_history_error })
    CHECK(lmbda_contrast(*colour, mx::ui::k_history_bg) >= 7.0f);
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


