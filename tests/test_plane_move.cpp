// =====================================================================================
// tests/test_plane_move.cpp
// Developer: Snagar.Dev
//
// build 87: moving the plane from the map: on the ground, above, 2 nm before; heights above
// the ground; the speed; the pause; the flight's events.
// =====================================================================================

#include <doctest/doctest.h>

#include <string>

#include "core/engine/geo.hpp"
#include "core/engine/plane_move.hpp"
#include "core/engine/runner.hpp"
#include "core/sim/fake/fake_sim.hpp"

using namespace mx::engine;

TEST_CASE("plane move: where the plane goes and how")
{
  mx::sim::plane_state plane{};
  plane.lat              = 32.0;
  plane.lon              = 35.0;
  plane.elev_m           = 600.0;
  plane.agl_m            = 300.0;
  plane.heading_deg      = 45.0;
  plane.ground_speed_mps = 20.0;

  move_request request;
  request.lat             = 32.1;   // 6 nm north of the plane
  request.lon             = 35.0;
  request.label           = "leg 2: North Heliport";
  request.approach_agl_ft = 1000.0;

  // on the ground: at the point, heading in from the plane (north), stopped, not paused
  request.kind   = move_kind::on_ground;
  move_plan plan = plan_move_cai(request, plane, std::nullopt);
  CHECK(plan.lat == doctest::Approx(32.1));
  CHECK_FALSE(plan.elev_m.has_value());
  CHECK(plan.speed_mps == doctest::Approx(0.0));
  CHECK_FALSE(plan.pause);
  CHECK(plan.heading_deg == doctest::Approx(0.0).epsilon(0.01));
  request.heading_deg = 270.0;   // along the road
  CHECK(plan_move_cai(request, plane, std::nullopt).heading_deg == doctest::Approx(270.0));
  request.heading_deg.reset();

  // above it: 1000 ft above the ground there, a speed that flies, paused
  request.kind = move_kind::above;
  plan         = plan_move_cai(request, plane, 150.0);
  REQUIRE(plan.elev_m.has_value());
  CHECK(*plan.elev_m == doctest::Approx(150.0 + 1000.0 * k_m_per_ft));
  CHECK(plan.speed_mps == doctest::Approx(k_move_min_speed_plane_kt * k_m_per_s_per_kt));
  CHECK(plan.pause);
  CHECK(plan.text.find("1000 ft above the ground") != std::string::npos);
  // the ground there not known: the ground under the plane (600 - 300)
  plan = plan_move_cai(request, plane, std::nullopt);
  CHECK(*plan.elev_m == doctest::Approx(300.0 + 1000.0 * k_m_per_ft));
  CHECK(plan.text.find("not known") != std::string::npos);
  // a helicopter: a lower minimum speed; a faster plane keeps its speed
  request.helicopter     = true;
  plane.ground_speed_mps = 5.0;
  CHECK(plan_move_cai(request, plane, 150.0).speed_mps == doctest::Approx(k_move_min_speed_helo_kt * k_m_per_s_per_kt));
  plane.ground_speed_mps = 100.0;
  CHECK(plan_move_cai(request, plane, 150.0).speed_mps == doctest::Approx(100.0));

  // 2 nm before it, on the way in from the previous target (west of it): heading east
  request.kind      = move_kind::before;
  request.came_from = geo_point{ 32.1, 34.8 };
  plan              = plan_move_cai(request, plane, 150.0);
  CHECK(distance_m_cai({ plan.lat, plan.lon }, { 32.1, 35.0 }) == doctest::Approx(2.0 * k_m_per_nm).epsilon(0.001));
  CHECK(plan.lon < 35.0);
  CHECK(plan.heading_deg == doctest::Approx(90.0).epsilon(0.01));
  CHECK(plan.pause);
  CHECK(std::string(move_kind_text_cai(move_kind::before)) == "2 nm before it");
}

TEST_CASE("plane move: on a sim: probed, placed, paused; written to the flight's events")
{
  mx::sim::fake_sim_cai sim;
  sim.m_plane   = { 32.0, 35.0, 600.0, 300.0, 0.0, 30.0, false };
  sim.m_terrain = mx::sim::terrain_sample{ 200.0, false };
  move_request request;
  request.kind            = move_kind::above;
  request.lat             = 32.05;
  request.lon             = 35.05;
  request.label           = "a point on the map";
  request.approach_agl_ft = 500.0;
  move_plan done;
  REQUIRE(execute_move_cai(sim, request, done));
  CHECK(sim.m_plane.lat == doctest::Approx(32.05));
  CHECK(sim.m_plane.agl_m == doctest::Approx(300.0));   // the fake places "in the air"
  CHECK(sim.m_paused);
  CHECK(*done.elev_m == doctest::Approx(200.0 + 500.0 * k_m_per_ft));

  // on the ground: no pause
  sim.m_paused = false;
  request.kind = move_kind::on_ground;
  REQUIRE(execute_move_cai(sim, request, done));
  CHECK(sim.m_plane.on_ground);
  CHECK_FALSE(sim.m_paused);

  // a running mission keeps it in its events
  mx::mission::mission flown;
  flown.info.id    = "m";
  flown.info.title = "M";
  mx::mission::leg leg;
  leg.id = "leg_01";
  flown.flight_plan.legs.push_back(leg);
  mission_runner_cai runner(flown, sim);
  runner.start_cai();
  runner.note_event_cai(done.text);
  bool found = false;
  for (const auto& event : runner.events_cai())
    found = found || event.text.find("moved by the pilot") != std::string::npos;
  CHECK(found);
}
