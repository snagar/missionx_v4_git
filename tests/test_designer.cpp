// =====================================================================================
// tests/test_designer.cpp
// Developer: Snagar.Dev
//
// Role:
//   Tests for core/designer (editing session, undo / redo, selection, item references)
//   and core/sim/fake. No windows and no X-Plane.
// =====================================================================================

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "core/designer/document.hpp"
#include "core/mission/io/mission_io.hpp"
#include "core/sim/fake/fake_sim.hpp"

namespace fs = std::filesystem;
using namespace mx::designer;
using mx::mission::io::severity;

namespace
{

// One schema checker for these tests.
const mx::mission::io::schema_checker_cai& designer_checker_cai()
{
  static mx::mission::io::schema_checker_cai chk;
  static bool                                loaded = [] {
    mx::mission::io::load_report r;
    return chk.load_cai(fs::path(MX_SOURCE_DIR) / "schema" / "mission.schema.json", r);
  }();
  (void)loaded;
  return chk;
}

// A fresh, empty temp folder.
fs::path designer_temp_cai(const std::string& name)
{
  const fs::path dir = fs::temp_directory_path() / "missionx_tests" / ("designer_" + name);
  fs::remove_all(dir);
  fs::create_directories(dir);
  return dir;
}

// Sets the first leg's title (one undo step).
void set_title_cai(document_cai& doc, const std::string& title)
{
  doc.apply_cai("set leg title", [&](mx::mission::mission& m) { m.flight_plan.legs[0].title = title; });
}

} // namespace


TEST_CASE("designer: a new mission starts at the plane and is valid")
{
  mx::sim::fake_sim_cai sim;
  sim.m_plane.lat         = 34.9160;
  sim.m_plane.lon         = -83.4584;
  sim.m_plane.elev_m      = 818.7;
  sim.m_plane.heading_deg = 270.0;

  document_cai doc(designer_checker_cai(), &sim);
  doc.new_mission_cai(sim.plane_cai(), "my_mission", "My mission");

  const auto& m = doc.mission_cai();
  CHECK(m.start.lat == doctest::Approx(34.9160));
  CHECK(*m.start.elev_ft == doctest::Approx(2686.0).epsilon(0.001));   // 818.7 m
  CHECK(*m.start.heading_deg == doctest::Approx(270.0));
  REQUIRE(m.flight_plan.legs.size() == 1);
  CHECK(m.flight_plan.legs[0].target.lon == doctest::Approx(-83.4584));

  CHECK_FALSE(doc.report_cai().has_errors());
  CHECK(doc.is_dirty_cai());
  CHECK(doc.display_name_cai() == "New mission *");
  CHECK_FALSE(doc.can_undo_cai());
}

TEST_CASE("designer: save, save as and the unsaved mark")
{
  mx::sim::fake_sim_cai sim;
  document_cai          doc(designer_checker_cai(), &sim);
  doc.new_mission_cai(sim.plane_cai(), "m", "M");

  // A new mission has no file yet.
  CHECK(doc.save_cai().has_errors());

  const fs::path file = designer_temp_cai("save") / "mission.json";
  CHECK_FALSE(doc.save_as_cai(file).has_errors());
  CHECK_FALSE(doc.is_dirty_cai());
  CHECK(doc.display_name_cai() == "mission.json");

  set_title_cai(doc, "Changed");
  CHECK(doc.display_name_cai() == "mission.json *");
  CHECK_FALSE(doc.save_cai().has_errors());
  CHECK_FALSE(doc.is_dirty_cai());

  // What was saved opens again, unchanged.
  document_cai doc2(designer_checker_cai(), &sim);
  doc2.open_cai(file);
  CHECK(*doc2.mission_cai().flight_plan.legs[0].title == "Changed");
  CHECK_FALSE(doc2.is_dirty_cai());
}

