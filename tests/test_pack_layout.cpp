// =====================================================================================
// tests/test_pack_layout.cpp
// Developer: Snagar.Dev
//
// Role:
//   Build 32: the mission pack layout (<pack>/mission/<pack>.json, paths from the pack
//   folder), the random pack install / update, and the default marker object.
// =====================================================================================

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <cstdint>
#include <string>
#include <vector>

#include "core/designer/edit_ops.hpp"
#include "core/designer/mission_list.hpp"
#include "core/mission/defaults.hpp"
#include "core/mission/io/paths.hpp"
#include "core/mission/io/random_pack.hpp"
#include "core/util/zip_reader.hpp"

namespace fs = std::filesystem;
namespace io = mx::mission::io;

namespace
{

void touch_cai(const fs::path& f, const std::string& text = "{}")
{
  fs::create_directories(f.parent_path());
  std::ofstream(f) << text;
}

fs::path fresh_dir_cai(const char* name)
{
  const auto d = fs::temp_directory_path() / name;
  fs::remove_all(d);
  fs::create_directories(d);
  return d;
}

} // namespace

TEST_CASE("pack layout: paths start at the pack folder")
{
  const fs::path root = fs::path("/x") / "missionx_v4";
  auto           f    = io::folders_for_file_cai(root / "cairo" / "mission" / "cairo.json");
  CHECK(f.mission_dir == root / "cairo");
  CHECK(f.root_dir == root / "cairo");
  CHECK(io::pack_folder_cai(root / "cairo" / "mission" / "cairo.json") == root / "cairo");
  f = io::folders_for_file_cai(root / "old" / "mission.json");   // old layout: the same folder
  CHECK(f.mission_dir == root / "old");
  CHECK(io::pack_mission_file_cai(root / "cairo") == root / "cairo" / "mission" / "cairo.json");

  // a marker path from another pack is found from the pack folder
  const auto d = fresh_dir_cai("mx_pack_paths");
  touch_cai(d / "random" / "obj" / "land_hover01.obj", "A\n800\nOBJ\n");
  touch_cai(d / "random" / "obj" / "marker_five_parts_02.obj", "A\n800\nOBJ\n");   // build 47: the target marker
  touch_cai(d / "cairo" / "mission" / "cairo.json");
  io::load_report r;
  const auto      got = io::resolve_file_cai(io::folders_for_file_cai(d / "cairo" / "mission" / "cairo.json"), io::file_kind::object,
                                             io::k_default_marker_file, nullptr, "/objects/0/file", r);
  CHECK(got.how == io::found_as::physical_path);
  CHECK(r.results.empty());
  fs::remove_all(d);
}

TEST_CASE("pack layout: finding a pack's mission files")
{
  const auto d = fresh_dir_cai("mx_pack_find");
  touch_cai(d / "good" / "mission" / "good.json");
  touch_cai(d / "renamed" / "mission" / "old_name.json");
  touch_cai(d / "many" / "mission" / "a.json");
  touch_cai(d / "many" / "mission" / "b.json");
  touch_cai(d / "legacy" / "mission.json");
  touch_cai(d / "random" / "mission" / "random.json");
  touch_cai(d / "random" / "mission" / "random_2.json");
  fs::create_directories(d / "empty");

  using st = io::pack_missions::state;
  CHECK(io::find_pack_missions_cai(d / "good").how == st::ok);
  CHECK(io::find_pack_missions_cai(d / "renamed").how == st::name_differs);
  CHECK(io::find_pack_missions_cai(d / "many").how == st::several);
  CHECK(io::find_pack_missions_cai(d / "many").files.size() == 2);
  CHECK(io::find_pack_missions_cai(d / "legacy").how == st::old_layout);
  CHECK(io::find_pack_missions_cai(d / "random").how == st::random);
  CHECK(io::find_pack_missions_cai(d / "random").files.size() == 2);
  CHECK(io::find_pack_missions_cai(d / "empty").how == st::none);

  CHECK(io::layout_warning_cai(d / "good" / "mission" / "good.json").empty());
  CHECK_FALSE(io::layout_warning_cai(d / "renamed" / "mission" / "old_name.json").empty());
  CHECK_FALSE(io::layout_warning_cai(d / "legacy" / "mission.json").empty());
  CHECK(io::layout_warning_cai(d / "random" / "mission" / "random_2.json").empty());

  // the Open list: one row per mission file, layout remarks as notes
  const auto list = mx::designer::list_missions_cai(d);
  int        notes = 0;
  for (const auto& e : list)
    notes += e.note.empty() ? 0 : 1;
  CHECK(list.size() == 7);   // good, renamed, many x2, legacy, random x2
  CHECK(notes == 4);         // renamed, many x2, legacy
  fs::remove_all(d);
}

