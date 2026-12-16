// =====================================================================================
// tests/test_objects.cpp
// Developer: Snagar.Dev
//
// Role:
//   Unit tests for step 14a: library.txt, scenery_packs.ini, the .obj scan, the cache,
//   the folder tree and mission paths. Each test builds a small fake X-Plane folder.
// =====================================================================================

#include <doctest/doctest.h>

#include <atomic>
#include <filesystem>
#include <chrono>
#include <fstream>
#include <thread>

#include "core/objects/object_browser.hpp"
#include "core/objects/object_library.hpp"

namespace fs = std::filesystem;
using namespace mx::objects;

namespace
{

void write_cai(const fs::path& p, const std::string& text)
{
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary) << text;
}

// A fresh fake X-Plane folder under the temp folder.
fs::path fake_root_cai(const char* name)
{
  const auto root = fs::temp_directory_path() / name;
  fs::remove_all(root);
  write_cai(root / "Resources" / "default scenery" / "lib_a" / "library.txt", "A\n800\nLIBRARY\nEXPORT lib/a/box.obj objects/box.obj\n");
  write_cai(root / "Resources" / "default scenery" / "no_lib" / "readme.txt", "x");
  write_cai(root / "Custom Scenery" / "scenery_packs.ini",
            "I\n1000 Version\nSCENERY\n\n"
            "SCENERY_PACK Custom Scenery/Pack One/\n"
            "SCENERY_PACK_DISABLED Custom Scenery/Pack Two/\n"
            "SCENERY_PACK *GLOBAL_AIRPORTS*\n");
  write_cai(root / "Custom Scenery" / "Pack One" / "library.txt", "EXPORT my/tent.obj tent.obj\n");
  write_cai(root / "Custom Scenery" / "Pack Two" / "objects" / "hut.obj", "A\n800\nOBJ\n");
  write_cai(root / "Custom Scenery" / "Pack Two" / "objects" / "deep" / "Tower.OBJ", "A\n800\nOBJ\n");
  write_cai(root / "Custom Scenery" / "Pack Two" / "objects" / "photo.png", "x");
  write_cai(root / "Custom Scenery" / "Pack Three" / "earth nav data" / "x.dsf", "x");
  return root;
}

} // namespace

TEST_CASE("objects: read_library_cai keeps .obj exports only, first one wins")
{
  const auto f = fs::temp_directory_path() / "mx_test_library.txt";
  write_cai(f, "A\n800\nLIBRARY\n"
               "EXPORT lib/b/chair.obj objects/chair.obj\r\n"
               "EXPORT_EXTEND lib/b/chair.obj objects/chair2.obj\n"
               "EXPORT_RATIO 0.5 lib/a/tree.obj objects/my tree.obj\n"
               "EXPORT_BACKUP lib/c/x.obj objects/x.obj\n"
               "EXPORT lib/b/road.fac objects/road.fac\n"
               "EXPORT lib/b/plant.agp objects/plant.agp\n"
               "REGION_DEFINE x\n"
               "# EXPORT lib/comment.obj a.obj\n");
  const auto list = read_library_cai(f);
  REQUIRE(list.size() == 3);
  CHECK(list[0].virtual_path == "lib/a/tree.obj");
  CHECK(list[0].real_file == "objects/my tree.obj");   // spaces kept
  CHECK(list[1].virtual_path == "lib/b/chair.obj");
  CHECK(list[1].real_file == "objects/chair.obj");     // the first export
  CHECK(list[2].virtual_path == "lib/c/x.obj");
}

TEST_CASE("objects: list_packs_cai order, disabled and unlisted packs")
{
  const auto root  = fake_root_cai("mx_test_xp_packs");
  const auto packs = list_packs_cai(root);
  REQUIRE(packs.size() == 4);
  CHECK(packs[0].name == "X-Plane: lib_a");   // default libraries first; no_lib is skipped
  CHECK(packs[0].is_default);
  CHECK(packs[1].name == "Pack One");
  CHECK(packs[1].has_library);
  CHECK(packs[2].name == "Pack Two");
  CHECK(packs[2].disabled);
  CHECK_FALSE(packs[2].has_library);
  CHECK(packs[3].name == "Pack Three");       // not in the .ini: last
  fs::remove_all(root);
}

TEST_CASE("objects: scan_obj_files_cai finds .obj in any case, sorted, relative")
{
  const auto        root = fake_root_cai("mx_test_xp_scan");
  std::atomic<bool> cancel{ false };
  std::atomic<int>  found{ 0 };
  const auto        files = scan_obj_files_cai(root / "Custom Scenery" / "Pack Two", cancel, found);
  REQUIRE(files.size() == 2);
  CHECK(files[0] == "objects/deep/Tower.OBJ");
  CHECK(files[1] == "objects/hut.obj");
  CHECK(found.load() == 2);

  cancel = true;
  CHECK(scan_obj_files_cai(root / "Custom Scenery" / "Pack Two", cancel, found).empty());
  fs::remove_all(root);
}

