// =====================================================================================
// tests/test_mission_io.cpp
// Developer: Snagar.Dev
//
// Role:
//   Tests for core/mission/io: load, save, schema check and mission checks 3-7.
//   Each test writes a small mission into its own temp folder, loads it, and looks for
//   the expected errors and warnings.
//
// Needs (set by CMake):
//   MX_SOURCE_DIR - the project folder, to find schema/ and examples/.
// =====================================================================================

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include <nlohmann/json.hpp>

#include <fmt/format.h>

#include "core/info.hpp"
#include "core/mission/io/json_write.hpp"
#include "core/mission/io/mission_io.hpp"
#include "core/util/utf8_path.hpp"

namespace fs = std::filesystem;
using nlohmann::ordered_json;
using namespace mx::mission::io;

namespace
{

// The project folder.
fs::path source_dir_cai()
{
  return fs::path(MX_SOURCE_DIR);
}

// One schema checker for all tests (loaded from the project's schema file).
const schema_checker_cai& checker_cai()
{
  static schema_checker_cai chk;
  static bool               loaded = [] {
    load_report r;
    return chk.load_cai(source_dir_cai() / "schema" / "mission.schema.json", r);
  }();
  (void)loaded;
  return chk;
}

// Reads a whole file.
std::string slurp_cai(const fs::path& p)
{
  std::ifstream     in(p, std::ios::binary);
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

// A fresh, empty temp folder for one test.
fs::path temp_dir_cai(const std::string& name)
{
  const fs::path dir = fs::temp_directory_path() / "missionx_tests" / name;
  fs::remove_all(dir);
  fs::create_directories(dir);
  return dir;
}

// Writes text to a file (creating folders).
void write_text_cai(const fs::path& file, const std::string& text)
{
  fs::create_directories(file.parent_path());
  std::ofstream out(file, std::ios::binary);
  out << text;
}

// A small valid mission: one leg, one task, one message.
ordered_json base_mission_cai()
{
  return ordered_json::parse(R"({
    "format": 20261209,
    "mission": { "id": "test", "title": "Test" },
    "start": { "lat": 35.0, "lon": -85.0 },
    "briefer": { "text": "Hello." },
    "flight_plan": {
      "legs": [
        {
          "id": "leg_1",
          "target": { "task": "land" },
          "on_start": [ { "action": "play_message", "message": "hello" } ],
          "tasks": [
            { "id": "land", "type": "location", "area": { "shape": "circle", "center": { "lat": 35.1, "lon": -85.1 }, "radius_m": 40 }, "on_ground": true }
          ]
        }
      ]
    },
    "messages": { "hello": { "text": "Hi" } }
  })");
}

// Writes a mission into a temp folder and loads it.
load_result load_json_cai(const std::string& test_name, const ordered_json& doc, const object_finder_cai* finder = nullptr)
{
  const fs::path file = temp_dir_cai(test_name) / "mission.json";
  write_text_cai(file, doc.dump(2));
  return load_mission_cai(file, checker_cai(), finder);
}

// True when the report has a result with this severity, at this path, whose text
// contains "part".
bool has_cai(const load_report& r, severity level, const std::string& path, const std::string& part)
{
  for (const auto& x : r.results)
    if (x.level == level && x.path == path && x.text.find(part) != std::string::npos)
      return true;
  return false;
}

// Prints the report when a check fails, to see what was found instead.
std::string dump_cai(const load_report& r)
{
  std::string out;
  for (const auto& x : r.results)
    out += std::string(x.level == severity::error ? "ERROR " : "WARN  ") + x.path + " : " + x.text + "\n";
  return out;
}

// fake_library_cai
// Role: a fake X-Plane library that knows one virtual path.
class fake_library_cai : public object_finder_cai
{
public:
  // True only for "lib/tent.obj".
  bool find_virtual_cai(const std::string& virtual_path) const override
  {
    return virtual_path == "lib/tent.obj";
  }
};

} // namespace


// -------------------------------------------------------------------------------------
// Load, save, schema
// -------------------------------------------------------------------------------------

TEST_CASE("mission io: schema loads from file, built-in copy is the fallback")
{
  CHECK(checker_cai().is_ready_cai());
  CHECK(checker_cai().source_cai().find("loaded file") == 0);

  schema_checker_cai fallback;
  load_report        r;
  CHECK(fallback.load_cai("/no/such/schema.json", r));
  CHECK(fallback.source_cai() == "using built-in copy");
  CHECK(has_cai(r, severity::warning, "/", "schema file not found"));
}

// 102 fix10: every save writes "made_with" (this build): left out when comparing with the source
std::string without_made_with_cai(const std::string& text)
{
  std::istringstream lines(text);
  std::string        line;
  std::string        kept;
  while (std::getline(lines, line))
    if (line.find("\"made_with\":") == std::string::npos)
      kept += line + "\n";
  if (!text.empty() && text.back() != '\n' && !kept.empty())
    kept.pop_back();
  return kept;
}

