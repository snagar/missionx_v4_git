// =====================================================================================
// tests/test_engine.cpp
// Developer: Snagar.Dev
//
// Role:
//   Tests for core/engine (geometry and the mission runner) and core/util/main_queue,
//   flown with the fake sim: the tests move the plane and the clock.
// =====================================================================================

#include <doctest/doctest.h>

#include <filesystem>
#include <map>
#include <thread>

#include "core/mission/defaults.hpp"
#include "core/engine/geo.hpp"
#include "core/engine/runner.hpp"
#include "core/engine/plane_move.hpp"
#include "core/mission/io/json_read.hpp"
#include "core/mission/io/json_write.hpp"
#include "core/mission/io/mission_io.hpp"
#include "core/sim/fake/fake_datarefs.hpp"
#include "core/sim/fake/fake_objects.hpp"
#include "core/sim/fake/fake_sim.hpp"
#include "core/engine/flight_session.hpp"
#include "core/util/main_queue.hpp"

namespace fs = std::filesystem;
namespace mm = mx::mission;
using namespace mx::engine;

namespace
{

// Where each test leg is (its tasks are placed there; the first task is its target).
std::map<std::string, geo_point>& leg_points_cai()
{
  static std::map<std::string, geo_point> points;
  return points;
}

mm::leg make_leg_cai(const std::string& id, double lat, double lon)
{
  mm::leg l;
  l.id                 = id;
  leg_points_cai()[id] = { lat, lon };
  return l;
}

// Adds a task at the leg's place (a circle without a center, a land_hover without "at"),
// and makes the leg's first task its target.
void push_task_cai(mm::leg& l, mm::task t)
{
  const auto     p = leg_points_cai()[l.id];
  mm::center_ref c;
  c.at = mm::point{ p.lat, p.lon, {}, {} };
  if (auto* loc = std::get_if<mm::task_location>(&t.kind))
  {
    if (auto* circle = std::get_if<mm::area_circle>(&loc->where.shape); circle != nullptr && !circle->center)
      circle->center = c;
  }
  else if (auto* lh = std::get_if<mm::task_land_hover>(&t.kind); lh != nullptr && lh->at.is_own_target())
    lh->at = c;
  if (!l.target.has_task())
    l.target.task = t.id;
  l.tasks.push_back(std::move(t));
}

mm::task location_task_cai(const std::string& id, double radius_m, double hold_sec)
{
  mm::task          t;
  mm::task_location loc;
  mm::area_circle   c;
  c.radius_m      = radius_m;
  loc.where.shape = c;
  if (hold_sec > 0)
    loc.hold_sec = hold_sec;
  t.id   = id;
  t.kind = loc;
  return t;
}

mm::action msg_action_cai(const std::string& id)
{
  return mm::action{ mm::action_play_message{ id }, {} };
}

mm::message message_cai(const std::string& id, const std::string& text)
{
  mm::message m;
  m.id   = id;
  m.text = mm::text_block{ mm::text_block::form::single, { text }, {}, {} };
  return m;
}

// Moves the plane and the clock, then updates.
void fly_cai(mx::sim::fake_sim_cai& sim, mission_runner_cai& r, double lat, double lon, double seconds, bool on_ground = false,
             double agl_m = 300.0)
{
  sim.m_plane.lat       = lat;
  sim.m_plane.lon       = lon;
  sim.m_plane.on_ground = on_ground;
  sim.m_plane.agl_m     = on_ground ? 0.0 : agl_m;
  sim.m_plane.ground_speed_mps = on_ground ? 0.0 : 50.0;
  for (double t = 0; t < seconds; t += 0.5)
  {
    sim.m_time_sec += 0.5;
    r.update_cai();
  }
}

} // namespace

TEST_CASE("geo: distance, bearing, destination, polygon")
{
  const geo_point a{ 32.0, 34.8 };
  const auto      b = destination_cai(a, 90.0, 1852.0);
  CHECK(distance_m_cai(a, b) == doctest::Approx(1852.0).epsilon(0.001));
  CHECK(bearing_deg_cai(a, b) == doctest::Approx(90.0).epsilon(0.01));
  const std::vector<geo_point> sq{ { 0, 0 }, { 0, 1 }, { 1, 1 }, { 1, 0 } };
  CHECK(inside_polygon_cai({ 0.5, 0.5 }, sq));
  CHECK_FALSE(inside_polygon_cai({ 1.5, 0.5 }, sq));
  CHECK(polygon_center_cai(sq).lat == doctest::Approx(0.5));
}

TEST_CASE("engine: two legs, hold timer, implicit next leg, land_hover, trigger, messages")
{
  mx::sim::fake_sim_cai sim;
  sim.m_plane = { 32.0, 34.8, 100, 300, 90, 50, false };

  mm::mission m;
  m.info.id    = "t";
  m.info.title = "Test";
  auto leg1    = make_leg_cai("leg_a", 32.1, 34.8);
  push_task_cai(leg1, location_task_cai("reach_a", 1000, 3));
  leg1.on_success.push_back(msg_action_cai("well_done"));
  auto leg2 = make_leg_cai("leg_b", 32.2, 34.8);
  mm::task lh;
  lh.id   = "land_b";
  lh.kind = mm::task_land_hover{};
  push_task_cai(leg2, lh);
  leg2.time_limit_sec = 600;
  m.flight_plan.legs = { leg1, leg2 };
  m.messages         = { message_cai("well_done", "Well done."), message_cai("near_b", "You are near B.") };

  mm::trigger tr;
  tr.id = "near_b";
  mm::area_circle c;
  c.center         = mm::center_ref{};
  c.center->leg_target = "leg_b";
  c.radius_nm      = 2.0;
  tr.when.where.shape = c;
  tr.actions.push_back(msg_action_cai("near_b"));
  m.triggers.push_back(tr);

  mission_runner_cai r(m, sim);
  r.start_cai();
  REQUIRE(r.state_cai() == run_state::running);
  CHECK(r.active_leg_cai()->id == "leg_a");

  // far away: nothing
  fly_cai(sim, r, 32.0, 34.8, 5);
  CHECK(r.active_leg_cai()->id == "leg_a");

  // inside for 2 s: holding, not done
  fly_cai(sim, r, 32.1, 34.8, 2);
  CHECK(r.legs_cai()[0].tasks[0].state == task_state::holding);
  // leave: the timer starts over
  fly_cai(sim, r, 32.0, 34.8, 1);
  CHECK(r.legs_cai()[0].tasks[0].state == task_state::active);
  // inside for 4 s: done -> leg_b starts, the message plays
  fly_cai(sim, r, 32.1, 34.8, 4);
  CHECK(r.legs_cai()[0].state == leg_state::success);
  REQUIRE(r.active_leg_cai() != nullptr);
  CHECK(r.active_leg_cai()->id == "leg_b");
  REQUIRE(r.message_cai().has_value());
  CHECK(r.message_cai()->text == "Well done.");

  // near B: the trigger fires once
  fly_cai(sim, r, 32.19, 34.8, 1);
  CHECK(r.triggers_cai()[0].fire_count == 1);
  fly_cai(sim, r, 32.0, 34.8, 1);
  fly_cai(sim, r, 32.19, 34.8, 1);
  CHECK(r.triggers_cai()[0].fire_count == 1);   // no repeat

  // hover above B (inside 40 m, 20 ft) for 11 s -> mission success (last leg)
  fly_cai(sim, r, 32.2, 34.8, 11, false, 6.0);
  CHECK(r.state_cai() == run_state::success);

  // both messages were shown
  int shown = 0;
  for (const auto& e : r.events_cai())
    shown += (e.text == "message well_done" || e.text == "message near_b") ? 1 : 0;
  CHECK(shown == 2);
}