TEST_CASE("designer: undo and redo")
{
  mx::sim::fake_sim_cai sim;
  document_cai          doc(designer_checker_cai(), &sim);
  doc.new_mission_cai(sim.plane_cai(), "m", "M");
  doc.save_as_cai(designer_temp_cai("undo") / "mission.json");

  set_title_cai(doc, "A");
  set_title_cai(doc, "B");
  CHECK(doc.undo_label_cai() == "set leg title");

  // step 1: back and forward
  CHECK(doc.undo_cai());
  CHECK(*doc.mission_cai().flight_plan.legs[0].title == "A");
  CHECK(doc.redo_cai());
  CHECK(*doc.mission_cai().flight_plan.legs[0].title == "B");

  // step 2: back to the saved state is clean, forward again is unsaved
  doc.undo_cai();
  doc.undo_cai();
  CHECK_FALSE(doc.is_dirty_cai());
  CHECK_FALSE(doc.undo_cai());   // nothing older than the save
  doc.redo_cai();
  CHECK(doc.is_dirty_cai());

  // step 3: a new change clears redo
  set_title_cai(doc, "C");
  CHECK_FALSE(doc.can_redo_cai());
}

TEST_CASE("designer: undo keeps at most k_undo_limit steps")
{
  mx::sim::fake_sim_cai sim;
  document_cai          doc(designer_checker_cai(), &sim);
  doc.new_mission_cai(sim.plane_cai(), "m", "M");

  for (std::size_t i = 0; i < k_undo_limit + 20; ++i)
    set_title_cai(doc, "t" + std::to_string(i));

  std::size_t steps = 0;
  while (doc.undo_cai())
    ++steps;
  CHECK(steps == k_undo_limit);
  CHECK(*doc.mission_cai().flight_plan.legs[0].title == "t19");   // the oldest 20 were dropped
}

TEST_CASE("designer: an edit is checked again, and the selection follows the mission")
{
  mx::sim::fake_sim_cai sim;
  document_cai          doc(designer_checker_cai(), &sim);
  doc.new_mission_cai(sim.plane_cai(), "m", "M");

  // step 1: select the task, then break a link
  doc.select_cai({ item_kind::task, "leg_1", "land", 0 });
  doc.apply_cai("add depends_on", [](mx::mission::mission& m) { m.flight_plan.legs[0].tasks[0].depends_on.push_back("ghost"); });
  CHECK(doc.report_cai().has_errors());
  CHECK(item_severity_cai(doc.mission_cai(), doc.report_cai(), doc.selected_cai(), false) == severity::error);

  // step 2: the leg shows its task's error only when children count
  const item_ref leg{ item_kind::leg, "leg_1", "", 0 };
  CHECK_FALSE(item_severity_cai(doc.mission_cai(), doc.report_cai(), leg, false).has_value());
  CHECK(item_severity_cai(doc.mission_cai(), doc.report_cai(), leg, true) == severity::error);

  // step 3: undo fixes it
  doc.undo_cai();
  CHECK_FALSE(doc.report_cai().has_errors());

  // step 4: deleting the selected task clears the selection
  doc.apply_cai("delete task", [](mx::mission::mission& m) { m.flight_plan.legs[0].tasks.clear(); });
  CHECK(doc.selected_cai().kind == item_kind::none);
}

TEST_CASE("designer: a broken mission still opens")
{
  const fs::path file = designer_temp_cai("broken") / "mission.json";
  {
    std::ofstream out(file);
    out << R"({ "format": 20261209, "mission": { "id": "x", "title": "X" }, "start": { "lat": 1, "lon": 2 },
                "flight_plan": { "legs": [ { "id": "leg_1", "title": 7, "target": { "lat": 1, "lon": 2 },
                  "tasks": [ { "id": "t", "type": "location", "area": { "shape": "circle", "radius_m": 5 } } ] } ] } })";
  }
  document_cai doc(designer_checker_cai(), nullptr);
  const auto&  report = doc.open_cai(file);
  CHECK(report.has_errors());
  REQUIRE(doc.mission_cai().flight_plan.legs.size() == 1);
  CHECK(doc.mission_cai().flight_plan.legs[0].tasks.size() == 1);

  // Clicking the error selects the leg.
  const item_ref owner = item_for_path_cai(doc.mission_cai(), report.results.front().path);
  CHECK(owner.kind == item_kind::leg);
  CHECK(owner.leg == "leg_1");
}

