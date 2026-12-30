// =====================================================================================
// tests/test_map_cues.cpp
// Developer: Snagar.Dev
//
// Role:
//   Unit tests for step 15: the 2D map cue shapes (Designer and pilot), circles,
//   colours, and the on / off rules of map_cue_source_cai.
// =====================================================================================

#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>

#include "core/engine/geo.hpp"
#include "core/map/map_cue_source.hpp"
#include "core/map/map_cues.hpp"
#include "core/map/search_sketch.hpp"
#include "core/settings/settings.hpp"
#include "core/sim/fake/fake_sim.hpp"

namespace mm = mx::mission;
namespace me = mx::engine;
using namespace mx::map;

namespace
{

// A location task with a circle at a fixed point.
mm::task circle_task_cai(const std::string& id, double lat, double lon, double radius_m)
{
  mm::center_ref c;
  c.at = mm::point{ lat, lon, {}, {} };
  mm::area_circle circle;
  circle.center   = c;
  circle.radius_m = radius_m;
  mm::task_location loc;
  loc.where.shape = circle;
  mm::task t;
  t.id   = id;
  t.kind = loc;
  return t;
}

// Two legs, a trigger, a marker, an instance; leg 2 hidden.
mm::mission sample_cai()
{
  mm::mission m;
  m.start.lat = 32.0;
  m.start.lon = 35.0;
  mm::leg a;
  a.id          = "a";
  a.title       = "First";
  a.target.task = "t1";
  a.tasks.push_back(circle_task_cai("t1", 32.01, 35.01, 100.0));
  mm::marker_single ms;
  ms.object = "flag";
  a.markers.push_back(mm::marker{ ms, std::nullopt, {} });   // "at" empty = the leg's target
  mm::instance in;
  in.id     = "tent";
  in.object = "tent";
  in.at.at  = mm::point{ 32.011, 35.011, {}, {} };
  a.instances.push_back(in);
  mm::leg b;
  b.id          = "b";
  b.hidden      = true;
  b.target.task = "t2";
  b.tasks.push_back(circle_task_cai("t2", 32.05, 35.05, 200.0));
  m.flight_plan.legs = { a, b };
  mm::trigger tr;
  tr.id                 = "warn";
  tr.when.where.shape   = std::get<mm::task_location>(circle_task_cai("x", 32.02, 35.02, 300.0).kind).where.shape;
  m.triggers.push_back(tr);
  return m;
}

std::size_t count_cai(const std::vector<cue_shape>& v, cue_kind k)
{
  return static_cast<std::size_t>(std::count_if(v.begin(), v.end(), [k](const cue_shape& s) { return s.kind == k; }));
}

} // namespace

TEST_CASE("map cues: circle_points_cai is a ring at the radius")
{
  const me::geo_point c{ 32.0, 35.0 };
  const auto          pts = circle_points_cai(c, 500.0);
  REQUIRE(pts.size() == static_cast<std::size_t>(k_circle_points));
  for (const auto& p : pts)
    CHECK(me::distance_m_cai(c, p) == doctest::Approx(500.0).epsilon(0.01));
}

TEST_CASE("map cues: Designer defaults: everything but the route and task lines; the selected leg is bright")
{
  mx::sim::fake_sim_cai  sim;
  me::mission_runner_cai runner(sample_cai(), sim);
  cue_options            o;
  o.mode         = cue_mode::designer;
  o.selected_leg = "a";
  o.show         = mx::settings::k_default_map_cue_designer;
  auto cues      = build_cues_cai(runner, o);
  CHECK(count_cai(cues, cue_kind::route) == 0);
  CHECK(count_cai(cues, cue_kind::start) == 1);
  CHECK(count_cai(cues, cue_kind::target) == 2);
  CHECK(count_cai(cues, cue_kind::task_area) == 2);
  CHECK(count_cai(cues, cue_kind::marker) == 1);
  CHECK(count_cai(cues, cue_kind::trigger_area) == 1);
  CHECK(count_cai(cues, cue_kind::instance) == 1);
  for (const auto& s : cues)
    if (s.kind == cue_kind::target)
      CHECK(s.dim == (s.label != "First"));   // leg b (label "b") is dimmed

  // the route on: start + both targets (hidden legs too)
  o.show.route = true;
  cues         = build_cues_cai(runner, o);
  for (const auto& s : cues)
    if (s.kind == cue_kind::route)
      CHECK(s.points.size() == 3);
}