ordered_json without_made_with_cai(ordered_json doc)
{
  if (doc.contains("mission") && doc["mission"].is_object())
    doc["mission"].erase("made_with");
  return doc;
}

TEST_CASE("mission io: examples load without errors and save back unchanged")
{
  for (const char* name : { "random", "rescue_hidden_leg" })
  {
    CAPTURE(name);
    const fs::path in  = source_dir_cai() / "examples" / (std::string(name) + ".json");
    const fs::path out = temp_dir_cai(std::string("roundtrip_") + name) / "mission.json";

    auto res = load_mission_cai(in, checker_cai());
    INFO(dump_cai(res.report));
    CHECK(res.parsed);
    CHECK_FALSE(res.report.has_errors());

    auto sr = save_mission_cai(res.data, out);
    CHECK_FALSE(sr.has_errors());
    CHECK(slurp_cai(in) == without_made_with_cai(slurp_cai(out)));  // byte for byte, "//" comments included (102 fix10: but made_with)
  }
}

TEST_CASE("mission io: a comment stays with its key after an edit")
{
  auto doc = base_mission_cai();
  auto& tasks = doc["flight_plan"]["legs"][0]["tasks"];
  tasks.push_back(ordered_json::parse(R"({ "id": "extra", "//": "keep me", "type": "location",
                                          "area": { "shape": "circle", "radius_m": 10 }, "mandatory": false })"));
  auto res = load_json_cai("comment_edit", doc);

  // step 1: remove the first task, as the Designer would
  res.data.flight_plan.legs[0].tasks.erase(res.data.flight_plan.legs[0].tasks.begin());

  // step 2: save and look at the remaining task
  const fs::path out = temp_dir_cai("comment_edit_out") / "mission.json";
  save_mission_cai(res.data, out);
  const auto saved = ordered_json::parse(slurp_cai(out));
  const auto& t    = saved["flight_plan"]["legs"][0]["tasks"][0];
  CHECK(t["//"] == "keep me");
  CHECK(t.begin().key() == "id");
  CHECK(std::next(t.begin()).key() == "//");  // still right before "type"
}

TEST_CASE("mission io: JSON syntax errors give line and column")
{
  const fs::path file = temp_dir_cai("syntax") / "mission.json";
  write_text_cai(file, "{\n  \"format\": 20261209,\n  \"mission\": { \"id\": \"x\" \n}");
  auto res = load_mission_cai(file, checker_cai());
  CHECK_FALSE(res.parsed);
  CHECK(has_cai(res.report, severity::error, "/", "line 4, column 2"));
}

TEST_CASE("mission io: schema errors are clear and listed once")
{
  auto doc = base_mission_cai();
  doc["format"]                                         = 1;
  doc["extra"]                                          = true;
  doc["mission"]["id"]                                  = "Bad Id";
  doc["flight_plan"]["legs"][0]["tasks"][0]["hold_sec"] = "x";
  doc["flight_plan"]["legs"][0]["on_start"][0]["action"] = "play_mesage";

  auto res = load_json_cai("schema_errors", doc);
  INFO(dump_cai(res.report));
  CHECK(has_cai(res.report, severity::error, "/", "unknown key 'extra'"));
  CHECK(has_cai(res.report, severity::error, "/format", "unknown format 1"));
  CHECK(has_cai(res.report, severity::error, "/mission/id", "lowercase letters"));
  CHECK(has_cai(res.report, severity::error, "/flight_plan/legs/0/tasks/0/hold_sec", "wrong type"));
  CHECK(has_cai(res.report, severity::error, "/flight_plan/legs/0/on_start/0/action", "not one of the allowed values"));
  CHECK(res.report.error_count() == 5);  // the reader does not list the same places again
}

TEST_CASE("mission io: duplicate keys")
{
  const fs::path file = temp_dir_cai("dup_keys") / "mission.json";
  std::string    text = base_mission_cai().dump(2);
  // step 1: a second "hello" message and a second "//" comment in the same object
  text.replace(text.find("\"messages\": {"), 13,
               "\"messages\": {\n \"//\": \"a\", \"//\": \"b\",\n \"hello\": { \"text\": \"first\" },");
  write_text_cai(file, text);

  auto res = load_mission_cai(file, checker_cai());
  INFO(dump_cai(res.report));
  CHECK(has_cai(res.report, severity::error, "/messages/hello", "appears twice"));
  CHECK(has_cai(res.report, severity::warning, "/messages///", "comment key"));
}

// -------------------------------------------------------------------------------------
// Checks 3-7
// -------------------------------------------------------------------------------------

