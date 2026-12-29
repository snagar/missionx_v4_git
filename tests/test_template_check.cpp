// =====================================================================================
// tests/test_template_check.cpp
// Developer: Snagar.Dev
//
// Build 102 fix20: the template check tool's checks: a fake X-Plane folder (scenery_packs.ini,
// library.txt files, X-Plane's own default scenery), the JSON check and the objects report.
// The plugin's own templates must pass the JSON check with no errors.
// =====================================================================================

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <random>

#include "core/generate/leg_builder.hpp"
#include "core/generate/template_check.hpp"

using namespace mx::generate;

namespace
{

std::filesystem::path fresh_cai(const char* name)
{
  const auto folder = std::filesystem::temp_directory_path() / name;
  std::error_code error;
  std::filesystem::remove_all(folder, error);
  std::filesystem::create_directories(folder);
  return folder;
}

void write_cai(const std::filesystem::path& file, const std::string& text)
{
  std::filesystem::create_directories(file.parent_path());
  std::ofstream out(file, std::ios::binary);
  out << text;
}

// a fake X-Plane: two custom packs (one disabled), a pack not listed yet, X-Plane's own library
std::filesystem::path fake_xplane_cai()
{
  const auto xp = fresh_cai("mx_test_fake_xplane");
  write_cai(xp / "Custom Scenery/scenery_packs.ini", "I\n1000 Version\nSCENERY\n\n"
                                                      "SCENERY_PACK *GLOBAL_AIRPORTS*\n"
                                                      "SCENERY_PACK Custom Scenery/mx_library/\n"
                                                      "SCENERY_PACK_DISABLED Custom Scenery/off_pack/\n"
                                                      "SCENERY_PACK Custom Scenery/gone_pack/\n");
  write_cai(xp / "Custom Scenery/mx_library/library.txt", "A\n800\nLIBRARY\n\n"
                                                            "EXPORT mx_library/cars/car.obj objects/car.obj\n"
                                                            "EXPORT mx_library/cars/no_file.obj objects/no_file.obj\n"
                                                            "REGION_DEFINE eu\nREGION_RECT -10 35 30 70\nREGION eu\n"
                                                            "EXPORT mx_library/eu/bus.obj objects/bus.obj\n"
                                                            "REGION all\n"
                                                            "PRIVATE\nEXPORT private/thing.obj objects/car.obj\nPUBLIC\n"
                                                            "EXPORT_EXCLUDE lib/shared.obj objects/car.obj\n");
  write_cai(xp / "Custom Scenery/mx_library/objects/car.obj", "obj");
  write_cai(xp / "Custom Scenery/mx_library/objects/bus.obj", "obj");
  write_cai(xp / "Custom Scenery/off_pack/library.txt", "EXPORT off/thing.obj thing.obj\n");
  write_cai(xp / "Custom Scenery/off_pack/thing.obj", "obj");
  write_cai(xp / "Custom Scenery/new_pack/library.txt", "EXPORT new/thing.obj thing.obj\nEXPORT lib/shared.obj thing.obj\n");
  write_cai(xp / "Custom Scenery/new_pack/thing.obj", "obj");
  write_cai(xp / "Custom Scenery/missionx_v4/random/obj/marker.obj", "obj");
  write_cai(xp / "Resources/default scenery/sim objects/library.txt", "EXPORT lib/airport/vehicles/fire.obj fire.obj\n");
  write_cai(xp / "Resources/default scenery/sim objects/fire.obj", "obj");
  return xp;
}

constexpr const char* k_good_template = R"({
  "format": 1,
  "scenarios": [ { "id": "crash", "title": "Crash", "weight": 10, "story": "A crash.",
                   "pickup": { "way": "road", "filter": "main", "scenes": ["acc"] }, "calls": [1, 1] } ],
  "filters": { "main": ["primary"] },
  "scenes": { "acc": [ [ { "name": "car", "pool": "cars", "bearing": 10, "distance_m": 20, "heading": 0, "heading_spread": 10 },
                         { "name": "fire", "pool": "fire_trucks", "bearing": 180, "distance_m": 40, "chance": 50 } ] ] },
  "pools": { "cars": ["mx_library/cars/car.obj", "mx_library/cars/no_file.obj"], "fire_trucks": ["lib/airport/vehicles/fire.obj"] }
})";

} // namespace

