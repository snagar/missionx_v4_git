// =====================================================================================
// tests/test_status_board.cpp
// Developer: Snagar.Dev
//
// Role:
//   Build 80: the status bar's board: jobs, info and warning lines, Cancel, the history.
// =====================================================================================

#include <doctest/doctest.h>

#include "core/about.hpp"
#include "core/util/status_board.hpp"

using mx::util::status_board_cai;
using mx::util::status_kind;

TEST_CASE("status board: only the lines there are; cancel; history (build 80)")
{
  status_board_cai board;
  CHECK(board.view_cai().line_count() == 0);

  const auto job = board.begin_job_cai("Generating a medevac mission", true);
  board.job_stage_cai(job, "step 3 of 5: finding hospitals");
  auto view = board.view_cai();
  REQUIRE(view.job.has_value());
  CHECK(view.job->task == "Generating a medevac mission");
  CHECK(view.job->stage == "step 3 of 5: finding hospitals");
  CHECK(view.job->can_cancel);
  CHECK(view.line_count() == 1);

  board.info_cai("overpass-api.de: 200 in 1800 ms");
  board.warn_cai("overpass-api.de: Timeout was reached (try 1 of 3)");
  view = board.view_cai();
  CHECK(view.line_count() == 3);
  CHECK(view.info->text == "overpass-api.de: 200 in 1800 ms");
  CHECK(view.warn->kind == status_kind::warning);

  CHECK_FALSE(board.job_cancelled_cai(job));
  board.cancel_job_cai(job);
  CHECK(board.job_cancelled_cai(job));
  CHECK(board.view_cai().job->cancel_asked);

  board.end_job_cai(job, true, "Mission ready: 3 legs");
  view = board.view_cai();
  CHECK_FALSE(view.job.has_value());
  CHECK(view.info->text == "Mission ready: 3 legs");   // the newest info

  // a second job shows as "+1 more" behind the newest
  const auto first  = board.begin_job_cai("Airport database");
  const auto second = board.begin_job_cai("METAR");
  view              = board.view_cai();
  CHECK(view.job->id == second);
  CHECK(view.other_jobs == 1);
  board.end_job_cai(first, true);
  board.end_job_cai(second, false, "aviationweather.gov: the server answered 503 (try 3 of 3)");
  CHECK(board.view_cai().warn->text.find("503") != std::string::npos);

  for (int index = 0; index < 60; ++index)
    board.info_cai("message " + std::to_string(index));
  const auto history = board.history_cai();
  CHECK(history.size() == mx::util::k_status_history_size);
  CHECK(history.back().text == "message 59");
}

TEST_CASE("about: the core libraries name their versions (build 80)")
{
  const auto list = mx::about::core_libraries_cai();
  REQUIRE(list.size() >= 5);
  bool sqlite = false;
  for (const auto& library : list)
  {
    CHECK_FALSE(library.name.empty());
    CHECK_FALSE(library.licence.empty());
    if (library.name == "SQLite")
      sqlite = !library.version.empty() && library.version[0] >= '3';
  }
  CHECK(sqlite);
  CHECK(mx::about::internet_text_cai().rfind("curl", 0) == 0);
}

// 111 fix1: a success clears the warnings before it; a warning after it stays
TEST_CASE("status board: a success clears the warning before it (111 fix1)")
{
  mx::util::status_board_cai board;
  board.warn_cai("SimBrief: Timeout was reached");
  auto view = board.view_cai();
  REQUIRE(view.warn.has_value());
  board.info_cai("SimBrief plan: KAAA to KBBB");
  view = board.view_cai();
  CHECK(view.info.has_value());
  CHECK_FALSE(view.warn.has_value());
  board.warn_cai("The mission's start time could not be set.");
  view = board.view_cai();
  REQUIRE(view.warn.has_value());
  CHECK(view.warn->text == "The mission's start time could not be set.");
  CHECK(board.history_cai().size() == 3);   // the history keeps every line
}
