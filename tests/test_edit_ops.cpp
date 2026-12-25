// =====================================================================================
// tests/test_edit_ops.cpp
// Developer: Snagar.Dev
//
// Role:
//   Tests for core/designer/edit_ops (the outline's add / delete / move) and
//   core/designer/mission_list (the Open list). An edited mission must still pass the
//   schema and the checks, so it can be saved and loaded again.
// =====================================================================================

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "core/designer/document.hpp"
#include "core/designer/edit_ops.hpp"
#include "core/designer/mission_list.hpp"
#include "core/designer/rename_ops.hpp"
#include "core/mission/defaults.hpp"
#include "core/mission/io/mission_io.hpp"
#include "core/sim/fake/fake_sim.hpp"

namespace fs  = std::filesystem;
namespace ops = mx::designer::ops;
namespace mm  = mx::mission;

namespace
{

const mx::mission::io::schema_checker_cai& ops_checker_cai()
{
  static mx::mission::io::schema_checker_cai chk;
  static bool                                loaded = [] {
    mx::mission::io::load_report r;
    return chk.load_cai(fs::path(MX_SOURCE_DIR) / "schema" / "mission.schema.json", r);
  }();
  (void)loaded;
  return chk;
}

fs::path ops_temp_cai(const std::string& name)
{
  const auto dir = fs::temp_directory_path() / ("mx_ops_" + name);
  fs::remove_all(dir);
  fs::create_directories(dir);
  return dir;
}

} // namespace

TEST_CASE("edit_ops: unique ids")
{
  CHECK(ops::unique_id_cai("leg", {}) == "leg_1");
  CHECK(ops::unique_id_cai("leg", { "leg_1", "leg_2" }) == "leg_3");
  CHECK(ops::unique_id_cai("leg", { "leg_2" }) == "leg_1");
}

TEST_CASE("edit_ops: add, move and delete keep the mission valid")
{
  mx::sim::fake_sim_cai          sim;
  mx::designer::document_cai     doc(ops_checker_cai(), &sim);
  doc.new_mission_cai(sim.plane_cai(), "ops_test", "Ops test");
  const std::size_t legs0 = doc.mission_cai().flight_plan.legs.size();

  std::string leg_id;
  doc.apply_cai("add leg", [&](mm::mission& m) { leg_id = ops::add_leg_cai(m, sim.plane_cai()); });
  REQUIRE(doc.mission_cai().flight_plan.legs.size() == legs0 + 1);
  CHECK(doc.mission_cai().flight_plan.legs.back().id == leg_id);

  std::string t1, t2;
  doc.apply_cai("add task", [&](mm::mission& m) {
    t1 = ops::add_task_cai(m, leg_id, ops::new_task_kind::location, sim.plane_cai());
    t2 = ops::add_task_cai(m, leg_id, ops::new_task_kind::land_hover, sim.plane_cai());
  });
  CHECK(t1 != t2);
  doc.apply_cai("move", [&](mm::mission& m) { CHECK(ops::move_task_cai(m, leg_id, t2, -1)); });
  const auto& tasks = doc.mission_cai().flight_plan.legs.back().tasks;
  REQUIRE(tasks.size() >= 2);
  CHECK(tasks[tasks.size() - 2].id == t2);

  std::string obj, inst, trig, msg;
  doc.apply_cai("more", [&](mm::mission& m) {
    obj  = ops::add_object_cai(m);
    inst = ops::add_instance_cai(m, leg_id, obj, sim.plane_cai());
    CHECK(ops::add_marker_cai(m, leg_id, obj));
    trig = ops::add_trigger_cai(m, sim.plane_cai());
    msg  = ops::add_message_cai(m);
  });

  // the edited mission saves and loads with no errors
  const auto dir = ops_temp_cai("valid");
  REQUIRE_FALSE(doc.save_as_cai(dir / "mission.json").has_errors());
  const auto back = mx::mission::io::load_mission_cai(dir / "mission.json", ops_checker_cai(), &sim);
  for (const auto& r : back.report.results)
    if (r.level == mx::mission::io::severity::error)
      MESSAGE(r.path << "  " << r.text);
  CHECK_FALSE(back.report.has_errors());

  // delete and undo
  doc.apply_cai("delete leg", [&](mm::mission& m) { CHECK(ops::delete_leg_cai(m, leg_id)); });
  CHECK(doc.mission_cai().flight_plan.legs.size() == legs0);
  CHECK(doc.undo_cai());
  CHECK(doc.mission_cai().flight_plan.legs.size() == legs0 + 1);

  // unknown ids change nothing
  doc.apply_cai("noop", [&](mm::mission& m) {
    CHECK_FALSE(ops::delete_leg_cai(m, "nope"));
    CHECK_FALSE(ops::move_leg_cai(m, "nope", 1));
    CHECK_FALSE(ops::delete_trigger_cai(m, "nope"));
  });
}