TEST_CASE("engine: depends_on, success rule, time limit, end_mission, hidden leg")
{
  mx::sim::fake_sim_cai sim;
  sim.m_plane = { 32.0, 34.8, 100, 300, 90, 50, false };

  mm::mission m;
  auto        leg1 = make_leg_cai("leg_a", 32.0, 34.8);
  auto        t1   = location_task_cai("first", 500, 0);
  auto        t2   = location_task_cai("second", 500, 0);
  t2.depends_on    = { "first" };
  auto t3          = location_task_cai("never", 1, 0);
  std::get<mm::task_location>(t3.kind).where.shape = mm::area_circle{ mm::center_ref{ mm::point{ 10, 10, {}, {} }, {}, {}, {}, false, {}, {} }, 1.0, {} };
  push_task_cai(leg1, t1);
  push_task_cai(leg1, t2);
  push_task_cai(leg1, t3);
  // success: second done AND NOT never
  mm::success_expr all;
  all.op = mm::success_expr::op_type::all_of;
  mm::success_expr s2;
  s2.task_id = "second";
  mm::success_expr nv;
  nv.task_id = "never";
  mm::success_expr no;
  no.op       = mm::success_expr::op_type::not_op;
  no.children = { nv };
  all.children = { s2, no };
  leg1.success = all;
  leg1.on_success.push_back(mm::action{ mm::action_start_leg{ "hidden_b" }, {} });

  auto leg_mid   = make_leg_cai("skipped_c", 0, 0);   // never started: start_leg jumps over it
  auto hidden    = make_leg_cai("hidden_b", 33, 35);
  hidden.hidden  = true;
  hidden.time_limit_sec = 10;
  push_task_cai(hidden, location_task_cai("far", 10, 0));
  hidden.on_fail.push_back(mm::action{ mm::action_end_mission{ mm::action_end_mission::result_type::fail }, {} });
  m.flight_plan.legs = { leg1, leg_mid, hidden };

  mission_runner_cai r(m, sim);
  CHECK_FALSE(r.legs_cai()[2].revealed);
  r.start_cai();
  sim.m_time_sec += 0.5;
  r.update_cai();
  // "first" done this update, "second" waits for it, then is done next update
  CHECK(r.legs_cai()[0].tasks[0].state == task_state::done);
  sim.m_time_sec += 0.5;
  r.update_cai();
  REQUIRE(r.active_leg_cai() != nullptr);
  CHECK(r.active_leg_cai()->id == "hidden_b");
  CHECK(r.legs_cai()[2].revealed);
  CHECK(r.legs_cai()[1].state == leg_state::waiting);

  // time runs out -> on_fail -> end_mission fail
  sim.m_time_sec += 11;
  r.update_cai();
  CHECK(r.state_cai() == run_state::fail);
}

TEST_CASE("engine: positions with offsets and the plane")
{
  mx::sim::fake_sim_cai sim;
  sim.m_plane       = { 32.0, 34.8, 100, 0, 90, 0, true };
  sim.m_wing_span_m = 10.0;
  mm::mission m;
  auto leg_a = make_leg_cai("leg_a", 32.0, 34.8);
  push_task_cai(leg_a, location_task_cai("here", 10, 0));
  m.flight_plan.legs = { leg_a };
  mission_runner_cai r(m, sim);
  r.start_cai();

  mm::center_ref c;
  c.plane                   = true;
  c.offset                  = mm::position_offset{};
  c.offset->bearing_deg     = 90;
  c.offset->bearing_from    = mm::bearing_ref::plane_heading;   // 90 + 90 = south
  c.offset->distance_m      = 90;
  c.offset->plus_wing_span  = 1;                                // + 10 m
  const auto p = r.resolve_cai(c, "leg_a");
  REQUIRE(p.has_value());
  CHECK(distance_m_cai({ 32.0, 34.8 }, *p) == doctest::Approx(100).epsilon(0.01));
  CHECK(bearing_deg_cai({ 32.0, 34.8 }, *p) == doctest::Approx(180).epsilon(0.01));

  mm::center_ref own;   // own target = the leg target
  CHECK(r.resolve_cai(own, "leg_a")->lat == doctest::Approx(32.0));
}

TEST_CASE("engine: the example missions start and run without errors")
{
  mx::mission::io::schema_checker_cai chk;
  mx::mission::io::load_report        rep;
  chk.load_cai(fs::path(MX_SOURCE_DIR) / "schema" / "mission.schema.json", rep);
  for (const char* name : { "random.json", "rescue_hidden_leg.json" })
  {
    mx::sim::fake_sim_cai sim;
    auto                  loaded = mx::mission::io::load_mission_cai(fs::path(MX_SOURCE_DIR) / "examples" / name, chk, &sim);
    REQUIRE(loaded.parsed);
    mission_runner_cai r(loaded.data, sim, fs::path(MX_SOURCE_DIR) / "examples");
    r.start_cai();
    for (int i = 0; i < 100; ++i)
    {
      sim.m_time_sec += 1;
      r.update_cai();
    }
    CHECK(r.events_cai().size() >= 2);
  }
}

TEST_CASE("main_queue: jobs run on the main thread, results and errors reach the worker")
{
  mx::util::main_queue_cai q;
  const auto               main_id = std::this_thread::get_id();
  std::future<bool>        on_main;
  std::future<int>         fails;
  std::thread              worker([&] {
    on_main = q.post_cai([main_id] { return std::this_thread::get_id() == main_id; });
    fails   = q.post_cai([]() -> int { throw std::runtime_error("boom"); });
  });
  worker.join();
  CHECK(q.pending_cai() == 2);
  CHECK(q.run_pending_cai() == 2);
  CHECK(on_main.get());
  CHECK_THROWS_AS(fails.get(), std::runtime_error);

  auto dropped = q.post_cai([] { return 1; });
  q.cancel_all_cai();
  CHECK_THROWS_AS(dropped.get(), std::future_error);
}