TEST_CASE("map cues: pilot defaults: the active leg's target and mandatory areas only")
{
  mx::sim::fake_sim_cai  sim;
  me::mission_runner_cai runner(sample_cai(), sim);
  runner.start_cai();
  cue_options o;
  o.mode          = cue_mode::pilot;
  o.show          = mx::settings::k_default_map_cue_pilot;
  auto cues       = build_cues_cai(runner, o);
  CHECK(count_cai(cues, cue_kind::target) == 1);
  CHECK(count_cai(cues, cue_kind::task_area) == 1);
  CHECK(count_cai(cues, cue_kind::marker) == 0);
  CHECK(count_cai(cues, cue_kind::instance) == 0);
  CHECK(count_cai(cues, cue_kind::trigger_area) == 0);
  CHECK(count_cai(cues, cue_kind::route) == 0);
  CHECK(count_cai(cues, cue_kind::start) == 0);

  // opt-ins: the route skips the hidden leg; triggers stay hidden even when asked
  o.show.route    = true;
  o.show.triggers = true;
  cues            = build_cues_cai(runner, o);
  CHECK(count_cai(cues, cue_kind::trigger_area) == 0);
  for (const auto& s : cues)
    if (s.kind == cue_kind::route)
      CHECK(s.points.size() == 2);   // start + leg a (leg b is hidden)
}

TEST_CASE("map cues: task lines go from the plane to the tasks that can be done now")
{
  mx::sim::fake_sim_cai sim;
  auto                  m = sample_cai();
  auto                  t3 = circle_task_cai("t3", 32.03, 35.03, 100.0);
  t3.depends_on = { "t1" };   // waits for t1: no line yet
  m.flight_plan.legs[0].tasks.push_back(t3);
  me::mission_runner_cai runner(m, sim);
  cue_options            o;
  o.mode            = cue_mode::designer;
  o.selected_leg    = "a";
  o.show            = mx::settings::k_default_map_cue_designer;
  o.show.task_lines = true;
  o.plane           = me::geo_point{ 32.0, 35.0 };
  const auto cues   = build_cues_cai(runner, o);
  CHECK(count_cai(cues, cue_kind::task_line) == 1);   // to t1 only (leg b is dimmed: no lines)
  for (const auto& s : cues)
    if (s.kind == cue_kind::task_line)
    {
      CHECK(s.points.size() == 2);
      CHECK(s.points[1].lat == doctest::Approx(32.01));
    }
}

TEST_CASE("map cues: colours: done is green, dimmed is paler")
{
  cue_shape s;
  s.kind      = cue_kind::task_area;
  const auto normal = cue_color_cai(s);
  s.done      = true;
  const auto done   = cue_color_cai(s);
  CHECK(done[1] > done[0]);
  s.dim       = true;
  CHECK(cue_color_cai(s)[3] < normal[3]);
}