TEST_CASE("edit_ops: search filter")
{
  CHECK(ops::matches_filter_cai("Leg_Rescue", "rescue"));
  CHECK(ops::matches_filter_cai("anything", ""));
  CHECK_FALSE(ops::matches_filter_cai("leg_1", "task"));
}

TEST_CASE("mission_list: folders and flat files")
{
  const auto dir = ops_temp_cai("list");
  fs::create_directories(dir / "random");
  fs::copy_file(fs::path(MX_SOURCE_DIR) / "examples" / "random.json", dir / "random" / "mission.json");
  fs::copy_file(fs::path(MX_SOURCE_DIR) / "examples" / "rescue_hidden_leg.json", dir / "rescue.json");
  std::ofstream(dir / "notes.json") << "{ \"hello\": 1 }";
  std::ofstream(dir / "x.schema.json") << "{}";
  std::ofstream(dir / "broken.json") << "{ not json";

  const auto list = mx::designer::list_missions_cai(dir);
  int        good = 0;
  for (const auto& e : list)
  {
    CHECK(e.file.filename() != "x.schema.json");
    CHECK(e.file.filename() != "notes.json");
    if (e.readable && e.same_format)
      ++good;
  }
  CHECK(good == 2);
}

TEST_CASE("rename_ops: references follow the new id")
{
  mx::sim::fake_sim_cai sim;
  sim.m_virtual_paths.insert("lib/g10/forests/autogen_tree_any.for");
  auto loaded = mx::mission::io::load_mission_cai(fs::path(MX_SOURCE_DIR) / "examples" / "rescue_hidden_leg.json", ops_checker_cai(), &sim);
  REQUIRE(loaded.parsed);
  auto& m = loaded.data;

  CHECK(ops::is_valid_id_cai("leg_2"));
  CHECK_FALSE(ops::is_valid_id_cai("Leg 2"));
  CHECK_FALSE(ops::is_valid_id_cai(""));

  // leg: reveal_leg / start_leg actions follow
  CHECK(ops::rename_leg_cai(m, "hospital", "to_hospital"));
  int leg_refs = 0;
  ops::for_each_action_cai(m, [&](mm::action& a) {
    if (auto* s = std::get_if<mm::action_start_leg>(&a.kind))
      leg_refs += s->leg == "to_hospital" ? 1 : 0;
    if (auto* r = std::get_if<mm::action_reveal_leg>(&a.kind))
      leg_refs += r->leg == "to_hospital" ? 1 : 0;
  });
  CHECK(leg_refs == 2);
  CHECK_FALSE(ops::rename_leg_cai(m, "to_hospital", "accident_site"));   // used
  CHECK_FALSE(ops::rename_leg_cai(m, "nope", "x"));

  // task: depends_on follows
  CHECK(ops::rename_task_cai(m, "accident_site", "reach_site", "at_site"));
  for (const auto& t : m.flight_plan.legs.front().tasks)
    for (const auto& d : t.depends_on)
      CHECK(d != "reach_site");

  // message and object
  CHECK(ops::rename_message_cai(m, "casualty_found", "found"));
  CHECK(ops::rename_object_cai(m, "tent", "big_tent"));
  int tents = 0;
  for (const auto& l : m.flight_plan.legs)
    for (const auto& in : l.instances)
      tents += in.object == "big_tent" ? 1 : 0;
  CHECK(tents >= 1);

  // the renamed mission saves and loads with no new errors
  const auto dir = ops_temp_cai("rename");
  REQUIRE_FALSE(mx::mission::io::save_mission_cai(m, dir / "mission.json").has_errors());
  const auto back = mx::mission::io::load_mission_cai(dir / "mission.json", ops_checker_cai(), &sim);
  for (const auto& r : back.report.results)
    if (r.level == mx::mission::io::severity::error)
      MESSAGE(r.path << "  " << r.text);
  CHECK_FALSE(back.report.has_errors());
}

