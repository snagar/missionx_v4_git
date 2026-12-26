// =====================================================================================
// tests/test_safe_spot.cpp
// Developer: Snagar.Dev
//
// build 89: scenes off runways, helipads and ramps; objects that stay until the mission
// ends ("keep"); "{random}/..." object paths; the distance range of Generate; plane legs'
// target markers.
// =====================================================================================

#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>

#include "core/engine/flight_session.hpp"
#include "core/engine/geo.hpp"
#include "core/generate/generated_session.hpp"
#include "core/generate/leg_builder.hpp"
#include "core/generate/safe_spot.hpp"
#include "core/mission/defaults.hpp"
#include "core/mission/io/checks.hpp"
#include "core/mission/io/mission_io.hpp"
#include "core/mission/io/paths.hpp"
#include "core/mission/io/random_pack.hpp"
#include "core/sim/fake/fake_objects.hpp"
#include "core/sim/fake/fake_sim.hpp"

namespace
{

namespace mg = mx::generate;
namespace mm = mx::mission;
namespace fs = std::filesystem;

// a runway west-east through 32.0,35.0 (about 2 km), 45 m wide; a helipad and a ramp north of it
mg::airport_features test_airport_cai()
{
  mg::airport_features features;
  features.runways.push_back({ { 32.0, 34.99 }, { 32.0, 35.01 }, 45.0, "09/27" });
  features.helipads.push_back({ { 32.002, 35.0 }, 20.0, "H1" });
  features.ramps.push_back({ { 32.004, 35.0 }, 180.0, "A1" });   // faces south (towards the runway)
  return features;
}

mx::engine::geo_point north_of_cai(const mx::engine::geo_point& from, double metres)
{
  return mx::engine::destination_cai(from, 0.0, metres);
}

} // namespace

TEST_CASE("safe spot: runways, helipads, ramps and the ramp's front")
{
  const auto features = test_airport_cai();
  CHECK(mg::blocked_by_cai(features, { 32.0, 35.0 }) == "runway 09/27");
  // half the width (22.5 m) + 30 m: 40 m north is blocked, 60 m north is clear of the runway
  CHECK(mg::blocked_by_cai(features, north_of_cai({ 32.0, 35.005 }, 40.0)) == "runway 09/27");
  CHECK(mg::blocked_by_cai(features, north_of_cai({ 32.0, 35.005 }, 60.0)).empty());
  // past the runway's end the distance is to its end
  CHECK(mg::blocked_by_cai(features, { 32.0, 35.012 }).empty());
  CHECK(mg::blocked_by_cai(features, { 32.002, 35.0 }) == "helipad H1");
  CHECK(mg::blocked_by_cai(features, north_of_cai({ 32.002, 35.0 }, 22.0)) == "helipad H1");   // 10 + 15 m
  CHECK(mg::blocked_by_cai(features, north_of_cai({ 32.004, 35.0 }, 10.0)) == "ramp A1");
  CHECK(mg::blocked_by_cai(features, north_of_cai({ 32.004, 35.0 }, -45.0)) == "the front of ramp A1");   // 45 m south: in front
  CHECK(mg::blocked_by_cai(features, north_of_cai({ 32.004, 35.0 }, 45.0)).empty());                       // 45 m north: behind
  CHECK(mg::blocked_by_cai(mg::airport_features{}, { 32.0, 35.0 }).empty());
}

TEST_CASE("safe spot: a scene on the runway is moved aside, or left out")
{
  const auto                     features = test_airport_cai();
  std::vector<mg::placed_object> scene    = { { "car", "car.obj", 32.0, 35.008, 0.0, std::nullopt },
                                              { "man", "man.obj", 32.00005, 35.008, 0.0, std::nullopt } };
  const auto safe = mg::make_scene_safe_cai(scene, features);
  REQUIRE(safe.objects.size() == 2);
  CHECK(safe.moved_m > 0.0);
  CHECK(safe.note.find("runway 09/27") != std::string::npos);
  for (const auto& object : safe.objects)
    CHECK(mg::blocked_by_cai(features, { object.lat, object.lon }).empty());
  // the objects keep their places to each other
  CHECK(mx::engine::distance_m_cai({ safe.objects[0].lat, safe.objects[0].lon }, { safe.objects[1].lat, safe.objects[1].lon }) ==
        doctest::Approx(mx::engine::distance_m_cai({ scene[0].lat, scene[0].lon }, { scene[1].lat, scene[1].lon })).epsilon(0.01));

  // clear already: not moved
  const auto clear = mg::make_scene_safe_cai({ { "car", "car.obj", 32.01, 35.0, 0.0, std::nullopt } }, features);
  CHECK(clear.moved_m == 0.0);
  CHECK(clear.note.empty());

  // a wide runway everywhere around: left out
  mg::airport_features wide;
  wide.runways.push_back({ { 32.0, 34.9 }, { 32.0, 35.1 }, 400.0, "wide" });
  const auto left_out = mg::make_scene_safe_cai(scene, wide);
  CHECK(left_out.objects.empty());
  CHECK(left_out.note.find("left out") != std::string::npos);
}