TEST_CASE("objects: the cache returns a list only while the folder time is the same")
{
  const auto root   = fake_root_cai("mx_test_xp_cache");
  const auto folder = root / "Custom Scenery" / "Pack Two";
  const auto file   = root / "cache" / "objects.json";
  {
    object_cache_cai cache(file);
    CHECK_FALSE(cache.get_cai(folder).has_value());
    cache.put_cai(folder, { "objects/hut.obj" });
    cache.save_cai();
  }
  object_cache_cai again(file);
  again.load_cai();
  const auto got = again.get_cai(folder);
  REQUIRE(got.has_value());
  CHECK(got->at(0) == "objects/hut.obj");

  fs::last_write_time(folder, fs::last_write_time(folder) + std::chrono::hours(1));
  CHECK_FALSE(again.get_cai(folder).has_value());   // changed: scan again
  fs::remove_all(root);
}

TEST_CASE("objects: build_tree_cai splits on '/' and counts")
{
  const auto tree = build_tree_cai({ "lib/a/box.obj", "lib/a/tent.obj", "lib/b/x.obj", "top.obj" });
  CHECK(tree.count == 4);
  REQUIRE(tree.objects.size() == 1);
  CHECK(tree.objects[0].first == "top.obj");
  const auto& lib = tree.folders.at("lib");
  CHECK(lib.count == 3);
  CHECK(lib.folders.at("a").objects.size() == 2);
  CHECK(lib.folders.at("a").objects[1].second == "lib/a/tent.obj");
}

TEST_CASE("objects: physical_path_for_mission_cai is relative to the mission folder")
{
  const auto base = fs::temp_directory_path() / "mx_test_paths";
  CHECK(physical_path_for_mission_cai(base / "scenery" / "objects" / "hut.obj", base / "missions" / "m1")
        == "../../scenery/objects/hut.obj");
  const auto full = physical_path_for_mission_cai(base / "hut.obj", {});
  CHECK(fs::path(full).is_absolute());   // not saved yet: the full path (the checks warn)
}

TEST_CASE("objects: object_browser_cai loads a library pack on the worker")
{
  const auto         root = fake_root_cai("mx_test_xp_browser");
  object_browser_cai browser(root / "cache" / "objects.json");
  browser.set_root_cai(root);
  REQUIRE(browser.size_cai() == 4);
  browser.request_cai(1);   // Pack One: library, read on a worker thread (build 25)
  for (int i = 0; i < 200 && browser.pack_cai(1).load != pack_load::loaded; ++i)
  {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    browser.update_cai();
  }
  CHECK(browser.pack_cai(1).load == pack_load::loaded);
  CHECK(browser.pack_cai(1).paths.at(0) == "my/tent.obj");
  CHECK(browser.file_of_cai(1, "my/tent.obj") == root / "Custom Scenery" / "Pack One" / "tent.obj");

  browser.request_cai(2);   // Pack Two: scanned on a worker thread
  for (int i = 0; i < 200 && browser.pack_cai(2).load != pack_load::loaded; ++i)
  {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    browser.update_cai();
  }
  CHECK(browser.pack_cai(2).paths.size() == 2);
  CHECK(fs::exists(root / "cache" / "objects.json"));
  fs::remove_all(root);
}

TEST_CASE("objects: build_tree_cai makes no empty folder for '//' or a leading '/'")
{
  const auto tree = build_tree_cai({ "/lib//a/box.obj" });
  CHECK(tree.folders.count("") == 0);
  REQUIRE(tree.folders.count("lib") == 1);
  CHECK(tree.folders.at("lib").folders.at("a").objects.size() == 1);
}

TEST_CASE("objects: search words and matching")
{
  const auto words = search_words_cai("  Police\tCAR ");
  REQUIRE(words.size() == 2);
  CHECK(words[0] == "police");
  CHECK(words[1] == "car");
  CHECK(path_matches_cai("lib/cars/police_car.obj", words));
  CHECK_FALSE(path_matches_cai("lib/cars/taxi.obj", words));
  CHECK(path_matches_cai("anything", {}));
}

TEST_CASE("objects: the search reaches packs not opened, on the worker, and filters the tree")
{
  const auto         root = fake_root_cai("mx_test_xp_search");
  object_browser_cai browser(root / "cache" / "objects.json");
  browser.set_root_cai(root);
  browser.set_filter_cai("TENT");
  CHECK(browser.total_matches_cai() == 0);   // nothing loaded yet
  browser.search_all_cai();
  for (int i = 0; i < 300 && browser.searching_cai(); ++i)
  {
    browser.update_cai();
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  browser.update_cai();
  CHECK_FALSE(browser.searching_cai());
  CHECK(browser.search_done_cai() == browser.search_total_cai());
  CHECK(browser.total_matches_cai() == 1);
  CHECK(browser.pack_cai(1).matches == 1);   // Pack One: my/tent.obj
  CHECK(browser.pack_cai(1).filtered.folders.at("my").objects.size() == 1);
  CHECK(browser.pack_cai(2).matches == 0);   // Pack Two: hut, tower

  browser.set_filter_cai("");                // cleared: no filtered trees
  CHECK_FALSE(browser.filter_active_cai());
  CHECK(browser.pack_cai(1).matches == 0);
  CHECK(browser.pack_cai(1).paths.size() == 1);   // still loaded
  fs::remove_all(root);
}