TEST_CASE("mission_list: folder names for Save as")
{
  CHECK(mx::designer::folder_name_problem_cai("rescue_1").empty());
  CHECK_FALSE(mx::designer::folder_name_problem_cai("").empty());
  CHECK_FALSE(mx::designer::folder_name_problem_cai("Rescue").empty());
  CHECK_FALSE(mx::designer::folder_name_problem_cai("my mission").empty());
  for (const char* reserved : { "random", "generated", "saves", "templates", "_recovery", "_x" })
    CHECK_FALSE(mx::designer::folder_name_problem_cai(reserved).empty());

  const auto dir = ops_temp_cai("folders");
  fs::create_directories(dir / "b_mission");
  fs::create_directories(dir / "a_mission");
  std::ofstream(dir / "file.json") << "{}";
  CHECK(mx::designer::list_folders_cai(dir) == std::vector<std::string>{ "a_mission", "b_mission" });
}

TEST_CASE("checks: go to leg / end mission: one per list, and last")
{
  mx::sim::fake_sim_cai      sim;
  mx::designer::document_cai doc(ops_checker_cai(), &sim);
  doc.new_mission_cai(sim.plane_cai(), "flow", "Flow");
  std::string leg2;
  doc.apply_cai("setup", [&](mm::mission& m) {
    leg2 = ops::add_leg_cai(m, sim.plane_cai());
    ops::add_message_cai(m);
  });
  auto lmbda_errors_at = [&](const std::string& part) {
    int n = 0;
    for (const auto& r : doc.report_cai().results)
      if (r.level == mx::mission::io::severity::error && r.path.find(part) != std::string::npos && r.text.find("go to leg") != std::string::npos)
        ++n;
    return n;
  };
  const std::string msg = doc.mission_cai().messages.front().id;

  // good: message, then go to leg (last)
  doc.apply_cai("good", [&](mm::mission& m) {
    m.flight_plan.legs.front().on_success = { mm::action{ mm::action_play_message{ msg }, {} }, mm::action{ mm::action_start_leg{ leg2 }, {} } };
  });
  CHECK(lmbda_errors_at("on_success") == 0);

  // not last
  doc.apply_cai("not last", [&](mm::mission& m) {
    m.flight_plan.legs.front().on_success = { mm::action{ mm::action_start_leg{ leg2 }, {} }, mm::action{ mm::action_play_message{ msg }, {} } };
  });
  CHECK(lmbda_errors_at("on_success") == 1);

  // two of them
  doc.apply_cai("two", [&](mm::mission& m) {
    m.flight_plan.legs.front().on_success = { mm::action{ mm::action_start_leg{ leg2 }, {} }, mm::action{ mm::action_end_mission{}, {} } };
  });
  CHECK(lmbda_errors_at("on_success") == 1);
}

