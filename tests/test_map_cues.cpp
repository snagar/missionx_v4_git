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

#include "core/engine/geo.hpp"
#include "core/map/map_cue_source.hpp"
#include "core/map/map_cues.hpp"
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
  CHECK(count_cai(cues, cue_kind::marker) == 1);   // the search marker, not the one at the scene
  REQUIRE(count_cai(cues, cue_kind::target) == 1);
  for (const auto& shape : cues)
  {
    if (shape.kind == cue_kind::target)
      CHECK(shape.points.front().lat == doctest::Approx(32.02));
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