TEST_CASE("scene: leg items come and go, rings, land_hover markers, hide markers")
{
  mx::sim::fake_sim_cai     sim;
  mx::sim::fake_objects_cai objects;
  objects.m_instant = false;
  sim.m_plane       = { 32.0, 34.8, 100, 0, 90, 0, true };
  sim.m_virtual_paths.insert("lib/marker.obj");
  sim.m_virtual_paths.insert("lib/box.obj");

  mm::mission m;
  m.objects = { { "marker", "lib/marker.obj", {}, {} }, { "box", "lib/box.obj", {}, {} }, { "missing", "nope.obj", {}, {} } };
  auto leg1 = make_leg_cai("leg_a", 32.01, 34.8);
  push_task_cai(leg1, location_task_cai("reach", 300, 0));
  mm::marker_ring ring{ "marker", std::nullopt, 100.0, 8, std::nullopt };
  leg1.markers.push_back(mm::marker{ ring, std::nullopt, {} });
  mm::instance box;
  box.id                  = "box1";
  box.object              = "box";
  box.at.plane            = true;
  box.at.offset           = mm::position_offset{};
  box.at.offset->distance_m = 20;
  box.above_ground_ft     = 10;
  leg1.instances.push_back(box);
  mm::instance bad;
  bad.id     = "bad";
  bad.object = "missing";
  leg1.instances.push_back(bad);

  auto     leg2 = make_leg_cai("leg_b", 32.02, 34.8);
  mm::task lh;
  lh.id = "land";
  mm::task_land_hover lhk;
  lh.kind     = lhk;
  push_task_cai(leg2, lh);
  // 88 fix3: a target marker with no height floats 60 ft; one with its own height (0) keeps it
  mm::marker_single floating{ "marker", {}, std::nullopt };
  mm::marker_single grounded{ "marker", {}, 0.0 };
  leg2.markers.push_back(mm::marker{ floating, std::nullopt, {} });
  leg2.markers.push_back(mm::marker{ grounded, std::nullopt, {} });
  m.flight_plan.legs = { leg1, leg2 };

  mx::engine::flight_session_cai flight(sim, &objects, &sim);
  flight.start_cai(m, fs::temp_directory_path(), true);
  auto* scene = flight.scene_ptr_cai();
  REQUIRE(scene != nullptr);
  CHECK(scene->shown_count_cai() == 0);
  CHECK(scene->waiting_count_cai() == 9);   // 8 ring + box (the missing one failed)
  CHECK_FALSE(scene->problems_cai().empty());

  objects.finish_loads_cai();
  flight.update_cai();
  CHECK(scene->shown_count_cai() == 9);
  // the box: 20 m north of the plane, 10 ft above the ground (100 m)
  bool box_ok = false;
  for (const auto& [id, inst] : objects.m_instances)
    if (inst.first == "lib/box.obj")
      box_ok = std::abs(inst.second.elev_m - (100.0 + 10 * 0.3048)) < 0.01
               && std::abs(distance_m_cai({ 32.0, 34.8 }, { inst.second.lat, inst.second.lon }) - 20) < 0.5;
  CHECK(box_ok);

  scene->set_markers_visible_cai(false);
  CHECK(scene->shown_count_cai() == 1);
  scene->set_markers_visible_cai(true);
  CHECK(scene->shown_count_cai() == 9);

  // leg_a done -> its items go, leg_b's land_hover markers come: center + 24 + 4 (build 47)
  fly_cai(sim, *flight.runner_cai(), 32.01, 34.8, 1);
  flight.update_cai();
  CHECK(flight.runner_cai()->active_leg_cai()->id == "leg_b");
  // build 47: center + 24 landing ring + 4 hover ring; 88 fix3: + 2 single markers; build 89: leg_a's box stays
  // (its ring went with leg_a)
  CHECK(scene->shown_count_cai() == 32);
  // 88 fix3: the land_hover centre and the marker with no height: 60 ft above the ground (100 m);
  // the rings and the marker with 0 ft: on the ground
  int floating_count = 0;
  int ground_count   = 0;
  for (const auto& [id, inst] : objects.m_instances)
  {
    if (inst.first != "lib/marker.obj")
      continue;
    if (std::abs(inst.second.elev_m - (100.0 + mm::k_default_marker_agl_ft * 0.3048)) < 0.01)
      ++floating_count;
    else if (std::abs(inst.second.elev_m - 100.0) < 0.01)
      ++ground_count;
  }
  CHECK(floating_count == 2);
  CHECK(ground_count == 29);

  // build 89: leg_b ends (the mission ends early): its rings go; its markers and leg_a's box stay until
  // the flight is closed
  flight.runner_cai()->end_early_cai();
  flight.update_cai();
  CHECK(scene->shown_count_cai() == 4);   // box + land_hover centre + the two single markers

  flight.clear_cai();
  CHECK(objects.m_instances.empty());
}

TEST_CASE("scene: show distance, ground wait, refresh in batches (FIXES E1)")
{
  mx::sim::fake_sim_cai     sim;
  mx::sim::fake_objects_cai objects;
  sim.m_plane = { 32.0, 34.8, 100, 0, 90, 0, true };
  sim.m_virtual_paths.insert("lib/box.obj");

  mm::mission m;
  m.objects = { { "box", "lib/box.obj", {}, {} } };
  m.flight_plan.legs = { make_leg_cai("leg_a", 32.5, 34.8) };
  push_task_cai(m.flight_plan.legs[0], location_task_cai("reach", 300, 0));
  auto lmbda_instance = [&](const char* id, double lat, std::optional<double> show_m) {
    mm::instance in;
    in.id              = id;
    in.object          = "box";
    in.at.at           = mm::point{ lat, 34.8, {}, {} };
    in.above_ground_ft = 10;
    in.show_distance_m = show_m;
    m.instances.push_back(in);
  };
  lmbda_instance("near", 32.005, std::nullopt);   // ~550 m: default 10 nm -> shown
  lmbda_instance("far", 32.3, std::nullopt);      // ~33 km: past 10 nm -> not shown
  lmbda_instance("tight", 32.009, 500.0);         // ~1 km, show within 500 m -> not shown

  mx::engine::flight_session_cai flight(sim, &objects, &sim);
  flight.start_cai(m, fs::temp_directory_path(), true);
  auto* scene = flight.scene_ptr_cai();
  REQUIRE(scene != nullptr);
  flight.update_cai();
  CHECK(scene->shown_count_cai() == 1);
  CHECK(scene->far_count_cai() == 2);

  // the plane flies to the "far" one: "near" and "tight" go, "far" comes
  sim.m_plane.lat = 32.3;
  sim.m_time_sec += 1.0;
  flight.update_cai();
  CHECK(scene->shown_count_cai() == 1);
  CHECK(scene->far_count_cai() == 2);

  // back home, but the ground probe misses: "near" waits, no instance
  objects.m_ground_m = std::nullopt;
  sim.m_plane.lat    = 32.0;
  sim.m_time_sec += 1.0;
  flight.update_cai();
  CHECK(scene->shown_count_cai() == 0);
  CHECK(scene->ground_wait_count_cai() == 1);
  sim.m_time_sec += mx::engine::k_ground_wait_sec + 1.0;
  flight.update_cai();
  CHECK_FALSE(scene->problems_cai().empty());

  // the ground comes: shown at ground + 10 ft
  objects.m_ground_m = 250.0;
  sim.m_time_sec += 1.0;
  flight.update_cai();
  REQUIRE(scene->shown_count_cai() == 1);
  for (const auto& [id, inst] : objects.m_instances)
    CHECK(inst.second.elev_m == doctest::Approx(250.0 + 10 * 0.3048));

  // a scenery load: the ground is probed again and the instance moves
  objects.m_ground_m = 260.0;
  scene->refresh_visible_cai();
  flight.update_cai();
  for (const auto& [id, inst] : objects.m_instances)
    CHECK(inst.second.elev_m == doctest::Approx(260.0 + 10 * 0.3048));
}