TEST_CASE("template check: X-Plane folders from x-plane_install_12.txt (102 fix20)")
{
  const auto xp   = fake_xplane_cai();
  const auto file = fresh_cai("mx_test_install_file") / k_xplane_install_file;
  write_cai(file, xp.string() + "\n/no/such/folder\n\n" + xp.string() + "\n");
  const auto found = xplane_installs_cai(file);
  REQUIRE(found.size() == 1);
  CHECK(found[0] == xp);
  CHECK(is_xplane_folder_cai(xp));
  CHECK_FALSE(is_xplane_folder_cai(xp / "Custom Scenery"));
}

TEST_CASE("template check: the library as X-Plane builds it (102 fix20)")
{
  const auto xp      = fake_xplane_cai();
  const auto library = build_library_cai(xp);
  // enabled, listed packs; a pack not listed yet; X-Plane's own; the disabled one is not read
  CHECK(std::find(library.packs_read.begin(), library.packs_read.end(), "mx_library") != library.packs_read.end());
  CHECK(std::find(library.packs_read.begin(), library.packs_read.end(), "off_pack") == library.packs_read.end());
  CHECK(library.packs_disabled == std::vector<std::string>{ "off_pack" });
  CHECK(std::find(library.packs_not_listed.begin(), library.packs_not_listed.end(), "new_pack") != library.packs_not_listed.end());
  CHECK(std::find(library.packs_not_listed.begin(), library.packs_not_listed.end(), "off_pack") == library.packs_not_listed.end());
  CHECK(std::find(library.packs_read.begin(), library.packs_read.end(), "X-Plane: sim objects") != library.packs_read.end());
  CHECK(library.problems.size() == 1);   // gone_pack is not a folder

  CHECK(object_status_cai(library, "mx_library/cars/car.obj").state == object_state::found);
  CHECK(object_status_cai(library, "mx_library\\cars\\car.obj").state == object_state::found);   // Windows slashes
  CHECK(object_status_cai(library, "mx_library/cars/no_file.obj").state == object_state::missing);
  CHECK(object_status_cai(library, "mx_library/eu/bus.obj").state == object_state::region_only);
  CHECK(object_status_cai(library, "private/thing.obj").state == object_state::private_only);
  CHECK(object_status_cai(library, "off/thing.obj").state == object_state::missing);
  CHECK(object_status_cai(library, "new/thing.obj").state == object_state::found);
  CHECK(object_status_cai(library, "lib/airport/vehicles/fire.obj").state == object_state::found);
  CHECK(object_status_cai(library, "lib/airport/vehicles/fire.obj").where == "X-Plane: sim objects");
  CHECK(object_status_cai(library, "{random}/obj/marker.obj").state == object_state::found);
  CHECK(object_status_cai(library, "{random}/obj/none.obj").state == object_state::missing);
  CHECK(object_status_cai(library, "nothing/at/all.obj").state == object_state::missing);
  // EXPORT_EXCLUDE in mx_library (higher): new_pack's export of the same path is ignored
  CHECK(object_status_cai(library, "lib/shared.obj").where == "mx_library");
}

TEST_CASE("template check: the JSON check (102 fix20)")
{
  SUBCASE("a good template")
  {
    const auto check = check_template_text_cai(k_good_template);
    CHECK(check.count_cai(issue_level::error) == 0);
    CHECK(check.count_cai(issue_level::warning) == 0);
    REQUIRE(check.data.has_value());
    CHECK(check.data->scenarios.size() == 1);
  }
  SUBCASE("broken JSON: the line and column")
  {
    const auto check = check_template_text_cai("{\n  \"format\": 1,\n  \"scenarios\": [ }\n}");
    REQUIRE(check.issues.size() == 1);
    CHECK(check.issues[0].level == issue_level::error);
    CHECK(check.issues[0].text.find("line 3") != std::string::npos);
    CHECK_FALSE(check.data.has_value());
  }
  SUBCASE("the parts that do not match")
  {
    std::string text = k_good_template;
    text.replace(text.find("\"acc\"] }"), 5, "\"nope\"");                    // a scene that is not there
    text.replace(text.find("\"chance\": 50"), 12, "\"chance\": 150");      // out of range
    text.replace(text.find("\"pool\": \"cars\""), 14, "\"pool\": \"bikes\"");   // a pool that is not there
    const auto check = check_template_text_cai(text);
    CHECK(check.count_cai(issue_level::error) == 3);
    // acc is not used now, and neither is the pool "cars"
    CHECK(check.count_cai(issue_level::warning) == 2);
  }
  SUBCASE("the wrong format")
  {
    std::string text = k_good_template;
    text.replace(text.find("\"format\": 1"), 11, "\"format\": 7");
    const auto check = check_template_text_cai(text);
    CHECK(check.count_cai(issue_level::error) == 1);
    CHECK_FALSE(check.data.has_value());
  }
}