TEST_CASE("map cues: source: Designer on by default, flight off by default")
{
  mx::settings::settings_data settings;
  CHECK(settings.map_cues_designer == mx::settings::k_default_map_cues_designer);
  CHECK(settings.map_cues_flight == mx::settings::k_default_map_cues_flight);

  mx::sim::fake_sim_cai sim;
  const auto            m = sample_cai();
  map_cue_source_cai    source(settings);
  cue_inputs            in;
  in.now_sec        = 1.0;
  in.designer_shown = true;
  in.edited         = &m;
  in.sim            = &sim;
  source.update_cai(in);
  if (mx::activation::has_feature_cai(mx::activation::feature::designer))
  {
    CHECK(source.designer_context_cai());
    CHECK_FALSE(source.shapes_cai().empty());
    const auto [on, context] = source.toggle_cai();
    CHECK_FALSE(on);
    in.now_sec = 1.1;   // a toggle rebuilds at once
    source.update_cai(in);
    CHECK(source.shapes_cai().empty());
  }
  else
    CHECK(source.shapes_cai().empty());
}

// build 95: a leg whose exact spot is not known: the pilot sees the search marker only
TEST_CASE("map cues: unknown exact location (build 95)")
{
  mx::sim::fake_sim_cai sim;
  auto                  m = sample_cai();
  mm::unknown_location  unknown;
  unknown.lat                   = 32.02;
  unknown.lon                   = 35.02;
  m.flight_plan.legs[0].unknown = unknown;
  mm::marker_single search;
  search.object = "search_marker";
  search.at.at  = mm::point{ 32.02, 35.02, {}, {} };
  m.flight_plan.legs[0].markers.push_back(mm::marker{ search, std::nullopt, {} });
  me::mission_runner_cai runner(m, sim);
  runner.start_cai();
  const auto shown = runner.shown_target_cai("a");
  REQUIRE(shown.has_value());
  CHECK(shown->lat == doctest::Approx(32.02));
  CHECK(runner.leg_target_cai("a")->lat == doctest::Approx(32.01));   // the scene itself is still the target
  cue_options o;
  o.mode         = cue_mode::pilot;
  o.show         = mx::settings::k_default_map_cue_pilot;
  o.show.markers = true;
  o.show.instances = true;
  o.show.route     = true;
  auto cues      = build_cues_cai(runner, o);
  CHECK(count_cai(cues, cue_kind::task_area) == 0);
  CHECK(count_cai(cues, cue_kind::instance) == 0);
  // build 98: no star and no marker: only the hand-drawn search area (two strokes) round the search marker
  CHECK(count_cai(cues, cue_kind::marker) == 0);
  CHECK(count_cai(cues, cue_kind::target) == 0);
  REQUIRE(count_cai(cues, cue_kind::search_area) == 2);
  // build 101: the cheat: two more strokes, a small X on the real spot (32.01, 35.01); off again: gone
  mx::map::set_cheat_reveal_cai(true);
  const auto cheat = build_cues_cai(runner, o);
  mx::map::set_cheat_reveal_cai(false);
  REQUIRE(count_cai(cheat, cue_kind::search_area) == 4);
  for (std::size_t index = cheat.size() - 2; index < cheat.size(); ++index)
    for (const auto& point : cheat[index].points)
      CHECK(me::distance_m_cai(point, { 32.01, 35.01 }) < 260.0);
  CHECK(count_cai(build_cues_cai(runner, o), cue_kind::search_area) == 2);
  const auto again = build_cues_cai(runner, o);   // the same sketch every frame
  for (std::size_t index = 0; index < cues.size(); ++index)
    if (cues[index].kind == cue_kind::search_area)
    {
      REQUIRE(again[index].points.size() == cues[index].points.size());
      CHECK(again[index].points.front().lat == doctest::Approx(cues[index].points.front().lat));
    }
  for (const auto& shape : cues)
  {
    if (shape.kind == cue_kind::search_area)
      for (const auto& point : shape.points)   // about 1 nm round the search marker (never far)
        CHECK(me::distance_m_cai(point, { 32.02, 35.02 }) < 3700.0);   // a box corner: about 1.6 nm
    if (shape.kind == cue_kind::route)
      for (const auto& point : shape.points)
        CHECK(point.lat != doctest::Approx(32.01));
  }
  // the Designer sees everything
  o.mode = cue_mode::designer;
  o.show = mx::settings::k_default_map_cue_designer;
  cues   = build_cues_cai(runner, o);
  CHECK(count_cai(cues, cue_kind::task_area) >= 1);
}