TEST_CASE("checks: the leg target is a task (D30) and info notes (D33)")
{
  mx::sim::fake_sim_cai      sim;
  mx::designer::document_cai doc(ops_checker_cai(), &sim);
  doc.new_mission_cai(sim.plane_cai(), "target", "Target");
  CHECK(doc.mission_cai().flight_plan.legs.front().target.task == "land");
  CHECK_FALSE(doc.report_cai().has_errors());

  auto lmbda_has = [&](mx::mission::io::severity level, const std::string& part) {
    for (const auto& r : doc.report_cai().results)
      if (r.level == level && r.text.find(part) != std::string::npos)
        return true;
    return false;
  };

  // no target task: an info note; a marker at the own target: an error
  doc.apply_cai("no target", [&](mm::mission& m) {
    auto& l       = m.flight_plan.legs.front();
    l.target.task = "";
    m.objects.push_back({ "flag", "lib/flag.obj", {}, {} });
    l.markers.push_back(mm::marker{ mm::marker_single{ "flag", mm::center_ref{}, std::nullopt }, std::nullopt, {} });
  });
  CHECK(lmbda_has(mx::mission::io::severity::info, "has no target task"));
  CHECK(lmbda_has(mx::mission::io::severity::error, "no target task, so \"own target\""));

  // an unknown target task; a task area without a center
  doc.apply_cai("bad", [&](mm::mission& m) {
    auto& l       = m.flight_plan.legs.front();
    l.markers.clear();
    l.target.task = "nope";
    std::get<mm::area_circle>(std::get<mm::task_location>(l.tasks.front().kind).where.shape).center.reset();
  });
  CHECK(lmbda_has(mx::mission::io::severity::error, "unknown task 'nope'"));
  CHECK(lmbda_has(mx::mission::io::severity::error, "needs its own center"));

  // deleting the target task moves the target to the next task; renaming follows
  doc.apply_cai("two tasks", [&](mm::mission& m) {
    auto& l = m.flight_plan.legs.front();
    l.target.task = "land";
    ops::add_task_cai(m, l.id, ops::new_task_kind::land_hover, sim.plane_cai());
    CHECK(ops::rename_task_cai(m, l.id, "land", "land_here"));
    CHECK(l.target.task == "land_here");
    CHECK(ops::delete_task_cai(m, l.id, "land_here"));
    CHECK(l.target.task == l.tasks.front().id);
  });

  // an empty title: info, never an error or a warning
  doc.apply_cai("no title", [&](mm::mission& m) { m.info.title.clear(); });
  CHECK(lmbda_has(mx::mission::io::severity::info, "no title"));
  CHECK(doc.report_cai().info_count() >= 1);
}

TEST_CASE("edit_ops: a marker at the leg target, never twice (D40)")
{
  mx::sim::fake_sim_cai      sim;
  mx::designer::document_cai doc(ops_checker_cai(), &sim);
  doc.new_mission_cai(sim.plane_cai(), "mk", "Markers");
  doc.apply_cai("t", [&](mm::mission& m) {
    const std::string leg = m.flight_plan.legs.front().id;
    CHECK(ops::target_marker_problem_cai(m, leg).empty());   // build 36: no 3D object needed first (the marker object is added)
    m.objects.push_back({ "box", "lib/box.obj", {}, {} });
    m.objects.push_back({ "marker", "lib/marker.obj", {}, {} });
    CHECK(ops::add_target_marker_cai(m, leg));
    CHECK(std::get<mm::marker_single>(m.flight_plan.legs.front().markers.front().kind).object == "marker");
    CHECK_FALSE(ops::add_target_marker_cai(m, leg));   // already one at the target
    CHECK(m.flight_plan.legs.front().markers.size() == 1);
  });
}