TEST_CASE("generate: a pick-up scene keeps off the airport; a plane's leg has a target marker")
{
  mg::scenario_data data;
  mg::scene_variant variant;
  data.hospital_scene = { variant };   // an empty variant: no objects
  const auto features = test_airport_cai();

  // a plane's leg: the target marker (a helicopter's land / hover task has its own)
  mg::leg_build_input plane_leg;
  plane_leg.role       = mg::leg_role::landing;
  plane_leg.target     = mg::place{};
  plane_leg.target.name = "Field";
  plane_leg.target.kind = mg::place_kind::airport;
  plane_leg.helicopter = false;
  const auto plane_built = mg::build_leg_cai(plane_leg);
  REQUIRE(plane_built.leg.markers.size() == 1);
  CHECK(std::get<mm::marker_single>(plane_built.leg.markers[0].kind).object == mm::k_default_marker_object);
  mg::leg_build_input helicopter_leg = plane_leg;
  helicopter_leg.helicopter          = true;
  CHECK(mg::build_leg_cai(helicopter_leg).leg.markers.empty());

  // the default objects use the random pack wherever the mission is
  const auto made = mg::new_generated_mission_cai(mg::medevac_recipe_cai(), mg::place{}, "");
  for (const auto& object : made.objects)
    CHECK(object.file.rfind(mm::io::k_random_folder_token, 0) == 0);
  (void)features;
}

TEST_CASE("paths: {random}/ objects come from the missions folder's random pack")
{
  const auto root = fs::temp_directory_path() / "mx_test_random_token";
  std::error_code error;
  fs::remove_all(root, error);
  fs::create_directories(root / "missions" / "random" / "obj");
  { std::ofstream(root / "missions" / "random" / "obj" / "m.obj") << "x"; }
  fs::create_directories(root / "elsewhere" / "pack" / "mission");

  mm::io::load_report report;
  const auto          moved_pack = mm::io::folders_for_file_cai(root / "elsewhere" / "pack" / "mission" / "pack.json");
  mm::io::set_random_folder_cai(root / "missions" / "random");
  auto found = mm::io::resolve_file_cai(moved_pack, mm::io::file_kind::object, "{random}/obj/m.obj", nullptr, "/objects/m", report);
  CHECK(found.how == mm::io::found_as::physical_path);
  CHECK(found.file == root / "missions" / "random" / "obj" / "m.obj");
  // no random folder set: the one next to the pack
  mm::io::set_random_folder_cai({});
  const auto in_place = mm::io::folders_for_file_cai(root / "missions" / "pack" / "mission" / "pack.json");
  found = mm::io::resolve_file_cai(in_place, mm::io::file_kind::object, "{random}/obj/m.obj", nullptr, "/objects/m", report);
  CHECK(found.how == mm::io::found_as::physical_path);
  found = mm::io::resolve_file_cai(moved_pack, mm::io::file_kind::object, "{random}/obj/m.obj", nullptr, "/objects/m", report);
  CHECK(found.how == mm::io::found_as::not_found);
  CHECK_FALSE(report.has_errors());
  fs::remove_all(root, error);
}

TEST_CASE("generate: the distance range is kept in the plan; older plans read")
{
  mg::generate_plan plan;
  plan.choices.call_min_nm   = 3.0;
  plan.choices.call_max_nm   = 12.0;
  plan.choices.ga_min_leg_nm = 20.0;
  plan.choices.ga_max_leg_nm = 30.0;
  std::string error;
  const auto  again = mg::plan_from_json_cai(mg::plan_to_json_cai(plan), error);
  REQUIRE(again);
  CHECK(again->choices.call_min_nm == doctest::Approx(3.0));
  CHECK(again->choices.call_max_nm == doctest::Approx(12.0));
  CHECK(again->choices.ga_min_leg_nm == doctest::Approx(20.0));
  CHECK(again->choices.ga_max_leg_nm == doctest::Approx(30.0));
  // a plan from build 88: the shortest leg was two thirds of the longest; the calls the defaults
  const auto older = mg::plan_from_json_cai(R"({"format":1,"choices":{"type":"ga_explore","ga_max_leg_nm":60}})", error);
  REQUIRE(older);
  CHECK(older->choices.ga_min_leg_nm == doctest::Approx(60.0 * mg::k_ga_shortest_leg_part));
  CHECK(older->choices.call_max_nm == doctest::Approx(mg::k_medevac_pickup_max_nm));

  const auto range = mg::ga_leg_range_cai(mg::leg_step{}, 50.0, 20.0);   // out of order: kept apart
  CHECK(range.max_nm >= range.min_nm + mg::k_range_min_gap_nm);
}