// build 98: an "unknown location" leg: rounded far away, no help within 5 nm of the search marker
TEST_CASE("map: the deck's search readout (build 98)")
{
  const auto far = search_readout_cai(12.4, 87.0);
  CHECK(far.assist);
  CHECK(far.distance_nm == doctest::Approx(12.0));
  CHECK(far.bearing_deg == doctest::Approx(90.0));
  CHECK(search_readout_cai(8.0, 2.0).bearing_deg == doctest::Approx(360.0));   // 360, not 000
  CHECK(search_readout_cai(8.0, 356.0).bearing_deg == doctest::Approx(360.0));
  CHECK_FALSE(search_readout_cai(5.0, 87.0).assist);   // 5 nm and closer: "Navigation assistance is inactive"
  CHECK_FALSE(search_readout_cai(0.3, 87.0).assist);
}

// 102 fix11: Generate's distance step: 5 nm by default, kept by the settings file, a wrong value
// back to the default
TEST_CASE("settings: the Generate distance step (102 fix11)")
{
  namespace fs = std::filesystem;
  mx::settings::settings_data fresh;
  CHECK(fresh.generate_step_nm == mx::settings::k_default_generate_step_nm);
  CHECK(fresh.plate_auto_zoom);
  CHECK(mx::settings::k_default_generate_step_nm == 5);
  const fs::path folder = fs::temp_directory_path() / "mx_test_step_setting";
  fs::remove_all(folder);
  fs::create_directories(folder);
  const fs::path file = folder / "settings.json";
  std::string    error;
  {
    mx::settings::settings_data saved;
    REQUIRE(saved.load_cai(file, error));
    saved.generate_step_nm = 25;
    saved.plate_auto_zoom  = false;   // 102 fix15
    REQUIRE(saved.save_cai(error));
  }
  mx::settings::settings_data back;
  REQUIRE(back.load_cai(file, error));
  CHECK(back.generate_step_nm == 25);
  CHECK_FALSE(back.plate_auto_zoom);
  {
    std::ofstream out(file);
    out << R"({ "generate_step_nm": 7 })";
  }
  mx::settings::settings_data wrong;
  REQUIRE(wrong.load_cai(file, error));
  CHECK(wrong.generate_step_nm == mx::settings::k_default_generate_step_nm);
  fs::remove_all(folder);
}

// 105: the Flight plan page's map mode: the old "plan_map" true reads as "beside"; a wrong
// number is kept in range; the mode is saved
TEST_CASE("settings: the Flight plan map mode (105)")
{
  namespace fs = std::filesystem;
  const fs::path folder = fs::temp_directory_path() / "mx_test_plan_map_mode";
  fs::remove_all(folder);
  fs::create_directories(folder);
  const fs::path file = folder / "settings.json";
  std::string    error;
  {
    std::ofstream out(file);
    out << R"({ "plan_map": true })";
  }
  mx::settings::settings_data old_file;
  REQUIRE(old_file.load_cai(file, error));
  CHECK(old_file.plan_map_mode == mx::settings::k_plan_map_beside);
  old_file.plan_map_mode = mx::settings::k_plan_map_full;
  REQUIRE(old_file.save_cai(error));
  mx::settings::settings_data back;
  REQUIRE(back.load_cai(file, error));
  CHECK(back.plan_map_mode == mx::settings::k_plan_map_full);
  {
    std::ofstream out(file);
    out << R"({ "plan_map_mode": 9 })";
  }
  mx::settings::settings_data wrong;
  REQUIRE(wrong.load_cai(file, error));
  CHECK(wrong.plan_map_mode == mx::settings::k_plan_map_full);
  fs::remove_all(folder);
}