TEST_CASE("template check: the plugin's own templates have no errors (102 fix20)")
{
  int checked = 0;
  for (const auto& item : std::filesystem::directory_iterator(std::filesystem::path(MX_SOURCE_DIR) / "assets" / "templates"))
  {
    if (item.path().extension() != ".json")
      continue;
    const auto check = check_template_file_cai(item.path());
    for (const auto& issue : check.issues)
      if (issue.level == issue_level::error)
        MESSAGE(item.path().filename().string() << ": " << issue.text);
    CHECK(check.count_cai(issue_level::error) == 0);
    ++checked;
  }
  CHECK(checked >= 1);
}

TEST_CASE("template check: the objects report and a placed set (102 fix20)")
{
  const auto xp      = fake_xplane_cai();
  const auto library = build_library_cai(xp);
  const auto check   = check_template_text_cai(k_good_template);
  REQUIRE(check.data.has_value());
  const auto report = objects_report_cai(*check.data, library);
  REQUIRE(report.size() == 2);
  CHECK(report[0].pool == "cars");
  CHECK(report[0].found == 1);
  CHECK(report[0].used);
  CHECK(report[1].found == 1);

  // a set, as Generate places it, in metres around the spot
  std::mt19937 rng(7);
  const double spot_lat = 45.5;
  const double spot_lon = -122.6;
  const auto   placed   = place_scene_cai(check.data->scenes.at("acc"), *check.data, spot_lat, spot_lon, 90.0, rng,
                                          [&library](const std::string& file) { return object_status_cai(library, file).state == object_state::found; });
  REQUIRE_FALSE(placed.empty());
  CHECK(placed[0].file == "mx_library/cars/car.obj");   // the missing one of the pool is never used
  const auto at = local_xy_m_cai(spot_lat, spot_lon, placed[0].lat, placed[0].lon);
  CHECK(std::hypot(at.east_m, at.north_m) == doctest::Approx(20.0).epsilon(0.02));
  CHECK(at.east_m > 15.0);   // the road runs east (90): bearing 10 from it is east, a bit south

  // the tool's sets: the same seed gives the same set; as in X-Plane, a missing file is never drawn
  const set_choice by_scenario{ set_source::scenario, "crash" };
  const auto       first  = make_scene_set_cai(*check.data, by_scenario, 1234u, library, true);
  const auto       second = make_scene_set_cai(*check.data, by_scenario, 1234u, library, true);
  REQUIRE_FALSE(first.objects.empty());
  CHECK(first.scene_name == "acc");
  CHECK(first.road_bearing_deg == second.road_bearing_deg);
  REQUIRE(first.objects.size() == second.objects.size());
  CHECK(first.objects[0].lat == second.objects[0].lat);
  CHECK_FALSE(first.hover_spot.has_value());   // a road: land
  for (unsigned int seed = 1; seed < 40; ++seed)
    for (const auto& object : make_scene_set_cai(*check.data, by_scenario, seed, library, true).objects)
      CHECK(object.file != "mx_library/cars/no_file.obj");

  CHECK(pool_kind_cai("osm_police_cars") == pool_kind::car);
  CHECK(pool_kind_cai("osm_firetrucks") == pool_kind::big_vehicle);
  CHECK(pool_kind_cai("osm_paramedics") == pool_kind::person);
  CHECK(pool_kind_cai("osm_debris") == pool_kind::small_item);
}