TEST_CASE("checkpoint: save in flight, load, go on where it was")
{
  mx::sim::fake_sim_cai sim;
  sim.m_plane = { 32.0, 34.8, 100, 300, 90, 50, false };

  mm::mission m;
  m.info.id    = "ck";
  m.info.title = "Checkpoint";
  auto leg1    = make_leg_cai("leg_a", 32.1, 34.8);
  push_task_cai(leg1, location_task_cai("reach_a", 1000, 10));
  auto leg2 = make_leg_cai("leg_b", 32.2, 34.8);
  push_task_cai(leg2, location_task_cai("reach_b", 1000, 0));
  m.flight_plan.legs = { leg1, leg2 };
  m.variables        = { { "count", mm::value::make_int(0) } };
  leg1.on_success.push_back(mm::action{ mm::action_set_variable{ "count", mm::value::make_int(1) }, {} });

  mx::sim::fake_datarefs_cai      be;
  be.add_array_cai("sim/flightmodel/weight/m_fuel", mx::sim::dataref_types::k_float_array, { 50, 60 });
  mx::sim::dataref_registry_cai   reg(be);

  mx::engine::flight_session_cai flight(sim);
  flight.start_cai(m, fs::temp_directory_path(), false);
  // 4 s of the 10 s hold inside leg_a's area
  fly_cai(sim, *flight.runner_cai(), 32.1, 34.8, 4);
  REQUIRE(flight.runner_cai()->legs_cai()[0].tasks[0].state == task_state::holding);

  const auto  saves = fs::temp_directory_path() / "mx_saves_test";
  fs::remove_all(saves);
  std::string error;
  const auto  file = flight.save_checkpoint_cai(saves, &reg, error);
  REQUIRE_MESSAGE(!file.empty(), error);
  CHECK(mx::engine::list_checkpoints_cai(saves, "ck").size() == 1);
  CHECK(mx::engine::list_checkpoints_cai(saves, "other").empty());
  // 102 fix4: slots: 1, 2, 3, then the oldest (1) again; the mark on the Save button
  CHECK(file == mx::engine::checkpoint_slot_file_cai(saves, "ck", 1));
  CHECK(mx::engine::save_slot_mark_cai(flight.last_checkpoint_slot_cai()) == "[1]");
  CHECK(mx::engine::save_slot_mark_cai(0) == "[ ]");
  for (int slot = 2; slot <= 3; ++slot)
  {
    sim.m_time_sec += 1.0;
    std::this_thread::sleep_for(std::chrono::milliseconds(1100));   // the save time has seconds
    CHECK(flight.save_checkpoint_cai(saves, &reg, error) == mx::engine::checkpoint_slot_file_cai(saves, "ck", slot));
    CHECK(flight.last_checkpoint_slot_cai() == slot);
  }
  CHECK(mx::engine::list_checkpoints_cai(saves, "ck").size() == 3);
  CHECK(mx::engine::list_checkpoints_cai(saves, "").size() == 3);
  CHECK(mx::engine::next_checkpoint_slot_cai(saves, "ck") == 1);   // the oldest
  fs::remove(mx::engine::checkpoint_slot_file_cai(saves, "ck", 2));
  CHECK(mx::engine::next_checkpoint_slot_cai(saves, "ck") == 2);   // an empty one first
  CHECK(mx::engine::checkpoint_folder_name_cai("a b/c") == "a_b_c");

  // somewhere else, other fuel, a much later clock
  flight.clear_cai();
  sim.m_plane.lat = 10;
  sim.m_time_sec += 1000;
  be.entry_cai("sim/flightmodel/weight/m_fuel")->values = { 0, 0 };

  mx::engine::checkpoint_file c;
  REQUIRE(mx::engine::load_checkpoint_cai(file, c, error));
  CHECK(c.mission_id == "ck");
  flight.restore_cai(m, fs::temp_directory_path() / "mission.json", c, &reg);
  CHECK(sim.m_plane.lat == doctest::Approx(32.1));
  CHECK(be.entry_cai("sim/flightmodel/weight/m_fuel")->values == std::vector<double>{ 50, 60 });
  auto* r = flight.runner_cai();
  CHECK(r->active_leg_cai()->id == "leg_a");
  CHECK(r->elapsed_sec_cai() == doctest::Approx(4.0).epsilon(0.2));

  // the hold goes on: 6.5 more seconds finish it
  fly_cai(sim, *r, 32.1, 34.8, 7);
  CHECK(r->legs_cai()[0].state == leg_state::success);
  CHECK(r->active_leg_cai()->id == "leg_b");
}