TEST_CASE("scene: objects stay until the mission ends; a checkpoint brings them back")
{
  mx::sim::fake_sim_cai     sim;
  mx::sim::fake_objects_cai objects;
  sim.m_plane = { 32.0, 34.8, 100, 0, 90, 0, true };
  sim.m_virtual_paths.insert("lib/marker.obj");
  sim.m_virtual_paths.insert("lib/box.obj");

  mm::mission m;
  m.info.id = "keep_test";
  m.objects = { { "marker", "lib/marker.obj", {}, {} }, { "box", "lib/box.obj", {}, {} } };
  mm::leg leg_a;
  leg_a.id = "leg_a";
  mm::task reach;
  reach.id = "reach";
  mm::task_location location;
  mm::area_circle   circle;
  mm::center_ref    centre;
  centre.at              = mm::point{};
  centre.at->lat         = 32.01;
  centre.at->lon         = 34.8;
  circle.center          = centre;
  circle.radius_m        = 300.0;
  location.where.shape   = circle;
  reach.kind             = location;
  leg_a.tasks.push_back(reach);
  leg_a.target.task      = "reach";
  mm::instance stays;
  stays.id     = "stays";
  stays.object = "box";
  stays.at     = centre;
  mm::instance goes = stays;
  goes.id      = "goes";
  goes.keep    = mm::item_keep::leg;
  leg_a.instances = { stays, goes };
  mm::marker ring;
  ring.kind = mm::marker_ring{ "marker", std::nullopt, 100.0, 4, std::nullopt };   // a ring: goes with its leg
  mm::marker single;
  single.kind = mm::marker_single{ "marker", mm::center_ref{}, std::nullopt };      // stays
  leg_a.markers = { ring, single };
  mm::leg leg_b = leg_a;
  leg_b.id       = "leg_b";
  leg_b.instances.clear();
  leg_b.markers.clear();
  std::get<mm::task_location>(leg_b.tasks[0].kind).where.shape = [] {
    mm::area_circle far;
    mm::center_ref  at;
    at.at          = mm::point{};
    at.at->lat     = 32.2;
    at.at->lon     = 34.8;
    far.center     = at;
    far.radius_m   = 300.0;
    return far;
  }();
  m.flight_plan.legs = { leg_a, leg_b };

  // the file keeps "keep"
  const auto folder = fs::temp_directory_path() / "mx_test_keep";
  std::error_code error;
  fs::remove_all(folder, error);
  fs::create_directories(folder / "mission");
  const auto file = folder / "mission" / "mx_test_keep.json";
  REQUIRE_FALSE(mm::io::save_mission_cai(m, file).has_errors());
  mx::mission::io::schema_checker_cai checker;
  mx::mission::io::load_report        schema_report;
  REQUIRE(checker.load_cai(fs::path(MX_SOURCE_DIR) / "schema" / "mission.schema.json", schema_report));
  const auto loaded = mm::io::load_mission_cai(file, checker);
  CHECK_FALSE(loaded.report.has_errors());
  REQUIRE(loaded.data.flight_plan.legs.size() == 2);
  CHECK(loaded.data.flight_plan.legs[0].instances[1].keep == mm::item_keep::leg);
  CHECK_FALSE(loaded.data.flight_plan.legs[0].instances[0].keep.has_value());

  mx::engine::flight_session_cai flight(sim, &objects, &sim);
  flight.start_cai(loaded.data, folder, true);
  auto* scene = flight.scene_ptr_cai();
  REQUIRE(scene != nullptr);
  flight.update_cai();
  CHECK(scene->shown_count_cai() == 7);   // 2 boxes, 4 ring markers, 1 marker
  // leg_a done: the box with "keep": "leg" and the ring go; the other box and the marker stay
  sim.m_plane.lat = 32.01;
  for (int second = 0; second < 3; ++second)
  {
    sim.m_time_sec += 1.0;
    flight.update_cai();
  }
  REQUIRE(flight.runner_cai()->active_leg_cai() != nullptr);
  CHECK(flight.runner_cai()->active_leg_cai()->id == "leg_b");
  CHECK(scene->shown_count_cai() == 2);

  // a checkpoint now: the restored flight shows leg_a's kept items again
  mx::engine::checkpoint_file saved;
  saved.runner = flight.runner_cai()->checkpoint_cai();
  saved.plane  = sim.plane_cai();
  mx::engine::flight_session_cai again(sim, &objects, &sim);
  flight.clear_cai();
  again.restore_cai(loaded.data, file, saved, nullptr);
  again.update_cai();
  REQUIRE(again.scene_ptr_cai() != nullptr);
  CHECK(again.scene_ptr_cai()->shown_count_cai() == 2);
  again.clear_cai();
  fs::remove_all(folder, error);
}

