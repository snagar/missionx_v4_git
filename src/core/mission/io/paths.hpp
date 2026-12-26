#pragma once
// =====================================================================================
// core/mission/io/paths.hpp
// Developer: Snagar.Dev
//
// Role:
//   Finds the files a mission refers to (sounds, 3D objects, images, scripts, texts),
//   using the fixed type folders and the search order from the coding standard.
//   3D objects are looked up in the X-Plane library first, through object_finder_cai,
//   so this code never calls XPLM.
//
// Functions:
//   folders_for_file_cai() - works out the mission folder and the mission root.
//   resolve_file_cai()     - finds one file and reports path problems.
//
// Mission pack layout (build 32):
//   <missions folder>/<pack>/mission/<pack>.json     the mission file
//   <missions folder>/<pack>/obj/ sound/ images/ text/ saves/ ...
//   Every relative path in the mission file starts at the PACK folder, wherever the
//   .json sits: "obj/police_car.obj", "../random/obj/land_hover01.obj".
//   build 89: "{random}/obj/land_hover01.obj" = the random pack of the missions folder
//   (set_random_folder_cai; else the folder next to the pack), wherever the pack is.
//   The old layout <pack>/mission.json still opens (with a warning).
//   pack_folder_cai(), pack_mission_file_cai(), find_pack_missions_cai(),
//   layout_warning_cai() - the layout helpers.
//
// Search order:
//   1. <mission folder>/<type folder>/<path>
//   2. <mission root>/<type folder>/<path>      (the template's shared folders)
//   3. objects only: <mission folder>/<path>    (relative paths such as ../../x.obj)
//   4. absolute paths (warning; refused for scripts)
//   3D objects: the X-Plane library (virtual path) is tried before all of these.
// =====================================================================================

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "core/mission/io/report.hpp"

namespace mx::mission::io
{

// The kind of file, which decides the type folder and the path rules.
enum class file_kind { sound, object, image, script, text };

// object_finder_cai
// Role: looks up a virtual path in the X-Plane library. The X-Plane version lives in
//       core/sim/xplane; tests and the standalone Designer use a fake or no library.
class object_finder_cai
{
public:
  virtual ~object_finder_cai() = default;

  // True when "virtual_path" exists in the X-Plane library.
  virtual bool find_virtual_cai(const std::string& virtual_path) const = 0;
};

// mission_folders
// Role: where a mission's files are searched.
struct mission_folders
{
  std::filesystem::path mission_dir;  // folder of the mission .json file
  std::filesystem::path root_dir;     // mission root (template folder); same as mission_dir when not generated
  // build 93: a mission file outside the missions folder (a save in the plugin folder, a test
  // file) is also searched as if it were the pack <missions folder>/temp: "../random/obj/x.obj"
  // then finds <missions folder>/random/obj/x.obj. "temp" is never created.
  std::filesystem::path virtual_dir;  // empty: the file is inside the missions folder (or it is not known)
};

// build 93: pack names the plugin keeps for itself: "random" (the generated slot and the shared
// random objects) and "temp" (the virtual pack above). The Designer refuses them as new names.
inline constexpr const char* k_virtual_pack_name = "temp";
bool is_reserved_pack_name_cai(const std::string& name);

// How a file was found.
enum class found_as { not_found, virtual_path, physical_path };

// resolved_file
// Role: the result of a file lookup.
struct resolved_file
{
  found_as              how{ found_as::not_found };
  std::filesystem::path file;   // only for physical_path
};

// build 89: "{random}/..." in an object path: the missions folder's random pack
inline constexpr const char* k_random_folder_token = "{random}/";
inline constexpr const char* k_random_folder_name  = "random";   // next to the packs (the fallback)
void                  set_random_folder_cai(std::filesystem::path folder);   // <missions folder>/random
std::filesystem::path random_folder_cai();

// Works out the mission folder and root from the mission file's path.
// A file in "<pack>/mission/<name>.json" gets <pack> as its folder (paths start there).
// A file in "<root>/generated/<name>/mission.json" gets <root> as its root.
mission_folders folders_for_file_cai(const std::filesystem::path& mission_file);

inline constexpr const char* k_mission_subfolder = "mission";

// The pack folder of a mission file (where its paths start).
std::filesystem::path pack_folder_cai(const std::filesystem::path& mission_file);
// <pack>/mission/<pack folder name>.json
std::filesystem::path pack_mission_file_cai(const std::filesystem::path& pack_dir);

// The mission files of a pack folder.
struct pack_missions
{
  enum class state
  {
    none,           // no mission file
    ok,             // mission/<pack>.json
    name_differs,   // one .json in mission/, not named after the pack
    several,        // more than one .json in mission/, none named after the pack: the designer picks
    old_layout,     // <pack>/mission.json (before build 32)
    random,         // the random pack: mission/random.json, random_2.json ... (all listed)
  };
  state                              how{ state::none };
  std::vector<std::filesystem::path> files;   // ok / name_differs / old_layout: one; several / random: all
};
pack_missions find_pack_missions_cai(const std::filesystem::path& pack_dir);

// A short warning when a mission file is not where the layout expects it ("" = fine).
std::string layout_warning_cai(const std::filesystem::path& mission_file);

// Finds one file. Path problems (absolute path, "..", "\") are added to "report"
// at "json_path". A missing file is NOT reported here; the caller decides the severity.
resolved_file resolve_file_cai(const mission_folders& folders,
                               file_kind kind,
                               const std::string& path_text,
                               const object_finder_cai* finder,
                               const std::string& json_path,
                               load_report& report);

} // namespace mx::mission::io