TEST_CASE("mission checks: duplicate ids and broken links")
{
  auto  doc  = base_mission_cai();
  auto& legs = doc["flight_plan"]["legs"];
  legs.push_back(legs[0]);  // duplicate leg id
  auto& t = legs[0]["tasks"];
  t.push_back(t[0]);        // duplicate task id
  t[0]["depends_on"] = { "nope" };
  legs[0]["success"]  = ordered_json::parse(R"({ "any_of": ["land", "ghost"] })");
  legs[0]["on_success"] = ordered_json::parse(R"([ { "action": "start_leg", "leg": "leg_9" },
                                                   { "action": "play_message", "message": "bye" } ])");
  legs[0]["markers"] = ordered_json::parse(R"([ { "object": "flag", "at": "target" } ])");

  auto res = load_json_cai("links", doc);
  INFO(dump_cai(res.report));
  CHECK(has_cai(res.report, severity::error, "/flight_plan/legs/1/id", "duplicate leg id"));
  CHECK(has_cai(res.report, severity::error, "/flight_plan/legs/0/tasks/1/id", "duplicate task id"));
  CHECK(has_cai(res.report, severity::error, "/flight_plan/legs/0/tasks/0/depends_on/0", "unknown task 'nope'"));
  CHECK(has_cai(res.report, severity::error, "/flight_plan/legs/0/success/any_of/1", "unknown task 'ghost'"));
  CHECK(has_cai(res.report, severity::error, "/flight_plan/legs/0/on_success/0/leg", "unknown leg 'leg_9'"));
  CHECK(has_cai(res.report, severity::error, "/flight_plan/legs/0/on_success/1/message", "unknown message 'bye'"));
  CHECK(has_cai(res.report, severity::error, "/flight_plan/legs/0/markers/0/object", "unknown 3D object 'flag'"));
}

TEST_CASE("mission checks: task rules")
{
  auto  doc   = base_mission_cai();
  auto& tasks = doc["flight_plan"]["legs"][0]["tasks"];
  tasks[0]["area"]["radius_nm"] = 1;  // both radius_m and radius_nm
  tasks.push_back(ordered_json::parse(R"({ "id": "a", "type": "location", "depends_on": ["b"],
                                          "area": { "shape": "circle", "radius_m": 5 } })"));
  tasks.push_back(ordered_json::parse(R"({ "id": "b", "type": "location", "depends_on": ["a"],
                                          "area": { "shape": "circle", "radius_m": 5, "agl_ft": { "min": 50, "max": 10 } } })"));
  tasks.push_back(ordered_json::parse(R"({ "id": "c", "type": "location", "depends_on": ["c"],
                                          "area": { "shape": "circle", "radius_m": 5 } })"));
  tasks.push_back(ordered_json::parse(R"({ "id": "lh", "type": "land_hover", "at": { "lat": 35.1, "lon": -85.1 }, "hover": { "radius_m": 600 } })"));

  auto res = load_json_cai("task_rules", doc);
  INFO(dump_cai(res.report));
  CHECK(has_cai(res.report, severity::error, "/flight_plan/legs/0/tasks/0/area", "exactly one"));
  CHECK(has_cai(res.report, severity::error, "/flight_plan/legs/0/tasks/2/depends_on", "loop"));
  CHECK(has_cai(res.report, severity::error, "/flight_plan/legs/0/tasks/2/area/agl_ft", "larger than"));
  CHECK(has_cai(res.report, severity::error, "/flight_plan/legs/0/tasks/3/depends_on/0", "depends on itself"));
  CHECK(has_cai(res.report, severity::error, "/flight_plan/legs/0/tasks/4", "smaller than the landing radius"));
}

// 102 fix7: "hover": { "allowed": false }: landing only (the schema knows it; no hover-vs-land rule)
TEST_CASE("mission checks: a land_hover with landing only")
{
  auto  doc   = base_mission_cai();
  auto& tasks = doc["flight_plan"]["legs"][0]["tasks"];
  tasks.push_back(ordered_json::parse(R"({ "id": "lh", "type": "land_hover", "at": { "lat": 35.1, "lon": -85.1 },
                                          "hover": { "allowed": false }, "land": { "radius_m": 20 } })"));
  auto res = load_json_cai("land_only", doc);
  INFO(dump_cai(res.report));
  CHECK_FALSE(res.report.has_errors());
  REQUIRE(res.parsed);
  const auto& task = res.data.flight_plan.legs[0].tasks.back();
  const auto* lh   = std::get_if<mx::mission::task_land_hover>(&task.kind);
  REQUIRE(lh != nullptr);
  CHECK_FALSE(mx::mission::hover_allowed_cai(*lh));
}