TEST_CASE("mission list: recent missions: existing files only, newest first, at most the limit (build 26)")
{
  const auto dir = fs::temp_directory_path() / "mx_test_recent";
  fs::remove_all(dir);
  fs::create_directories(dir / "alpha");
  fs::create_directories(dir / "beta");
  std::ofstream(dir / "alpha" / "mission.json") << R"({ "format": 20261209, "mission": { "id": "alpha", "title": "Alpha" }, "flight_plan": { "legs": [] } })";
  std::ofstream(dir / "beta" / "mission.json") << R"({ "format": 20261209, "mission": { "id": "beta", "title": "Beta" }, "flight_plan": { "legs": [] } })";
  std::ofstream(dir / "single.json") << R"({ "format": 20261209, "mission": { "id": "s", "title": "Single" }, "flight_plan": { "legs": [] } })";
  const std::vector<std::string> files = { (dir / "beta" / "mission.json").string(), (dir / "gone" / "mission.json").string(),
                                           (dir / "alpha" / "mission.json").string(), (dir / "single.json").string() };
  const auto list = mx::designer::recent_missions_cai(files, 2);
  REQUIRE(list.size() == 2);   // "gone" is left out; the limit is 2
  CHECK(list[0].name == "beta");
  CHECK(list[0].title == "Beta");
  CHECK(list[1].name == "alpha");
  const auto all = mx::designer::recent_missions_cai(files, 5);
  REQUIRE(all.size() == 3);
  CHECK(all[2].name == "single.json");   // a single file: its file name
  fs::remove_all(dir);
}

TEST_CASE("edit_ops: set the leg target position from the map (build 40)")
{
  mx::sim::fake_sim_cai      sim;
  mx::designer::document_cai doc(ops_checker_cai(), &sim);
  doc.new_mission_cai(sim.plane_cai(), "target_pos", "Target position");
  auto       m   = doc.mission_cai();
  const auto leg = m.flight_plan.legs.front().id;

  CHECK(ops::set_leg_target_position_cai(m, leg, 32.01, 34.88, "LTST", "Test Field").empty());
  const auto& l = m.flight_plan.legs.front();
  CHECK(l.target.icao.value_or("") == "LTST");
  bool moved = false;
  for (const auto& t : l.tasks)
    if (t.id == l.target.task)
    {
      if (const auto* lh = std::get_if<mm::task_land_hover>(&t.kind))
        moved = lh->at.at && lh->at.at->lat == 32.01 && lh->at.at->lon == 34.88;
      if (const auto* loc = std::get_if<mm::task_location>(&t.kind))
        if (const auto* c = std::get_if<mm::area_circle>(&loc->where.shape))
          moved = c->center && c->center->at && c->center->at->lat == 32.01;
    }
  CHECK(moved);

  CHECK_FALSE(ops::set_leg_target_position_cai(m, "no_such_leg", 1.0, 2.0).empty());
  m.flight_plan.legs.front().target.task.clear();
  CHECK_FALSE(ops::set_leg_target_position_cai(m, leg, 1.0, 2.0).empty());
}

TEST_CASE("edit_ops: airport targets, land in an area or park in a circle (build 41)")
{
  mx::sim::fake_sim_cai      sim;
  mx::designer::document_cai doc(ops_checker_cai(), &sim);
  doc.new_mission_cai(sim.plane_cai(), "target_area", "Target area");
  auto       m   = doc.mission_cai();
  const auto leg = m.flight_plan.legs.front().id;

  ops::target_area land;
  land.polygon = { { 32.00, 34.84 }, { 32.03, 34.84 }, { 32.03, 34.90 } };
  CHECK(ops::set_leg_target_area_cai(m, leg, land, "LTST", "Test Field").empty());
  CHECK(m.flight_plan.legs.front().target.icao.value_or("") == "LTST");

  ops::target_area park;
  park.center_lat = 32.005;
  park.center_lon = 34.87;
  park.radius_m   = 30.0;
  CHECK(ops::set_leg_target_area_cai(m, leg, park).empty());
  for (const auto& t : m.flight_plan.legs.front().tasks)
    if (t.id == m.flight_plan.legs.front().target.task)
    {
      if (const auto* lh = std::get_if<mm::task_land_hover>(&t.kind))
      {
        REQUIRE(lh->at.at.has_value());
        CHECK(lh->at.at->lat == doctest::Approx(32.005));
        REQUIRE(lh->land.has_value());
        CHECK(lh->land->radius_m.value_or(0.0) == doctest::Approx(30.0));
      }
      if (const auto* loc = std::get_if<mm::task_location>(&t.kind))
      {
        CHECK(loc->on_ground.value_or(false));
        CHECK(std::holds_alternative<mm::area_circle>(loc->where.shape));
      }
    }
  CHECK_FALSE(ops::set_leg_target_area_cai(m, "no_such_leg", park).empty());
}