// build 92: the ways to finish: park at the last leg's ramp, End now (a success), End this leg here
TEST_CASE("engine: the last leg's ramp, End now, End this leg here (build 92)")
{
  auto lmbda_mission = [] {
    mm::mission m;
    m.info.id = "generated_ga_explore";
    auto leg1 = make_leg_cai("leg_01", 32.1, 34.8);
    push_task_cai(leg1, location_task_cai("arrive_1", 500, 0));
    auto leg2 = make_leg_cai("leg_02", 32.2, 34.8);
    push_task_cai(leg2, location_task_cai("arrive_2", 500, 0));
    mm::park_spot park;
    park.lat         = 32.201;
    park.lon         = 34.8;
    park.name        = "A3";
    leg2.target.park = park;
    m.flight_plan.legs = { leg1, leg2 };
    return m;
  };

  SUBCASE("parked at the ramp")
  {
    mx::sim::fake_sim_cai sim;
    sim.m_plane = { 32.0, 34.8, 100, 300, 90, 50, false };
    mission_runner_cai    r(lmbda_mission(), sim);
    r.start_cai();
    fly_cai(sim, r, 32.1, 34.8, 2, true);
    fly_cai(sim, r, 32.2, 34.8, 2, true);
    CHECK(r.state_cai() == run_state::running);   // the last leg is done: waiting at the ramp
    CHECK(r.choosing_finish_cai());
    REQUIRE(r.park_progress_cai().has_value());
    CHECK(r.park_progress_cai()->name == "A3");
    CHECK(r.park_progress_cai()->distance_m > 100.0);
    // at the ramp, still rolling: no
    sim.m_plane.lat              = 32.201;
    sim.m_plane.ground_speed_mps = 3.0;
    for (int step = 0; step < 20; ++step)
    {
      sim.m_time_sec += 0.5;
      r.update_cai();
    }
    CHECK(r.state_cai() == run_state::running);
    // stopped (no parking brake needed) for 5 s: a success, "parked at the planned ramp"
    fly_cai(sim, r, 32.201, 34.8, 6, true);
    CHECK(r.state_cai() == run_state::success);
    CHECK(r.how_finished_cai() == finish_how::planned_ramp);
  }

  SUBCASE("End now after the last leg is a success, before it ended early")
  {
    mx::sim::fake_sim_cai sim;
    sim.m_plane = { 32.0, 34.8, 100, 300, 90, 50, false };
    mission_runner_cai    early(lmbda_mission(), sim);
    early.start_cai();
    early.end_now_cai();
    CHECK(early.state_cai() == run_state::ended_early);
    CHECK(early.how_finished_cai() == finish_how::ended_early);

    mission_runner_cai late(lmbda_mission(), sim);
    late.start_cai();
    fly_cai(sim, late, 32.1, 34.8, 2, true);
    fly_cai(sim, late, 32.2, 34.8, 2, true);
    REQUIRE(late.choosing_finish_cai());
    late.end_now_cai();
    CHECK(late.state_cai() == run_state::success);
    CHECK(late.how_finished_cai() == finish_how::end_now);
  }

  SUBCASE("End this leg here: the next leg starts; on the last leg a success inside its area (108)")
  {
    mx::sim::fake_sim_cai sim;
    sim.m_plane = { 32.0, 34.8, 100, 300, 90, 50, false };
    mission_runner_cai    r(lmbda_mission(), sim);
    r.start_cai();
    CHECK(r.end_leg_here_cai("LLHA Haifa"));
    REQUIRE(r.active_leg_cai() != nullptr);
    CHECK(r.active_leg_cai()->id == "leg_02");
    sim.m_plane.lat = 32.2015;   // 108: inside the last leg's area (500 m)
    sim.m_plane.agl_m = 200;     // in the air over it: the area counts, not the ground
    CHECK(r.end_leg_here_cai("LLIB Rosh Pina"));
    CHECK(r.state_cai() == run_state::success);
    CHECK(r.how_finished_cai() == finish_how::ended_here);
    CHECK(r.legs_ended_here_cai() == 2);
    CHECK_FALSE(r.end_leg_here_cai("again"));

    // 108: the last leg ended far from its area: ended early
    mx::sim::fake_sim_cai far_sim;
    far_sim.m_plane = { 32.0, 34.8, 100, 300, 90, 50, false };
    mission_runner_cai    far(lmbda_mission(), far_sim);
    far.start_cai();
    CHECK(far.end_leg_here_cai("one"));
    CHECK(far.end_leg_here_cai("two"));
    CHECK(far.state_cai() == run_state::ended_early);
  }

  SUBCASE("End now after the last leg, outside the destination: ended early (108)")
  {
    mx::sim::fake_sim_cai sim;
    sim.m_plane = { 32.0, 34.8, 100, 300, 90, 50, false };
    mission_runner_cai    r(lmbda_mission(), sim);
    r.start_cai();
    fly_cai(sim, r, 32.1, 34.8, 2, true);
    fly_cai(sim, r, 32.2, 34.8, 2, true);
    REQUIRE(r.choosing_finish_cai());
    sim.m_plane.lat = 32.25;   // taxied 5 km away
    r.end_now_cai();
    CHECK(r.state_cai() == run_state::ended_early);
  }

  SUBCASE("landing at the alternate: diverted, a success (108)")
  {
    auto m = lmbda_mission();
    mm::alternate_end alt;
    alt.icao = "XALT";
    mm::area_circle circle;
    mm::center_ref  centre;
    mm::point spot;
    spot.lat        = 32.5;
    spot.lon        = 34.8;
    centre.at       = spot;
    circle.center   = centre;
    circle.radius_m = 1000.0;
    alt.where.shape = circle;
    m.flight_plan.alternate = alt;
    mx::sim::fake_sim_cai sim;
    sim.m_plane = { 32.0, 34.8, 100, 300, 90, 50, false };
    mission_runner_cai    r(m, sim);
    r.start_cai();
    fly_cai(sim, r, 32.5, 34.8, 6, true);   // the first leg is still on: not yet
    CHECK(r.state_cai() == run_state::running);
    fly_cai(sim, r, 32.1, 34.8, 2, true);   // leg 1 done; the last leg on its way
    fly_cai(sim, r, 32.5, 34.8, 2, false);  // over the alternate, in the air: no
    CHECK(r.state_cai() == run_state::running);
    fly_cai(sim, r, 32.5, 34.8, 6, true);   // on the ground, stopped, 5 s
    CHECK(r.state_cai() == run_state::success);
    CHECK(r.how_finished_cai() == finish_how::diverted);
  }

  SUBCASE("a checkpoint while waiting at the ramp keeps waiting")
  {
    mx::sim::fake_sim_cai sim;
    sim.m_plane = { 32.0, 34.8, 100, 300, 90, 50, false };
    mission_runner_cai    r(lmbda_mission(), sim);
    r.start_cai();
    r.end_leg_here_cai("LLHA");
    fly_cai(sim, r, 32.2, 34.8, 2, true);
    REQUIRE(r.choosing_finish_cai());
    const auto saved = r.checkpoint_cai();
    CHECK(saved.legs_ended_here == 1);
    mission_runner_cai again(lmbda_mission(), sim);
    again.restore_cai(saved);
    CHECK(again.choosing_finish_cai());
    CHECK(again.legs_ended_here_cai() == 1);
    fly_cai(sim, again, 32.201, 34.8, 6, true);
    CHECK(again.how_finished_cai() == finish_how::planned_ramp);
  }

  SUBCASE("no ramp: the last leg ends the mission as before")
  {
    mx::sim::fake_sim_cai sim;
    sim.m_plane = { 32.0, 34.8, 100, 300, 90, 50, false };
    auto m = lmbda_mission();
    m.flight_plan.legs.back().target.park.reset();
    mission_runner_cai r(m, sim);
    r.start_cai();
    fly_cai(sim, r, 32.1, 34.8, 2, true);
    fly_cai(sim, r, 32.2, 34.8, 2, true);
    CHECK(r.state_cai() == run_state::success);
    CHECK(r.how_finished_cai() == finish_how::last_leg);
  }
}