TEST_CASE("mission checks: success rule and task use")
{
  auto  doc   = base_mission_cai();
  auto& leg   = doc["flight_plan"]["legs"][0];
  leg["tasks"].push_back(ordered_json::parse(R"({ "id": "side", "type": "location",
                                                 "area": { "shape": "circle", "radius_m": 5 } })"));
  leg["success"] = "land";

  auto res = load_json_cai("task_use", doc);
  INFO(dump_cai(res.report));
  CHECK(has_cai(res.report, severity::warning, "/flight_plan/legs/0/tasks/1", "has no effect"));

  // No success rule and no mandatory task: the leg can never succeed.
  auto doc2 = base_mission_cai();
  doc2["flight_plan"]["legs"][0]["tasks"][0]["mandatory"] = false;
  auto res2 = load_json_cai("task_use_2", doc2);
  INFO(dump_cai(res2.report));
  CHECK(has_cai(res2.report, severity::warning, "/flight_plan/legs/0", "no mandatory task"));   // build 47: a warning (the leg ends at once)

  // build 49 (N3): a waypoint (not mandatory, any height) has no "no effect" warning
  auto doc3 = base_mission_cai();
  doc3["flight_plan"]["legs"][0]["tasks"].push_back(ordered_json::parse(R"({ "id": "waypoint_1", "type": "location", "mandatory": false,
                                                 "area": { "shape": "circle", "radius_m": 3704 } })"));
  auto res3 = load_json_cai("task_use_3", doc3);
  INFO(dump_cai(res3.report));
  CHECK_FALSE(has_cai(res3.report, severity::warning, "/flight_plan/legs/0/tasks/1", "has no effect"));
}

TEST_CASE("mission checks: leg flow")
{
  // step 1: a hidden leg nothing starts -> warning; next leg in order is reached
  auto  doc  = base_mission_cai();
  auto& legs = doc["flight_plan"]["legs"];
  auto  leg2 = legs[0];
  leg2["id"] = "leg_2";
  leg2.erase("on_start");
  auto leg3      = leg2;
  leg3["id"]     = "leg_3";
  leg3["hidden"] = true;
  legs[0]["on_success"] = ordered_json::parse(R"([ { "action": "start_leg", "leg": "leg_2" } ])");
  leg2["on_success"]    = ordered_json::parse(R"([ { "action": "end_mission", "result": "success" } ])");
  legs.push_back(leg2);
  legs.push_back(leg3);

  auto res = load_json_cai("flow", doc);
  INFO(dump_cai(res.report));
  CHECK_FALSE(res.report.has_errors());
  CHECK(has_cai(res.report, severity::warning, "/flight_plan/legs/2", "can never be reached"));

  // step 2: a leg that only starts itself again: the mission can never end
  auto doc2 = base_mission_cai();
  doc2["flight_plan"]["legs"][0]["on_success"] = ordered_json::parse(R"([ { "action": "start_leg", "leg": "leg_1" } ])");
  auto res2 = load_json_cai("flow_2", doc2);
  INFO(dump_cai(res2.report));
  CHECK(has_cai(res2.report, severity::error, "/flight_plan", "can never end"));
}

TEST_CASE("mission checks: files and paths")
{
  // step 1: a mission folder with one sound and one physical object
  const fs::path dir = temp_dir_cai("files");
  write_text_cai(dir / "sound" / "leg01" / "hi.mp3", "x");
  write_text_cai(dir / "obj" / "box.obj", "x");

  auto doc = base_mission_cai();
  doc["mission"]["image"]           = "/abs/picture.png";
  doc["messages"]["hello"]["sound"] = "leg01/hi.mp3";
  doc["messages"]["other"]          = ordered_json::parse(R"({ "text": "x", "sound": "../outside.mp3" })");
  doc["objects"] = ordered_json::parse(R"({ "box": { "file": "box.obj" },
                                            "tent": { "file": "lib/tent.obj" },
                                            "gone": { "file": "nothing.obj" } })");
  doc["flight_plan"]["legs"][0]["instances"] = ordered_json::parse(R"([ { "id": "i1", "object": "box",  "at": "target" },
                                              { "id": "i2", "object": "tent", "at": "target" } ])");
  doc["instances"] = ordered_json::parse(R"([ { "id": "i3", "object": "gone", "at": { "lat": 35.0, "lon": -85.0 } },
                                              { "id": "i4", "object": "box",  "at": "target" } ])");
  write_text_cai(dir / "mission.json", doc.dump(2));

  fake_library_cai lib;
  auto             res = load_mission_cai(dir / "mission.json", checker_cai(), &lib);
  INFO(dump_cai(res.report));

  // step 2: what we expect
  CHECK(res.report.error_count() == 1);
  CHECK(has_cai(res.report, severity::error, "/instances/1/at", "only works inside a leg"));
  CHECK(has_cai(res.report, severity::warning, "/mission/image", "absolute path"));
  CHECK_FALSE(has_cai(res.report, severity::warning, "/messages/hello/sound", "not found"));  // found in sound/leg01/
  CHECK(has_cai(res.report, severity::warning, "/messages/other/sound", "outside the mission folder"));
  CHECK_FALSE(has_cai(res.report, severity::warning, "/objects/box/file", "not found"));      // physical, obj/
  CHECK_FALSE(has_cai(res.report, severity::warning, "/objects/tent/file", "not found"));     // virtual (library)
  CHECK(has_cai(res.report, severity::warning, "/objects/gone/file", "not found"));
  CHECK(has_cai(res.report, severity::warning, "/messages/other", "never played"));
}