TEST_CASE("designer: JSON paths map to the right items")
{
  mx::sim::fake_sim_cai sim;
  document_cai          doc(designer_checker_cai(), &sim);
  doc.new_mission_cai(sim.plane_cai(), "m", "M");
  doc.apply_cai("add items", [](mx::mission::mission& m) {
    mx::mission::message msg;
    msg.id = "a/b";                                  // "/" is escaped as "~1" in a JSON path
    m.messages.push_back(msg);
    mx::mission::trigger tr;
    tr.id = "near";
    m.triggers.push_back(tr);
    mx::mission::instance in;
    in.id = "tent_1";
    m.flight_plan.legs[0].instances.push_back(in);
    m.flight_plan.legs[0].markers.push_back({});
  });
  const auto& m = doc.mission_cai();

  CHECK(item_for_path_cai(m, "/").kind == item_kind::none);
  CHECK(item_for_path_cai(m, "/mission/id").kind == item_kind::mission_info);
  CHECK(item_for_path_cai(m, "/start/lat").kind == item_kind::start);
  CHECK(item_for_path_cai(m, "/flight_plan/gps").kind == item_kind::gps);
  CHECK(item_for_path_cai(m, "/flight_plan/legs/0/title") == item_ref{ item_kind::leg, "leg_1", "", 0 });
  CHECK(item_for_path_cai(m, "/flight_plan/legs/0/tasks/0/area") == item_ref{ item_kind::task, "leg_1", "land", 0 });
  CHECK(item_for_path_cai(m, "/flight_plan/legs/0/markers/0/at") == item_ref{ item_kind::marker, "leg_1", "", 0 });
  CHECK(item_for_path_cai(m, "/flight_plan/legs/0/instances/0") == item_ref{ item_kind::instance, "leg_1", "tent_1", 0 });
  CHECK(item_for_path_cai(m, "/triggers/0/when") == item_ref{ item_kind::trigger, "", "near", 0 });
  CHECK(item_for_path_cai(m, "/messages/a~1b/text") == item_ref{ item_kind::message, "", "a/b", 0 });
  CHECK(item_for_path_cai(m, "/flight_plan/legs/9").kind == item_kind::none);   // out of range
}

TEST_CASE("designer: the fake sim's library is used for 3D objects")
{
  mx::sim::fake_sim_cai sim;
  sim.m_virtual_paths.insert("lib/tent.obj");

  document_cai doc(designer_checker_cai(), &sim);
  doc.new_mission_cai(sim.plane_cai(), "m", "M");
  doc.save_as_cai(designer_temp_cai("library") / "mission.json");
  doc.apply_cai("add objects", [](mx::mission::mission& m) {
    m.objects.push_back({ "tent", "lib/tent.obj", {} });
    m.objects.push_back({ "box", "box.obj", {} });
  });

  CHECK_FALSE(item_severity_cai(doc.mission_cai(), doc.report_cai(), { item_kind::object, "", "tent", 0 }, false)
                == severity::error);
  bool tent_missing = false;
  bool box_missing  = false;
  for (const auto& r : doc.report_cai().results)
  {
    tent_missing = tent_missing || (r.path == "/objects/tent/file" && r.text.find("not found") != std::string::npos);
    box_missing  = box_missing || (r.path == "/objects/box/file" && r.text.find("not found") != std::string::npos);
  }
  CHECK_FALSE(tent_missing);
  CHECK(box_missing);
}