TEST_CASE("edit_ops: item positions for the map icons (build 42)")
{
  mx::sim::fake_sim_cai      sim;
  mx::designer::document_cai doc(ops_checker_cai(), &sim);
  doc.new_mission_cai(sim.plane_cai(), "positions", "Positions");
  auto       m   = doc.mission_cai();
  const auto leg = m.flight_plan.legs.front().id;

  ops::target_area park;
  park.center_lat = 32.005;
  park.center_lon = 34.87;
  CHECK(ops::set_leg_target_area_cai(m, leg, park).empty());

  const auto task = ops::item_position_cai(m, { mx::designer::item_kind::task, leg, m.flight_plan.legs.front().target.task, 0 });
  REQUIRE(task.has_value());
  CHECK(task->first == doctest::Approx(32.005));
  const auto leg_pos = ops::item_position_cai(m, { mx::designer::item_kind::leg, leg, "", 0 });
  REQUIRE(leg_pos.has_value());
  CHECK(leg_pos->second == doctest::Approx(34.87));
  CHECK(ops::item_position_cai(m, { mx::designer::item_kind::start, "", "", 0 }).has_value());
  CHECK_FALSE(ops::item_position_cai(m, { mx::designer::item_kind::task, leg, "no_such_task", 0 }).has_value());
  CHECK_FALSE(ops::item_position_cai(m, { mx::designer::item_kind::briefer, "", "", 0 }).has_value());
}

TEST_CASE("edit_ops: use a ramp for the selected node (build 43)")
{
  mx::sim::fake_sim_cai      sim;
  mx::designer::document_cai doc(ops_checker_cai(), &sim);
  doc.new_mission_cai(sim.plane_cai(), "use_ramp", "Use ramp");
  auto       m    = doc.mission_cai();
  const auto leg  = m.flight_plan.legs.front().id;
  const auto task = m.flight_plan.legs.front().target.task;
  using mx::designer::item_kind;

  // the task moves, nothing else about it changes
  CHECK(ops::move_item_to_cai(m, { item_kind::task, leg, task, 0 }, 35.2, -80.9).empty());
  const auto pos = ops::item_position_cai(m, { item_kind::task, leg, task, 0 });
  REQUIRE(pos.has_value());
  CHECK(pos->first == doctest::Approx(35.2));
  CHECK(pos->second == doctest::Approx(-80.9));

  // the start: position, heading, airport
  CHECK(ops::move_item_to_cai(m, { item_kind::start, "", "", 0 }, 35.1, -80.8, 87.0, "KCLT", "Charlotte").empty());
  CHECK(m.start.lat == doctest::Approx(35.1));
  CHECK(m.start.heading_deg.value_or(0.0) == doctest::Approx(87.0));
  CHECK(m.start.icao.value_or("") == "KCLT");
  CHECK_FALSE(m.start.elev_ft.has_value());

  // a leg: its target parks there
  CHECK(ops::move_item_to_cai(m, { item_kind::leg, leg, "", 0 }, 35.3, -80.7, std::nullopt, "KCLT").empty());
  CHECK(m.flight_plan.legs.front().target.icao.value_or("") == "KCLT");

  // nothing to move: a new leg there
  const auto before = m.flight_plan.legs.size();
  const auto id     = ops::add_leg_at_cai(m, 35.4, -80.6, "KCLT", "Charlotte");
  CHECK(m.flight_plan.legs.size() == before + 1);
  const auto new_pos = ops::item_position_cai(m, { item_kind::leg, id, "", 0 });
  REQUIRE(new_pos.has_value());
  CHECK(new_pos->first == doctest::Approx(35.4));

  CHECK_FALSE(ops::move_item_to_cai(m, { item_kind::briefer, "", "", 0 }, 1.0, 2.0).empty());
}