namespace
{

// A small zip writer for the tests: "stored" entries, plus raw entries given as they are.
struct test_zip
{
  struct item
  {
    std::string   name;
    std::string   data;       // as stored in the zip
    std::uint16_t method{ 0 };
    std::uint32_t crc{ 0 };
    std::uint32_t size{ 0 };
  };
  std::vector<item> items;

  static std::uint32_t crc_cai(const std::string& d)
  {
    std::uint32_t c = 0xFFFFFFFFu;
    for (unsigned char b : d)
    {
      c ^= b;
      for (int k = 0; k < 8; ++k)
        c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
  }
  void add_cai(const std::string& name, const std::string& data) { items.push_back({ name, data, 0, crc_cai(data), static_cast<std::uint32_t>(data.size()) }); }

  static void u16(std::string& s, unsigned v) { s += static_cast<char>(v & 0xFF); s += static_cast<char>((v >> 8) & 0xFF); }
  static void u32(std::string& s, std::uint32_t v) { u16(s, v & 0xFFFF); u16(s, v >> 16); }

  std::string bytes_cai() const
  {
    std::string out, cd;
    for (const auto& it : items)
    {
      const auto off = static_cast<std::uint32_t>(out.size());
      u32(out, 0x04034b50); u16(out, 20); u16(out, 0); u16(out, it.method); u16(out, 0); u16(out, 0);
      u32(out, it.crc); u32(out, static_cast<std::uint32_t>(it.data.size())); u32(out, it.size);
      u16(out, static_cast<unsigned>(it.name.size())); u16(out, 0);
      out += it.name + it.data;
      u32(cd, 0x02014b50); u16(cd, 20); u16(cd, 20); u16(cd, 0); u16(cd, it.method); u16(cd, 0); u16(cd, 0);
      u32(cd, it.crc); u32(cd, static_cast<std::uint32_t>(it.data.size())); u32(cd, it.size);
      u16(cd, static_cast<unsigned>(it.name.size())); u16(cd, 0); u16(cd, 0); u16(cd, 0); u16(cd, 0); u32(cd, 0); u32(cd, off);
      cd += it.name;
    }
    const auto cd_off = static_cast<std::uint32_t>(out.size());
    out += cd;
    u32(out, 0x06054b50); u16(out, 0); u16(out, 0); u16(out, static_cast<unsigned>(items.size())); u16(out, static_cast<unsigned>(items.size()));
    u32(out, static_cast<std::uint32_t>(cd.size())); u32(out, cd_off); u16(out, 0);
    return out;
  }
};

} // namespace

TEST_CASE("zip reader: stored and deflate entries, checksums, unsafe names")
{
  test_zip z;
  z.add_cai("random/obj/a.obj", "stored data");
  static const unsigned char k_deflated[] = { 0xcb, 0x48, 0xcd, 0xc9, 0xc9, 0x57, 0xc8, 0xc0, 0x20, 0x73,
                                             0x33, 0x8b, 0x8b, 0x33, 0xf3, 0xf3, 0x74, 0x2b, 0x00 };
  z.items.push_back({ "random/readme.txt", std::string(reinterpret_cast<const char*>(k_deflated), sizeof(k_deflated)), 8, 0x1b469a67u, 33 });

  mx::util::zip_file zip;
  std::string        error;
  REQUIRE(zip.open_bytes_cai(z.bytes_cai(), error));
  REQUIRE(zip.entries_cai().size() == 2);
  std::string data;
  REQUIRE(zip.read_entry_cai(zip.entries_cai()[0], data, error));
  CHECK(data == "stored data");
  REQUIRE(zip.read_entry_cai(zip.entries_cai()[1], data, error));
  CHECK(data == "hello hello hello hello mission-x");

  auto bad = zip.entries_cai()[0];
  bad.crc32 ^= 1u;
  CHECK_FALSE(zip.read_entry_cai(bad, data, error));
  CHECK(error.find("checksum") != std::string::npos);
  bad        = zip.entries_cai()[0];
  bad.method = 9;   // Deflate64
  CHECK_FALSE(zip.read_entry_cai(bad, data, error));

  CHECK(mx::util::safe_zip_path_cai("obj/a.obj"));
  CHECK_FALSE(mx::util::safe_zip_path_cai("../evil.obj"));
  CHECK_FALSE(mx::util::safe_zip_path_cai("obj/../../evil"));
  CHECK_FALSE(mx::util::safe_zip_path_cai("/etc/passwd"));
  CHECK_FALSE(mx::util::safe_zip_path_cai("C:/x"));
  CHECK_FALSE(mx::util::safe_zip_path_cai("obj\\x"));
  CHECK(mx::util::safe_zip_path_cai("obj/..x"));
  CHECK_FALSE(zip.open_bytes_cai("not a zip at all, no", error));
}

TEST_CASE("random pack: unpacked when a key part is missing; existing files are never overwritten")
{
  const auto d       = fresh_dir_cai("mx_pack_zip");
  const auto zipfile = d / "assets" / "random_pack.zip";
  const auto scenery = d / "missionx_v4";
  test_zip   z;
  z.add_cai("random/obj/land_hover01.obj", "marker v1");
  z.add_cai("random/obj/marker_five_parts_02.obj", "target marker");   // build 47: a key part too
  z.add_cai("random/obj/car_ambulance.obj", "ambulance");
  z.add_cai("random/mission/should_not_copy.json", "{}");
  z.add_cai("random/../evil.txt", "x");
  touch_cai(zipfile, z.bytes_cai());

  CHECK(io::random_pack_missing_cai(scenery).size() == 4);
  auto r = io::ensure_random_pack_cai(zipfile, scenery);
  CHECK(r.how == io::pack_install_result::what::extracted);
  CHECK(r.added == 3);
  CHECK(io::random_pack_missing_cai(scenery).empty());
  CHECK_FALSE(fs::exists(scenery / "random" / "mission" / "should_not_copy.json"));
  CHECK_FALSE(fs::exists(scenery / "evil.txt"));
  CHECK(fs::is_directory(scenery / "random" / "mission"));

  // present: nothing happens
  CHECK(io::ensure_random_pack_cai(zipfile, scenery).how == io::pack_install_result::what::present);

  // an updated file stays as it is; a missing key file comes back
  touch_cai(scenery / "random" / "obj" / "car_ambulance.obj", "updated by Skunkcrafts");
  fs::remove(scenery / "random" / "obj" / "land_hover01.obj");
  r = io::ensure_random_pack_cai(zipfile, scenery);
  CHECK(r.how == io::pack_install_result::what::extracted);
  CHECK(r.added == 1);
  CHECK(r.kept == 2);   // build 47: the ambulance and the target marker were there
  std::ifstream amb(scenery / "random" / "obj" / "car_ambulance.obj");
  std::string   text;
  std::getline(amb, text);
  CHECK(text == "updated by Skunkcrafts");

  // the zip with files at its top (no random/ folder) works too
  const auto scenery2 = d / "other";
  test_zip   flat;
  flat.add_cai("obj/land_hover01.obj", "m");
  touch_cai(d / "flat.zip", flat.bytes_cai());
  CHECK(io::ensure_random_pack_cai(d / "flat.zip", scenery2).how == io::pack_install_result::what::extracted);
  CHECK(fs::exists(scenery2 / "random" / "obj" / "land_hover01.obj"));

  CHECK(io::ensure_random_pack_cai(d / "none.zip", d / "third").how == io::pack_install_result::what::no_source);
  fs::remove_all(d);
}

TEST_CASE("default marker: the marker object is added once, pointing at the random pack")
{
  mx::mission::mission m;
  CHECK(mx::designer::ops::ensure_marker_object_cai(m) == mx::mission::k_default_marker_object);
  REQUIRE(m.objects.size() == 2);   // build 47: the marker and the ring marker
  CHECK(m.objects[0].file == io::k_default_marker_file);
  CHECK(m.objects[1].id == mx::mission::k_default_ring_object);
  CHECK(m.objects[1].file == io::k_default_ring_file);
  mx::designer::ops::ensure_marker_object_cai(m);
  CHECK(m.objects.size() == 2);
}

// build 89 fix1: deleting generated missions; hand-made ones are never deleted
TEST_CASE("missions: delete a generated mission, never a hand-made one")
{
  const auto root = fs::temp_directory_path() / "mx_test_delete_generated";
  std::error_code error;
  fs::remove_all(root, error);
  auto lmbda_write = [](const fs::path& file, const std::string& id) {
    fs::create_directories(file.parent_path());
    std::ofstream(file) << R"({"format":1,"mission":{"id":")" << id << R"(","title":"T"},"flight_plan":{"legs":[]}})";
  };
  const auto missions = root / "missions";
  lmbda_write(missions / "generated_medevac_1" / "mission" / "generated_medevac_1.json", "generated_medevac_1");
  { std::ofstream(missions / "generated_medevac_1" / "notes.txt") << "x"; }
  lmbda_write(missions / "my_rescue" / "mission" / "my_rescue.json", "my_rescue");
  lmbda_write(missions / "random" / "mission" / "generated.json", "generated_ga_explore_2");
  { std::ofstream(missions / "random" / "mission" / "generated.plan") << "{}"; }
  { std::ofstream(missions / "random" / "mission" / "random.json") << "{}"; }
  fs::create_directories(missions / "random" / "obj");

  const auto list = mx::designer::list_missions_cai(missions);
  auto       lmbda_entry = [&list](const std::string& id) {
    for (const auto& entry : list)
      if (entry.id == id)
        return entry;
    return mx::designer::mission_entry{};
  };
  // a hand-made mission: no delete
  const auto hand_made = lmbda_entry("my_rescue");
  CHECK_FALSE(mx::designer::is_generated_entry_cai(hand_made));
  CHECK_FALSE(mx::designer::delete_generated_cai(hand_made, missions).ok);
  CHECK(fs::exists(missions / "my_rescue" / "mission" / "my_rescue.json"));

  // a generated pack: the whole folder
  const auto pack = lmbda_entry("generated_medevac_1");
  REQUIRE(mx::designer::is_generated_entry_cai(pack));
  CHECK(mx::designer::delete_generated_cai(pack, missions).ok);
  CHECK_FALSE(fs::exists(missions / "generated_medevac_1"));

  // the slot: its file and plan only; the random pack stays
  mx::designer::mission_entry slot;
  slot.file     = missions / "random" / "mission" / "generated.json";
  slot.id       = "generated_ga_explore_2";
  slot.readable = true;
  CHECK(mx::designer::delete_generated_cai(slot, missions).ok);
  CHECK_FALSE(fs::exists(missions / "random" / "mission" / "generated.json"));
  CHECK_FALSE(fs::exists(missions / "random" / "mission" / "generated.plan"));
  CHECK(fs::exists(missions / "random" / "mission" / "random.json"));
  CHECK(fs::exists(missions / "random" / "obj"));

  // a file that claims to be generated but is not (read again): refused
  mx::designer::mission_entry claims = hand_made;
  claims.id                          = "generated_fake";
  CHECK_FALSE(mx::designer::delete_generated_cai(claims, missions).ok);
  CHECK(fs::exists(missions / "my_rescue"));

  // a generated pack outside the missions folder: refused
  lmbda_write(root / "elsewhere" / "generated_x" / "mission" / "generated_x.json", "generated_x");
  mx::designer::mission_entry outside;
  outside.file     = root / "elsewhere" / "generated_x" / "mission" / "generated_x.json";
  outside.id       = "generated_x";
  outside.readable = true;
  CHECK_FALSE(mx::designer::delete_generated_cai(outside, missions).ok);
  CHECK(fs::exists(root / "elsewhere" / "generated_x"));

  // a checkpoint and its own copy; not one outside the saves folder
  // 102 fix4: <saves>/<mission id>/slot2.json and its copy slot2/
  const auto saves = root / "saves";
  fs::create_directories(saves / "generated_medevac_1" / "slot2");
  { std::ofstream(saves / "generated_medevac_1" / "slot2.json") << "{}"; }
  { std::ofstream(saves / "generated_medevac_1" / "slot2" / "generated.json") << "{}"; }
  CHECK(mx::designer::delete_checkpoint_cai(saves / "generated_medevac_1" / "slot2.json", saves).ok);
  CHECK_FALSE(fs::exists(saves / "generated_medevac_1" / "slot2.json"));
  CHECK_FALSE(fs::exists(saves / "generated_medevac_1" / "slot2"));
  CHECK_FALSE(mx::designer::delete_checkpoint_cai(missions / "my_rescue" / "mission" / "my_rescue.json", saves).ok);
  CHECK(fs::exists(missions / "my_rescue" / "mission" / "my_rescue.json"));
  fs::remove_all(root, error);
}

// build 90: what the mission screens show without loading the mission: details, the route
// (a hidden leg is a "?"), the legs still to come (a generated mission made leg by leg), the
// category, the picture
TEST_CASE("missions: a row's details, route sketch and category")
{
  const auto root = fs::temp_directory_path() / "mx_test_mission_summary";
  std::error_code error;
  fs::remove_all(root, error);
  const auto pack = root / "rescue";
  fs::create_directories(pack / "mission");
  fs::create_directories(pack / "images");
  { std::ofstream(pack / "images" / "ridge.jpg") << "x"; }
  {
    std::ofstream out(pack / "mission" / "rescue.json");
    out << R"({"format":1,
      "mission":{"id":"rescue","title":"Accident on the ridge","written_by":"Snagar.Dev","plane_type":"helos","difficulty":"medium",
                 "weather_notes":"Low clouds","image":"ridge.jpg"},
      "start":{"icao":"KCHA","name":"Lovell Field","lat":35.03,"lon":-85.2,"cold_and_dark":true},
      "flight_plan":{"legs":[
        {"id":"site","title":"Accident site","target":{"task":"reach","name":"Ridge"},
         "tasks":[{"id":"reach","type":"land_hover","at":{"lat":35.1,"lon":-85.1}}]},
        {"id":"hospital","hidden":true,"target":{"task":"pad","name":"Erlanger"},
         "tasks":[{"id":"pad","type":"location","area":{"shape":"circle","center":{"lat":35.04,"lon":-85.29},"radius_m":15}}]}]}})";
  }
  const auto entry = mx::designer::read_mission_entry_cai(pack / "mission" / "rescue.json");
  REQUIRE(entry.readable);
  CHECK(entry.written_by == "Snagar.Dev");
  CHECK(entry.difficulty == "medium");
  CHECK(entry.start_icao == "KCHA");
  CHECK(entry.cold_and_dark == true);
  CHECK(entry.image == pack / "images" / "ridge.jpg");
  CHECK(entry.category == mx::designer::mission_category::helicopter);
  REQUIRE(entry.route.size() == 3);   // the start, two legs
  CHECK(entry.route[0].known);
  CHECK(entry.route[0].label == "KCHA");
  CHECK(entry.route[1].known);
  CHECK(entry.route[1].label == "Ridge");
  CHECK_FALSE(entry.route[2].known);   // hidden: a "?"
  CHECK(entry.route[2].label.empty());
  CHECK(entry.legs_to_come == 0);

  // a generated mission made leg by leg: its plan says 3 legs, 1 is made
  const auto slot = root / "random" / "mission";
  fs::create_directories(slot);
  {
    std::ofstream(slot / "generated.json")
      << R"({"format":1,"mission":{"id":"generated_ga_explore_1","title":"GA"},"start":{"lat":1,"lon":2},"flight_plan":{"legs":[{"id":"leg_01"}]}})";
    std::ofstream(slot / "generated.plan") << R"({"leg_count":3})";
  }
  const auto generated = mx::designer::read_mission_entry_cai(slot / "generated.json");
  CHECK(generated.legs_to_come == 2);
  CHECK(generated.category == mx::designer::mission_category::ga);
  CHECK(generated.route.size() == 2);
  CHECK_FALSE(generated.route[1].known);   // no target point in the file: a "?"

  CHECK(mx::designer::category_for_cai("jets", "x") == mx::designer::mission_category::jet);
  CHECK(mx::designer::category_for_cai("", "x") == mx::designer::mission_category::any);
  CHECK(mx::designer::category_for_cai("", "generated_medevac_3") == mx::designer::mission_category::helicopter);
  fs::remove_all(root, error);
}