// build 96: the pause between legs comes from the mission file; v3's start rule
TEST_CASE("engine: wait_after from the mission file; the start rule (build 96)")
{
  mm::mission m;
  m.info.id = "waits";
  auto leg1 = make_leg_cai("leg_01", 32.1, 34.8);
  push_task_cai(leg1, location_task_cai("arrive_1", 500, 0));
  mm::leg_wait wait;
  wait.sec        = 8.0;
  wait.text       = "Refuelling";
  leg1.wait_after = wait;
  auto leg2 = make_leg_cai("leg_02", 32.2, 34.8);
  push_task_cai(leg2, location_task_cai("arrive_2", 500, 0));
  m.flight_plan.legs = { leg1, leg2 };
  mx::sim::fake_sim_cai sim;
  sim.m_plane = { 32.0, 34.8, 100, 300, 90, 50, false };
  mission_runner_cai r(m, sim);
  r.start_cai();
  fly_cai(sim, r, 32.1, 34.8, 2, true);
  REQUIRE(r.countdown_cai().has_value());
  CHECK(r.countdown_cai()->text == "Refuelling");
  fly_cai(sim, r, 32.1, 34.8, 9, true);
  REQUIRE(r.active_leg_cai() != nullptr);
  CHECK(r.active_leg_cai()->id == "leg_02");

  // the file keeps it
  const auto              doc = mx::mission::io::write_mission_cai(m);
  mm::mission             back;
  mx::mission::io::load_report report;
  CHECK(mx::mission::io::read_mission_cai(doc, back, report));
  REQUIRE(back.flight_plan.legs[0].wait_after.has_value());
  CHECK(back.flight_plan.legs[0].wait_after->sec == doctest::Approx(8.0));

  // v3's start rule: an exact start (with a heading) 20 m or more away, or in the air: move
  mm::start_location start;
  start.lat = 32.0;
  start.lon = 34.8;
  mx::sim::plane_state plane;
  plane.lat       = 32.01;
  plane.lon       = 34.8;
  plane.on_ground = true;
  CHECK_FALSE(start_needs_move_cai(plane, start));   // no heading: where the plane is
  start.heading_deg = 90.0;
  CHECK(start_needs_move_cai(plane, start));
  plane.lat = 32.0001;   // about 11 m
  CHECK_FALSE(start_needs_move_cai(plane, start));
  plane.on_ground = false;
  CHECK(start_needs_move_cai(plane, start));
}

// 97 fix10: the deck's bearing is magnetic
TEST_CASE("geo: a true bearing as magnetic (97 fix10)")
{
  CHECK(mx::engine::magnetic_bearing_cai(87.0, 15.0) == doctest::Approx(72.0));    // east variation (Portland)
  CHECK(mx::engine::magnetic_bearing_cai(5.0, 15.0) == doctest::Approx(350.0));    // across north
  CHECK(mx::engine::magnetic_bearing_cai(355.0, -10.0) == doctest::Approx(5.0));   // west variation
  CHECK(mx::engine::magnetic_bearing_cai(90.0, 0.0) == doctest::Approx(90.0));
}

// build 98: target markers without a designer's distance follow the pilot's setting (2 / 5 / 10 nm);
// the designer's distance (the object's) wins; a change applies at once
TEST_CASE("scene: target markers follow the setting (build 98)")
{
  mx::sim::fake_sim_cai     sim;
  mx::sim::fake_objects_cai objects;
  sim.m_plane = { 32.0, 34.8, 100, 0, 90, 0, true };
  sim.m_virtual_paths.insert("lib/marker.obj");
  sim.m_virtual_paths.insert("lib/flag.obj");

  mm::mission m;
  m.objects = { { "marker", "lib/marker.obj", {}, {} }, { "flag", "lib/flag.obj", 10000.0, {} } };   // the flag: the designer's 10 km
  auto leg  = make_leg_cai("leg_a", 32.5, 34.8);
  push_task_cai(leg, location_task_cai("reach", 300, 0));
  mm::marker_single plain{ "marker", {}, 0.0 };
  plain.at.at = mm::point{ 32.05, 34.8, {}, {} };   // about 3 nm north
  mm::marker_single flag{ "flag", {}, 0.0 };
  flag.at.at = mm::point{ 32.05, 34.8, {}, {} };
  leg.markers.push_back(mm::marker{ plain, std::nullopt, {} });
  leg.markers.push_back(mm::marker{ flag, std::nullopt, {} });
  m.flight_plan.legs = { leg };

  double setting_m = 2.0 * mx::engine::k_m_per_nm;
  mx::engine::flight_session_cai flight(sim, &objects, &sim);
  flight.marker_show_m = [&] { return setting_m; };
  flight.start_cai(m, fs::temp_directory_path(), true);
  auto* scene = flight.scene_ptr_cai();
  REQUIRE(scene != nullptr);
  flight.update_cai();
  objects.finish_loads_cai();
  flight.update_cai();
  CHECK(scene->shown_count_cai() == 1);   // 2 nm: the flag only (its own 10 km)
  CHECK(scene->far_count_cai() == 1);

  setting_m = 5.0 * mx::engine::k_m_per_nm;   // the pilot picks 5 nm during the flight
  sim.m_time_sec += 1.0;
  flight.update_cai();
  objects.finish_loads_cai();
  flight.update_cai();
  CHECK(scene->marker_show_distance_cai() == doctest::Approx(5.0 * mx::engine::k_m_per_nm));
  CHECK(scene->shown_count_cai() == 2);
  flight.clear_cai();
}