TEST_CASE("edit_ops: duplicate a leg, a task and a marker (build 46)")
{
  mx::sim::fake_sim_cai      sim;
  mx::designer::document_cai doc(ops_checker_cai(), &sim);
  doc.new_mission_cai(sim.plane_cai(), "dup", "Duplicate");
  auto       m    = doc.mission_cai();
  const auto leg  = m.flight_plan.legs.front().id;
  const auto task = m.flight_plan.legs.front().target.task;

  const auto t2 = ops::duplicate_task_cai(m, leg, task);
  CHECK_FALSE(t2.empty());
  CHECK(t2 != task);
  REQUIRE(m.flight_plan.legs.front().tasks.size() >= 2);
  CHECK(m.flight_plan.legs.front().tasks[1].id == t2);   // right after the original
  CHECK(ops::duplicate_task_cai(m, leg, t2) != t2);       // land_2 -> land_3

  CHECK(ops::add_marker_cai(m, leg, ops::ensure_marker_object_cai(m)));
  CHECK(ops::duplicate_marker_cai(m, leg, 0) == "1");
  CHECK(m.flight_plan.legs.front().markers.size() == 2);

  const auto l2 = ops::duplicate_leg_cai(m, leg);
  REQUIRE(m.flight_plan.legs.size() == 2);
  CHECK(m.flight_plan.legs[1].id == l2);
  CHECK(m.flight_plan.legs[1].tasks.size() == m.flight_plan.legs[0].tasks.size());
  CHECK(ops::duplicate_leg_cai(m, "no_such_leg").empty());
}

TEST_CASE("edit_ops: a waypoint leg (build 47)")
{
  mx::sim::fake_sim_cai      sim;
  mx::designer::document_cai doc(ops_checker_cai(), &sim);
  doc.new_mission_cai(sim.plane_cai(), "wpt", "Waypoint");
  auto       m  = doc.mission_cai();
  const auto id = ops::add_leg_at_cai(m, 35.2, -80.9, "KCLT", "Charlotte");
  CHECK(ops::make_waypoint_target_cai(m, id));
  const auto& l = m.flight_plan.legs.back();
  CHECK(l.target.task == "waypoint");
  bool found = false;
  for (const auto& t : l.tasks)
    if (t.id == "waypoint")
    {
      found = true;
      CHECK_FALSE(t.mandatory.value_or(true));
      if (const auto* loc = std::get_if<mm::task_location>(&t.kind))
        CHECK_FALSE(loc->on_ground.has_value());
    }
  CHECK(found);
  CHECK_FALSE(ops::make_waypoint_target_cai(m, "no_such_leg"));
}