TEST_CASE("mission checks: a generated mission finds the template's shared files")
{
  const fs::path root = temp_dir_cai("generated_root");
  write_text_cai(root / "sound" / "shared.mp3", "x");

  auto doc = base_mission_cai();
  doc["messages"]["hello"]["sound"] = "shared.mp3";
  const fs::path file = root / "generated" / "run_01" / "mission.json";
  write_text_cai(file, doc.dump(2));

  auto res = load_mission_cai(file, checker_cai());
  INFO(dump_cai(res.report));
  CHECK_FALSE(has_cai(res.report, severity::warning, "/messages/hello/sound", "not found"));
}

TEST_CASE("mission checks: more than one mandatory task gives a warning")
{
  auto  doc   = base_mission_cai();
  auto& tasks = doc["flight_plan"]["legs"][0]["tasks"];
  tasks.push_back(ordered_json::parse(R"({ "id": "hover", "type": "land_hover", "at": { "lat": 35.1, "lon": -85.1 }, "mandatory": true })"));

  auto res = load_json_cai("two_mandatory", doc);
  INFO(dump_cai(res.report));
  CHECK(has_cai(res.report, severity::warning, "/flight_plan/legs/0", "2 mandatory tasks (land, hover)"));

  // With a success rule the mandatory flag does not matter: no warning.
  doc["flight_plan"]["legs"][0]["success"] = ordered_json::parse(R"({ "all_of": ["land", "hover"] })");
  auto res2 = load_json_cai("two_mandatory_2", doc);
  INFO(dump_cai(res2.report));
  CHECK_FALSE(has_cai(res2.report, severity::warning, "/flight_plan/legs/0", "mandatory tasks"));
}

TEST_CASE("mission checks: positions taken from a leg, a task or a trigger")
{
  auto doc = base_mission_cai();
  doc["triggers"] = ordered_json::parse(R"([ { "id": "near", "when": { "type": "location",
      "area": { "shape": "circle", "radius_nm": 2 } }, "actions": [ { "action": "play_message", "message": "hello" } ] } ])");
  doc["objects"]   = ordered_json::parse(R"({ "box": { "file": "box.obj" } })");
  doc["instances"] = ordered_json::parse(R"([
      { "id": "a", "object": "box", "at": { "leg_target": "leg_1" } },
      { "id": "b", "object": "box", "at": { "leg": "leg_1", "task": "land" } },
      { "id": "c", "object": "box", "at": { "trigger": "near" } },
      { "id": "d", "object": "box", "at": { "leg": "leg_1", "task": "nope" } },
      { "id": "e", "object": "box", "at": { "trigger": "far_away" } },
      { "id": "f", "object": "box", "at": { "leg_target": "leg_7" } } ])");

  auto res = load_json_cai("positions", doc);
  INFO(dump_cai(res.report));
  CHECK(res.report.error_count() == 3);
  CHECK(has_cai(res.report, severity::error, "/instances/3/at/task", "unknown task 'nope' in leg 'leg_1'"));
  CHECK(has_cai(res.report, severity::error, "/instances/4/at/trigger", "unknown trigger 'far_away'"));
  CHECK(has_cai(res.report, severity::error, "/instances/5/at/leg_target", "unknown leg 'leg_7'"));

  // The positions survive a save.
  const fs::path out = temp_dir_cai("positions_out") / "mission.json";
  save_mission_cai(res.data, out);
  const auto saved = ordered_json::parse(slurp_cai(out));
  CHECK(saved["instances"][1]["at"] == ordered_json::parse(R"({ "leg": "leg_1", "task": "land" })"));
  CHECK(saved["instances"][2]["at"] == ordered_json::parse(R"({ "trigger": "near" })"));
}

