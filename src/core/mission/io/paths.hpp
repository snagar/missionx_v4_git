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
};

// How a file was found.
enum class found_as { not_found, virtual_path, physical_path };

// resolved_file
// Role: the result of a file lookup.
struct resolved_file
{
  found_as              how{ found_as::not_found };
  std::filesystem::path file;   // only for physical_path
};

// Works out the mission folder and root from the mission file's path.
// A file in "<root>/generated/<name>/mission.json" gets <root> as its root.
mission_folders folders_for_file_cai(const std::filesystem::path& mission_file);

// Finds one file. Path problems (absolute path, "..", "\") are added to "report"
// at "json_path". A missing file is NOT reported here; the caller decides the severity.
resolved_file resolve_file_cai(const mission_folders& folders,
                               file_kind kind,
                               const std::string& path_text,
                               const object_finder_cai* finder,
                               const std::string& json_path,
                               load_report& report);

} // namespace mx::mission::io