TEST_CASE("edit_ops: waypoint task, convert to start, start from the plane, zoom points (build 48)")
{
  mx::sim::fake_sim_cai      sim;
  mx::designer::document_cai doc(ops_checker_cai(), &sim);
  doc.new_mission_cai(sim.plane_cai(), "b48", "Build 48");
  auto m = doc.mission_cai();

  // the new mission's heading has at most 2 decimals
  if (m.start.heading_deg)
    CHECK(*m.start.heading_deg == doctest::Approx(mm::round_heading_cai(*m.start.heading_deg)));
  CHECK(mm::round_heading_cai(292.594452) == doctest::Approx(292.59));

  const auto leg_a = ops::add_leg_at_cai(m, 35.2, -80.9, "KCLT", "Charlotte");
  const auto leg_b = ops::add_leg_at_cai(m, 42.37, -122.87, "KMFR", "Medford");

  SUBCASE("add waypoint: a task in the leg, not mandatory, any height; the target stays")
  {
    const auto target_before = m.flight_plan.legs[m.flight_plan.legs.size() - 2].target.task;
    const auto id            = ops::add_waypoint_task_cai(m, leg_a, 35.5, -81.0, 3704.0);
    CHECK(id == "waypoint_1");
    const auto& l = m.flight_plan.legs[m.flight_plan.legs.size() - 2];
    CHECK(l.target.task == target_before);
    const auto& t = l.tasks.back();
    CHECK_FALSE(t.mandatory.value_or(true));
    const auto* loc = std::get_if<mm::task_location>(&t.kind);
    REQUIRE(loc != nullptr);
    CHECK_FALSE(loc->on_ground.has_value());
    CHECK(ops::add_waypoint_task_cai(m, leg_a, 35.6, -81.1, 3704.0) == "waypoint_2");
    CHECK(ops::add_waypoint_task_cai(m, "no_such_leg", 0, 0, 10).empty());
  }

  SUBCASE("add area task (build 77): land on the ground, reach at any height; the target stays")
  {
    const auto target_before = m.flight_plan.legs[m.flight_plan.legs.size() - 2].target.task;
    ops::target_area area;
    area.center_lat = 35.2;
    area.center_lon = -80.9;
    area.radius_m   = 1500.0;
    const auto land = ops::add_area_task_cai(m, leg_a, area, true, "land_kclt");
    CHECK(land == "land_kclt_1");   // ids always get a number, like "waypoint_1"
    const auto reach = ops::add_area_task_cai(m, leg_a, area, false, "reach_kclt");
    const auto& leg = m.flight_plan.legs[m.flight_plan.legs.size() - 2];
    CHECK(leg.target.task == target_before);
    const auto* land_loc  = std::get_if<mm::task_location>(&leg.tasks[leg.tasks.size() - 2].kind);
    const auto* reach_loc = std::get_if<mm::task_location>(&leg.tasks.back().kind);
    REQUIRE(land_loc != nullptr);
    REQUIRE(reach_loc != nullptr);
    CHECK(land_loc->on_ground.value_or(false));
    CHECK_FALSE(reach_loc->on_ground.has_value());
    CHECK(reach != land);
    CHECK(ops::add_area_task_cai(m, "no_such_leg", area, true, "x").empty());
  }

  SUBCASE("convert to start: position, ICAO and name; the leg goes; the heading stays")
  {
    m.start.heading_deg   = 123.45;
    const auto count      = m.flight_plan.legs.size();
    CHECK(ops::convert_leg_to_start_cai(m, leg_b).empty());
    CHECK(m.flight_plan.legs.size() == count - 1);
    CHECK(m.start.icao.value_or("") == "KMFR");
    CHECK(m.start.lat == doctest::Approx(42.37).epsilon(0.001));
    CHECK(m.start.lon == doctest::Approx(-122.87).epsilon(0.001));
    CHECK_FALSE(m.start.elev_ft.has_value());
    CHECK(m.start.heading_deg.value_or(0) == doctest::Approx(123.45));
    CHECK_FALSE(ops::convert_leg_to_start_cai(m, leg_b).empty());   // gone now
  }

  SUBCASE("start from the plane: far away drops the ICAO, close keeps it")
  {
    m.start.icao = "KMFR";
    m.start.lat  = 42.37;
    m.start.lon  = -122.87;
    mx::sim::plane_state p;
    p.lat         = 42.371;
    p.lon         = -122.871;
    p.elev_m      = 400.0;
    p.heading_deg = 158.123456;
    ops::set_start_from_plane_cai(m, p);
    CHECK(m.start.icao.value_or("") == "KMFR");
    CHECK(m.start.heading_deg.value_or(0) == doctest::Approx(158.12));
    p.lat = 35.2;
    p.lon = -80.9;
    ops::set_start_from_plane_cai(m, p);
    CHECK_FALSE(m.start.icao.has_value());
  }

  SUBCASE("zoom points: the start plus every leg, or one leg")
  {
    const auto all = ops::flight_plan_points_cai(m);
    const auto one = ops::flight_plan_points_cai(m, leg_b);
    CHECK(all.size() > one.size());
    CHECK_FALSE(one.empty());
    CHECK(ops::flight_plan_points_cai(m, "no_such_leg").empty());
  }
}