TEST_CASE("mission checks: positions relative to the plane, and offsets")
{
  auto  doc = base_mission_cai();
  auto& leg = doc["flight_plan"]["legs"][0];
  doc["objects"] = ordered_json::parse(R"({ "crate": { "file": "crate.obj" } })");
  leg["instances"] = ordered_json::parse(R"([
      { "id": "cargo_1", "object": "crate",
        "at": { "plane": true, "offset": { "bearing_deg": 90, "bearing_from": "plane_heading", "distance_m": 1, "plus_wing_span": 0.5 } },
        "heading_deg": 0, "heading_from": "plane_heading" },
      { "id": "cargo_2", "object": "crate", "at": { "plane": true } },
      { "id": "cargo_3", "object": "crate", "at": { "leg_target": "leg_1", "offset": { "bearing_deg": 180, "distance_m": 25 } } } ])");

  auto res = load_json_cai("plane_positions", doc);
  INFO(dump_cai(res.report));
  CHECK_FALSE(res.report.has_errors());
  CHECK(has_cai(res.report, severity::warning, "/flight_plan/legs/0/instances/1/at", "inside the plane"));

  // step 1: the model
  const auto& in = res.data.flight_plan.legs[0].instances;
  REQUIRE(in.size() == 3);
  CHECK(in[0].at.plane);
  REQUIRE(in[0].at.offset);
  CHECK(*in[0].at.offset->plus_wing_span == doctest::Approx(0.5));
  CHECK(*in[0].at.offset->bearing_from == mx::mission::bearing_ref::plane_heading);
  CHECK(*in[0].heading_from == mx::mission::bearing_ref::plane_heading);
  CHECK(*in[2].at.leg_target == "leg_1");

  // step 2: a save keeps everything
  const fs::path out = temp_dir_cai("plane_positions_out") / "mission.json";
  save_mission_cai(res.data, out);
  const auto saved = ordered_json::parse(slurp_cai(out));
  CHECK(saved["flight_plan"]["legs"][0]["instances"] == leg["instances"]);

  // step 3: the plane is not allowed as an area center (the schema refuses it)
  auto doc2 = base_mission_cai();
  doc2["flight_plan"]["legs"][0]["tasks"][0]["area"]["center"] = ordered_json::parse(R"({ "plane": true })");
  auto res2 = load_json_cai("plane_in_area", doc2);
  CHECK(res2.report.has_errors());
}

// -------------------------------------------------------------------------------------
// Step 5: more load / save coverage
// -------------------------------------------------------------------------------------

TEST_CASE("mission io: every field type comes back unchanged after a save")
{
  // step 1: a mission that uses the less common forms
  auto doc = ordered_json::parse(R"({
    "format": 20261209,
    "mission": { "id": "all_fields", "title": "All fields",
                 "start_time": { "day_of_year": 12, "hour": 7, "minute": 45 } },
    "start": { "lat": 35.0, "lon": -85.0, "elev_ft": 683.5, "heading_deg": 18, "cold_and_dark": true },
    "briefer": { "text": { "file": "briefer.md" } },
    "variables": { "flag": true, "count": 3, "ratio": 0.25, "name": "abc" },
    "scoring": { "pitch_deg": { "best": { "min": -10, "max": 15, "weight": 0.5 } } },
    "flight_plan": {
      "gps": { "add_waypoints": false },
      "legs": [
        {
          "id": "leg_1",
          "description": ["line 1", "", "line 3"],
          "target": { "task": "poly" },
          "tasks": [
            { "id": "poly", "type": "location", "subject": "camera",
              "area": { "shape": "polygon",
                        "points": [ { "lat": 35.1, "lon": -85.1 }, { "lat": 35.2, "lon": -85.1 }, { "lat": 35.2, "lon": -85.2 } ],
                        "elev_ft": { "min": 100, "max": 900 } },
              "hold_sec": 2.5 },
            { "id": "other", "type": "location", "area": { "shape": "circle", "center": { "lat": 35.1, "lon": -85.1 }, "radius_nm": 1.5 }, "mandatory": false }
          ],
          "success": { "all_of": [ "poly", { "not": "other" } ] },
          "on_success": [ { "action": "set_variable", "name": "count", "value": 4 },
                          { "action": "set_variable", "name": "ratio", "value": 0.75 },
                          { "action": "set_variable", "name": "flag", "value": false },
                          { "action": "set_variable", "name": "name", "value": "done" },
                          { "action": "end_mission", "result": "success" } ]
        }
      ]
    },
    "triggers": [ { "id": "t1", "when": { "type": "location", "area": { "shape": "circle", "radius_m": 10 }, "on_ground": true },
                    "repeat": true, "actions": [ { "action": "reveal_leg", "leg": "leg_1" } ] } ]
  })");
  auto res = load_json_cai("all_fields", doc);
  INFO(dump_cai(res.report));
  CHECK_FALSE(res.report.has_errors());

  // step 2: the value types survive the read
  REQUIRE(res.data.variables.size() == 4);
  CHECK(res.data.variables[0].val.type == mx::mission::value::kind::boolean);
  CHECK(res.data.variables[1].val.type == mx::mission::value::kind::integer);
  CHECK(res.data.variables[2].val.type == mx::mission::value::kind::number);
  CHECK(res.data.variables[3].val.type == mx::mission::value::kind::text);

  // step 3: save and compare the whole document
  const fs::path out = temp_dir_cai("all_fields_out") / "mission.json";
  CHECK_FALSE(save_mission_cai(res.data, out).has_errors());
  CHECK(without_made_with_cai(ordered_json::parse(slurp_cai(out))) == doc);
}