// build 98: an "unknown location" leg: one "start looking" message within the markers' distance
TEST_CASE("runner: the search hint comes once, near the search marker (build 98)")
{
  mx::sim::fake_sim_cai sim;
  sim.m_plane = { 32.0, 34.8, 100, 0, 90, 0, false };
  mm::mission m;
  auto        leg = make_leg_cai("leg_a", 32.2, 34.8);
  push_task_cai(leg, location_task_cai("reach", 300, 0));
  leg.unknown = mm::unknown_location{};
  leg.unknown->lat = 32.2;
  leg.unknown->lon = 34.8;
  mm::marker_single search{ "marker", {}, 0.0 };
  search.at.at = mm::point{ 32.205, 34.8, {}, {} };   // the "?" marker, 0.3 nm from the scene
  leg.markers.push_back(mm::marker{ search, std::nullopt, {} });
  m.flight_plan.legs = { leg };
  mx::engine::mission_runner_cai runner(m, sim);
  runner.start_cai();
  CHECK(runner.leg_is_unknown_cai("leg_a"));
  const double within = 2.0 * mx::engine::k_m_per_nm;
  auto lmbda_hints = [&]() {
    int count = 0;
    for (int step = 0; step < 50; ++step)
    {
      runner.update_search_hint_cai(within);
      runner.update_cai();
      if (runner.message_cai() && runner.message_cai()->text.find("Start looking") != std::string::npos)
      {
        ++count;
        runner.skip_message_cai();
      }
      sim.m_time_sec += 1.0;
    }
    return count;
  };
  CHECK(lmbda_hints() == 0);   // 12 nm away
  sim.m_plane.lat = 32.19;     // about 0.9 nm from the "?" marker
  CHECK(lmbda_hints() == 1);   // once
  CHECK(lmbda_hints() == 0);
}

// build 99: the deck's "i" card: the mission's briefer text and the leg's description
TEST_CASE("runner: the descriptions for the deck's card (build 99)")
{
  mx::sim::fake_sim_cai sim;
  mm::mission m;
  auto        leg = make_leg_cai("leg_a", 32.2, 34.8);
  push_task_cai(leg, location_task_cai("reach", 300, 0));
  leg.description = mm::text_block{ mm::text_block::form::lines, { "Land on the north pad.", "Wind from the west." }, {}, {} };
  auto plain = make_leg_cai("leg_b", 32.3, 34.8);
  push_task_cai(plain, location_task_cai("reach", 300, 0));
  m.flight_plan.legs = { leg, plain };
  m.briefer          = mm::briefer_info{};
  m.briefer->text    = mm::text_block{ mm::text_block::form::single, { "A medevac flight." }, {}, {} };
  mx::engine::mission_runner_cai runner(m, sim);
  CHECK(runner.mission_description_cai() == "A medevac flight.");
  CHECK(runner.leg_description_cai("leg_a") == "Land on the north pad.\nWind from the west.");
  CHECK(runner.leg_description_cai("leg_b").empty());
  CHECK(runner.leg_description_cai("nope").empty());
}

// build 102: the running timers, the soonest first: a task holding, then the wait after the leg
TEST_CASE("runner: the running timers, the soonest first (build 102)")
{
  mx::sim::fake_sim_cai sim;
  sim.m_plane = { 32.0, 34.8, 100, 0, 90, 0, true };
  mm::mission m;
  auto        leg_a = make_leg_cai("leg_a", 32.0, 34.8);
  push_task_cai(leg_a, location_task_cai("reach", 300, 10));   // the plane is inside: holding 10 s
  auto        leg_b = make_leg_cai("leg_b", 32.5, 34.8);
  push_task_cai(leg_b, location_task_cai("far", 300, 0));
  m.flight_plan.legs = { leg_a, leg_b };
  mx::engine::mission_runner_cai runner(m, sim);
  runner.leg_countdown = [](const std::string&) { return mx::engine::mission_runner_cai::countdown_ask{ 8.0, "Loading the patient" }; };
  CHECK(runner.running_timers_cai().empty());   // not started
  runner.start_cai();
  runner.update_cai();
  sim.m_time_sec += 3.0;
  runner.update_cai();
  auto timers = runner.running_timers_cai();
  REQUIRE(timers.size() == 1);
  CHECK(timers[0].kind == mx::engine::mission_runner_cai::timer_kind::hold);
  CHECK(timers[0].left_sec == doctest::Approx(7.0));
  CHECK(timers[0].text == "Inside: stay");
  // the hold ends: the leg is done, the wait after it runs
  for (int step = 0; step < 9; ++step)
  {
    sim.m_time_sec += 1.0;
    runner.update_cai();
  }
  timers = runner.running_timers_cai();
  REQUIRE_FALSE(timers.empty());
  CHECK(timers[0].kind == mx::engine::mission_runner_cai::timer_kind::wait);
  CHECK(timers[0].text == "Loading the patient");
  CHECK(timers[0].left_sec <= 8.0);
  CHECK(timers[0].left_sec > 0.0);
}

// 102 fix1: a generated mission flown again shows its legs one at a time; a hand-made one shows
// them all unless the designer hid them
TEST_CASE("runner: legs_shown one_by_one: later legs hidden until they start (102 fix2)")
{
  mx::sim::fake_sim_cai sim;
  mm::mission m;
  auto        leg_a = make_leg_cai("leg_a", 32.0, 34.8);
  push_task_cai(leg_a, location_task_cai("reach", 300, 0));
  auto        leg_b = make_leg_cai("leg_b", 32.5, 34.8);
  push_task_cai(leg_b, location_task_cai("far", 300, 0));
  m.flight_plan.legs = { leg_a, leg_b };
  {
    mx::engine::mission_runner_cai runner(m, sim);   // hand-made: all shown
    CHECK(runner.legs_cai()[1].revealed);
  }
  m.info.id = "generated_medevac_20261227_222009";   // 102 fix2: where it came from does not matter
  CHECK_FALSE(mx::engine::mission_shows_legs_one_by_one_cai(m));
  m.flight_plan.legs_shown = mm::k_legs_shown_one_by_one;   // the file says so
  CHECK(mx::engine::mission_shows_legs_one_by_one_cai(m));
  mx::engine::mission_runner_cai runner(m, sim);
  CHECK(runner.legs_cai()[0].revealed);
  CHECK_FALSE(runner.legs_cai()[1].revealed);
  // leg_a is done at once (the plane is there): leg_b starts and is shown
  sim.m_plane = { 32.0, 34.8, 100, 0, 90, 0, false };
  runner.start_cai();
  for (int step = 0; step < 5; ++step)
  {
    sim.m_time_sec += 1.0;
    runner.update_cai();
  }
  CHECK(runner.legs_cai()[1].revealed);
  mm::mission hand_made;   // a hand-made mission can ask for it too
  hand_made.flight_plan.legs_shown = mm::k_legs_shown_one_by_one;
  CHECK(mx::engine::mission_shows_legs_one_by_one_cai(hand_made));
}