// build 93: a mission file outside the missions folder is also searched as the virtual pack
// <missions folder>/temp ("temp" is never created); "random" and "temp" are reserved pack names
TEST_CASE("paths: the virtual temp pack (build 93)")
{
  const auto root = fs::temp_directory_path() / "mx_test_virtual_pack";
  std::error_code error;
  fs::remove_all(root, error);
  fs::create_directories(root / "missions" / "random" / "obj");
  { std::ofstream(root / "missions" / "random" / "obj" / "land_hover01.obj") << "x"; }
  fs::create_directories(root / "plugin" / "saves" / "one" / "mission");
  fs::create_directories(root / "missions" / "pack" / "mission");
  mm::io::set_random_folder_cai(root / "missions" / "random");

  mm::io::load_report report;
  const auto          outside = mm::io::folders_for_file_cai(root / "plugin" / "saves" / "one" / "mission" / "one.json");
  CHECK(outside.virtual_dir == root / "missions" / "temp");
  CHECK_FALSE(fs::exists(root / "missions" / "temp"));
  auto found = mm::io::resolve_file_cai(outside, mm::io::file_kind::object, "../random/obj/land_hover01.obj", nullptr, "/objects/ring", report);
  CHECK(found.how == mm::io::found_as::physical_path);
  CHECK(found.file == root / "missions" / "random" / "obj" / "land_hover01.obj");
  // inside the missions folder: no virtual pack (its own folders as before)
  const auto inside = mm::io::folders_for_file_cai(root / "missions" / "pack" / "mission" / "pack.json");
  CHECK(inside.virtual_dir.empty());
  found = mm::io::resolve_file_cai(inside, mm::io::file_kind::object, "../random/obj/land_hover01.obj", nullptr, "/objects/ring", report);
  CHECK(found.how == mm::io::found_as::physical_path);
  mm::io::set_random_folder_cai({});
  CHECK(mm::io::folders_for_file_cai(root / "plugin" / "saves" / "one" / "mission" / "one.json").virtual_dir.empty());   // not known

  CHECK(mm::io::is_reserved_pack_name_cai("temp"));
  CHECK(mm::io::is_reserved_pack_name_cai("Random"));
  CHECK_FALSE(mm::io::is_reserved_pack_name_cai("my_pack"));
  fs::remove_all(root, error);
}

// build 93: "marker" and "ring_marker" are used by a land / hover task without naming them
TEST_CASE("checks: the land / hover markers count as used (build 93)")
{
  mm::mission m;
  m.info.id    = "markers";
  m.info.title = "Markers";
  for (const auto& [id, file] : { std::pair{ mm::k_default_marker_object, "obj/a.obj" }, std::pair{ mm::k_default_ring_object, "obj/b.obj" } })
  {
    mm::object_file object;
    object.id   = id;
    object.file = file;
    m.objects.push_back(object);
  }
  mm::leg leg;
  leg.id = "leg_01";
  mm::task task;
  task.id = "land";
  mm::task_land_hover land;
  land.at.at = mm::point{ 32.0, 34.8, {}, {} };
  task.kind  = land;
  leg.tasks.push_back(task);
  leg.target.task = task.id;
  m.flight_plan.legs.push_back(leg);
  auto lmbda_unused = [](const mm::mission& checked) {
    mm::io::load_report    report;
    mm::io::check_options  options;
    mm::io::run_checks_cai(checked, options, report);
    std::vector<std::string> unused;
    for (const auto& found : report.results)
      if (found.text.find("is never used") != std::string::npos)
        unused.push_back(found.path);
    return unused;
  };
  CHECK(lmbda_unused(m).empty());
  // rings opted out: "ring_marker" is not used
  std::get<mm::task_land_hover>(m.flight_plan.legs[0].tasks[0].kind).rings = false;
  const auto unused = lmbda_unused(m);
  REQUIRE(unused.size() == 1);
  CHECK(unused[0] == "/objects/ring_marker");
  // a plane's generated mission has no "ring_marker" at all
  mg::recipe ga = mg::recipe_for_cai(mg::mission_type::ga_explore);
  mg::place  start;
  start.name = "Start";
  const auto made = mg::new_generated_mission_cai(ga, start, "");
  CHECK(std::none_of(made.objects.begin(), made.objects.end(), [](const mm::object_file& object) { return object.id == mm::k_default_ring_object; }));
}