TEST_CASE("mission io: an external schema for another format falls back to the built-in copy")
{
  const fs::path dir    = temp_dir_cai("old_schema");
  auto           schema = ordered_json::parse(slurp_cai(source_dir_cai() / "schema" / "mission.schema.json"));
  schema["properties"]["format"]["const"] = 20200101;
  write_text_cai(dir / "mission.schema.json", schema.dump(2));

  schema_checker_cai chk;
  load_report        r;
  CHECK(chk.load_cai(dir / "mission.schema.json", r));
  CHECK(chk.source_cai() == "using built-in copy");
  CHECK(has_cai(r, severity::warning, "/", "not for format 20261209"));

  // A schema file that is not valid JSON falls back too.
  write_text_cai(dir / "broken.json", "{ not json");
  schema_checker_cai chk2;
  load_report        r2;
  CHECK(chk2.load_cai(dir / "broken.json", r2));
  CHECK(chk2.source_cai() == "using built-in copy");
}

TEST_CASE("mission io: a broken mission still loads as far as possible (Designer)")
{
  auto  doc   = base_mission_cai();
  auto& tasks = doc["flight_plan"]["legs"][0]["tasks"];
  tasks.push_back(ordered_json::parse(R"({ "id": "bad", "type": "teleport" })"));      // unknown type
  tasks.push_back(ordered_json::parse(R"({ "id": "good", "type": "location",
                                          "area": { "shape": "circle", "radius_m": 5 } })"));
  doc["flight_plan"]["legs"][0]["title"] = 42;                                          // wrong type

  auto res = load_json_cai("partial", doc);
  INFO(dump_cai(res.report));
  CHECK(res.report.has_errors());
  REQUIRE(res.data.flight_plan.legs.size() == 1);
  const auto& leg = res.data.flight_plan.legs[0];
  CHECK(leg.id == "leg_1");
  CHECK_FALSE(leg.title.has_value());           // the bad value is skipped
  REQUIRE(leg.tasks.size() == 2);               // "land" and "good"; only "bad" is lost
  CHECK(leg.tasks[0].id == "land");
  CHECK(leg.tasks[1].id == "good");
  CHECK(res.data.messages.size() == 1);         // the rest of the mission is still there
}

TEST_CASE("mission io: UTF-8 text and a non-ASCII file name")
{
  const fs::path dir  = temp_dir_cai("utf8");
  const fs::path file = dir / mx::util::from_utf8_cai("mission_z\xC3\xBCrich_\xE2\x9C\x88.json");  // mission_zürich_✈.json

  auto doc = base_mission_cai();
  doc["mission"]["title"]          = "Z\xC3\xBCrich \xE2\x9C\x88 Gen\xC3\xA8ve";               // Zürich ✈ Genève
  doc["messages"]["hello"]["text"] = "Caf\xC3\xA9 \xE2\x80\x94 \xE6\x97\xA5\xE6\x9C\xAC";      // Café — 日本
  write_text_cai(file, doc.dump(2, ' ', false));

  auto res = load_mission_cai(file, checker_cai());
  INFO(dump_cai(res.report));
  CHECK_FALSE(res.report.has_errors());
  CHECK(res.data.info.title == "Z\xC3\xBCrich \xE2\x9C\x88 Gen\xC3\xA8ve");

  // Saved as plain UTF-8 (no \u escapes), and read back the same.
  const fs::path out = dir / mx::util::from_utf8_cai("saved_\xE2\x9C\x88.json");
  CHECK_FALSE(save_mission_cai(res.data, out).has_errors());
  const std::string text = slurp_cai(out);
  CHECK(text.find("Z\xC3\xBCrich \xE2\x9C\x88") != std::string::npos);
  CHECK(text.find("\\u") == std::string::npos);
  CHECK(without_made_with_cai(ordered_json::parse(text)) == doc);
}

TEST_CASE("mission io: saving to a folder that does not exist returns an error")
{
  auto res = load_json_cai("save_fail", base_mission_cai());
  const fs::path out = temp_dir_cai("save_fail_out") / "no_such_folder" / "mission.json";

  load_report r;
  CHECK_NOTHROW(r = save_mission_cai(res.data, out));
  CHECK(has_cai(r, severity::error, "/", "cannot write file"));
  CHECK_FALSE(fs::exists(out));
}

TEST_CASE("mission io: a save leaves no .tmp file and replaces the old file")
{
  auto           res = load_json_cai("save_tmp", base_mission_cai());
  const fs::path out = temp_dir_cai("save_tmp_out") / "mission.json";
  write_text_cai(out, "old content");

  CHECK_FALSE(save_mission_cai(res.data, out).has_errors());
  CHECK_FALSE(fs::exists(fs::path(out).concat(".tmp")));
  CHECK(slurp_cai(out).find("old content") == std::string::npos);
  CHECK(ordered_json::parse(slurp_cai(out))["mission"]["id"] == "test");
}