// 102 fix7: "hover": { "allowed": false }: a hover does not finish the task, a landing does
TEST_CASE("engine: land_hover with landing only (102 fix7)")
{
  mx::sim::fake_sim_cai sim;
  sim.m_plane = { 32.0, 34.8, 100, 300, 90, 50, false };
  mm::mission m;
  m.info.id = "t";
  auto leg  = make_leg_cai("leg_a", 32.2, 34.8);
  mm::task            lh;
  mm::task_land_hover kind;
  mm::hover_rule      no_hover;
  no_hover.allowed = false;
  kind.hover       = no_hover;
  lh.id            = "land_a";
  lh.kind          = kind;
  push_task_cai(leg, lh);
  m.flight_plan.legs = { leg };
  mission_runner_cai r(m, sim);
  r.start_cai();
  fly_cai(sim, r, 32.2, 34.8, 15, false, 6.0);   // a hover over it: not done
  CHECK(r.state_cai() == run_state::running);
  fly_cai(sim, r, 32.2, 34.8, 15, true, 0.0);    // landed: done
  CHECK(r.state_cai() == run_state::success);
}

// 102 fix16: every run started counts (the map resets for a new number)
TEST_CASE("flight session: the run number counts each start (102 fix16)")
{
  mx::sim::fake_sim_cai sim;
  sim.m_plane = { 32.0, 34.8, 100, 300, 90, 50, false };
  mm::mission m;
  m.info.id          = "runs";
  m.flight_plan.legs = { make_leg_cai("leg_a", 32.1, 34.8) };
  mx::engine::flight_session_cai flight(sim);
  CHECK(flight.run_number_cai() == 0);
  flight.start_cai(m, std::filesystem::temp_directory_path(), false);
  CHECK(flight.run_number_cai() == 1);
  flight.start_cai(m, std::filesystem::temp_directory_path(), false);   // the same mission again: a new run
  CHECK(flight.run_number_cai() == 2);
}

// build 111: every start (the Missions page, the Designer's Fly) sets the mission's start time,
// payload and fuel; a mission without them changes nothing
TEST_CASE("flight: the start sets the mission's time and weights (111)")
{
  mx::sim::fake_sim_cai sim;
  sim.m_plane = { 32.0, 34.8, 100, 300, 90, 50, false };
  mm::mission m;
  m.info.id    = "start_setup";
  m.info.title = "Start setup";
  auto leg     = make_leg_cai("leg_a", 32.1, 34.8);
  push_task_cai(leg, location_task_cai("reach_a", 1000, 0));
  m.flight_plan.legs = { leg };
  {
    mx::engine::flight_session_cai flight(sim);
    flight.start_cai(m, fs::temp_directory_path(), true);   // the Designer's Fly
    CHECK(sim.m_set_day == 0);
    CHECK_FALSE(sim.m_set_payload_kg.has_value());
  }
  mm::mission_info::start_time_info time;
  time.day_of_year   = 172;
  time.hour          = 9;
  time.minute        = 30;
  m.info.start_time  = time;
  m.start.payload_kg = 255.0;
  m.start.fuel_kg    = 400.0;
  sim.m_real_time    = true;   // 111 fix2: "track real date and time" on: turned off first
  mx::engine::flight_session_cai flight(sim);
  flight.start_cai(m, fs::temp_directory_path(), true);
  CHECK(sim.m_set_day == 172);
  flight.update_cai();   // 112 fix5: the clock a tick after the date
  CHECK(sim.m_set_local_sec == doctest::Approx(9 * 3600 + 30 * 60));
  CHECK(sim.m_set_payload_kg.value_or(0.0) == doctest::Approx(255.0));
  CHECK(sim.m_set_fuel_kg.value_or(0.0) == doctest::Approx(400.0));
  CHECK_FALSE(sim.m_real_time);
  CHECK_FALSE(sim.m_set_zulu);   // a local time
}

// 114: the mission's weather is set a tick after the start (after the date)
TEST_CASE("flight: the start sets the mission's weather (114)")
{
  mx::sim::fake_sim_cai sim;
  sim.m_plane = { 32.0, 34.8, 100, 300, 90, 50, false };
  mm::mission m;
  m.info.id    = "start_weather";
  m.info.title = "Start weather";
  auto leg     = make_leg_cai("leg_a", 32.1, 34.8);
  push_task_cai(leg, location_task_cai("reach_a", 1000, 0));
  m.flight_plan.legs = { leg };
  {
    mx::engine::flight_session_cai flight(sim);
    flight.start_cai(m, fs::temp_directory_path(), true);
    flight.update_cai();
    CHECK_FALSE(sim.m_set_weather.has_value());   // no weather: X-Plane's own
  }
  mm::mission_info::weather_info weather;
  weather.name        = "Invented";
  weather.change_mode = 4;
  weather.values      = { { "sim/weather/region/rain_percent", "0.1" } };   // invented
  m.info.weather      = weather;
  mx::engine::flight_session_cai flight(sim);
  flight.start_cai(m, fs::temp_directory_path(), true);
  CHECK_FALSE(sim.m_set_weather.has_value());   // the next tick
  flight.update_cai();
  REQUIRE(sim.m_set_weather.has_value());
  CHECK(sim.m_set_weather->size() == 1);
  CHECK(sim.m_set_change_mode == 4);
}

// 112 fix1: a generated mission made on the ground is tied to its place: moved back, also an older
// file without a heading (the plane keeps its own heading then); one made in the air is not
TEST_CASE("plane move: a generated mission moves back to where it was made (112 fix1)")
{
  mm::mission m;
  m.info.id       = "generated_medevac_20270101_122614";
  m.start.lat     = 45.58627;
  m.start.lon     = -122.58425;
  m.start.icao    = "KAAA";   // invented
  mx::sim::plane_state plane;
  plane.lat       = 45.5337;   // about 15 km away, on the ground
  plane.lon       = -122.3883;
  plane.on_ground = true;
  CHECK(mx::engine::mission_tied_to_place_cai(m));
  CHECK(mx::engine::start_needs_move_cai(plane, m.start, true));
  CHECK_FALSE(mx::engine::start_needs_move_cai(plane, m.start));   // a hand-made mission without a heading: where the plane is
  // made in the air: no ICAO, no heading: not tied
  m.start.icao.reset();
  CHECK_FALSE(mx::engine::mission_tied_to_place_cai(m));
  // a new file keeps the heading: the usual rule moves it
  m.start.heading_deg = 241.0;
  CHECK(mx::engine::start_needs_move_cai(plane, m.start));
  // a hand-made mission is never "tied"
  m.info.id = "kpdx_to_ksfo";
  m.start.heading_deg.reset();
  m.start.icao = "KAAA";
  CHECK_FALSE(mx::engine::mission_tied_to_place_cai(m));
}