// build 99: the deck shows a leg's title on one line: a long title gets a warning
TEST_CASE("mission checks: a long leg title (build 99)")
{
  auto doc = base_mission_cai();
  doc["flight_plan"]["legs"][0]["title"] = "Fly to the small field by the river, then follow the valley north to the old mill";
  auto res = load_json_cai("long_title", doc);
  INFO(dump_cai(res.report));
  CHECK(has_cai(res.report, severity::warning, "/flight_plan/legs/0/title", "one line"));
  doc["flight_plan"]["legs"][0]["title"] = "Fly to the river field";
  auto res2 = load_json_cai("short_title", doc);
  CHECK_FALSE(has_cai(res2.report, severity::warning, "/flight_plan/legs/0/title", "one line"));
}


// 102 fix2: flight_plan.legs_shown: read, written back, and checked by the schema
TEST_CASE("mission io: flight_plan.legs_shown (102 fix2)")
{
  auto doc = base_mission_cai();
  doc["flight_plan"]["legs_shown"] = "one_by_one";
  auto res = load_json_cai("legs_shown", doc);
  INFO(dump_cai(res.report));
  REQUIRE(res.parsed);
  CHECK(res.data.flight_plan.legs_shown.value_or("") == "one_by_one");
  const fs::path out = temp_dir_cai("legs_shown_out") / "mission.json";
  CHECK_FALSE(save_mission_cai(res.data, out).has_errors());
  CHECK(slurp_cai(out).find("\"legs_shown\": \"one_by_one\"") != std::string::npos);
  doc["flight_plan"]["legs_shown"] = "sometimes";
  CHECK(load_json_cai("legs_shown_bad", doc).report.has_errors());
}


// 102 fix10: every written mission says which build wrote it; the reader keeps it
TEST_CASE("mission io: made_with is written and read")
{
  auto doc = base_mission_cai();
  doc["mission"]["made_with"] = "v4.0.0 build 1";
  auto res = load_json_cai("made_with", doc);
  INFO(dump_cai(res.report));
  CHECK_FALSE(res.report.has_errors());
  REQUIRE(res.parsed);
  REQUIRE(res.data.info.made_with.has_value());
  CHECK(*res.data.info.made_with == "v4.0.0 build 1");
  const auto written = mx::mission::io::write_mission_cai(res.data);
  CHECK(written["mission"]["made_with"] == mx::info::short_version_text_cai());
}


// 102 fix12: a target's "no_help_within_nm" is read and written
TEST_CASE("mission io: a target's no_help_within_nm")
{
  auto doc = base_mission_cai();
  doc["flight_plan"]["legs"][0]["target"]["no_help_within_nm"] = 5;
  auto res = load_json_cai("no_help", doc);
  INFO(dump_cai(res.report));
  CHECK_FALSE(res.report.has_errors());
  REQUIRE(res.parsed);
  REQUIRE(res.data.flight_plan.legs[0].target.no_help_within_nm.has_value());
  CHECK(*res.data.flight_plan.legs[0].target.no_help_within_nm == doctest::Approx(5.0));
  const auto written = mx::mission::io::write_mission_cai(res.data);
  CHECK(written["flight_plan"]["legs"][0]["target"]["no_help_within_nm"] == 5.0);
}

TEST_CASE("info: the stage is in every version text, once (102 fix21)")
{
  const std::string stage = mx::info::k_stage;
  CHECK_FALSE(stage.empty());   // this build is not a release
  auto lmbda_count = [&stage](const std::string& text) {
    int         count = 0;
    std::size_t at    = 0;
    while ((at = text.find(stage, at)) != std::string::npos)
    {
      ++count;
      at += stage.size();
    }
    return count;
  };
  CHECK(lmbda_count(mx::info::version_text_cai()) == 1);
  CHECK(lmbda_count(mx::info::short_version_text_cai()) == 1);
  CHECK(mx::info::short_version_text_cai().rfind(fmt::format("v{} {} build {}", mx::info::k_version, stage, mx::info::k_build), 0) == 0);
  CHECK(mx::info::stage_suffix_cai() == " (" + stage + ")");
}

// 114: the weather is kept in the mission file (and passes the schema)
TEST_CASE("mission io: the weather saves and loads (114)")
{
  const fs::path in  = source_dir_cai() / "examples" / "random.json";
  const fs::path out = temp_dir_cai("weather") / "mission.json";
  auto           res = load_mission_cai(in, checker_cai());
  REQUIRE(res.parsed);
  mx::mission::mission_info::weather_info weather;
  weather.name        = "Invented";
  weather.change_mode = 5;
  weather.values      = { { "sim/weather/region/rain_percent", "0.25" }, { "sim/weather/region/cloud_type", "1.,2.,3." } };   // invented
  res.data.info.weather = weather;
  CHECK_FALSE(save_mission_cai(res.data, out).has_errors());
  auto again = load_mission_cai(out, checker_cai());
  INFO(dump_cai(again.report));
  CHECK_FALSE(again.report.has_errors());
  REQUIRE(again.data.info.weather);
  CHECK(again.data.info.weather->name == "Invented");
  CHECK(again.data.info.weather->change_mode == 5);
  CHECK(again.data.info.weather->values.size() == 2);
}
