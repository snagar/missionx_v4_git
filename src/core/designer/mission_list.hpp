#pragma once
// =====================================================================================
// core/designer/mission_list.hpp
// Developer: Snagar.Dev
//
// Role:
//   Finds the mission files in a missions folder, for the Designer's Open screen.
//   It only reads each file's id, title and leg count (fast); the full checks run when a
//   mission is opened.
//
// Where missions are:
//   <missions folder>/<mission folder>/mission.json   (the normal layout)
//   <missions folder>/<file>.json                      (single files, e.g. examples/)
//   Files named *.schema.json are skipped.
//
// Functions:
//   default_missions_folder_cai() - <X-Plane>/Custom Scenery/missionx_v4
//   list_missions_cai()           - the missions found, sorted by folder / file name.
//   list_folders_cai()            - the sub-folders of the missions folder (for Save as).
//   folder_name_problem_cai()     - why a name cannot be a mission folder ("" = it can):
//                                   lowercase letters, digits and _ only; not a reserved
//                                   name (random, generated, saves, templates) and not
//                                   starting with _ (_recovery and other plugin folders).
// =====================================================================================

#include <filesystem>
#include <string>
#include <vector>

namespace mx::designer
{

// mission_entry
// Role: one mission file found in the missions folder.
struct mission_entry
{
  std::filesystem::path file;
  std::string           name;        // the folder name (or the file name for single files)
  std::string           id;
  std::string           title;
  std::size_t           legs{ 0 };
  bool                  readable{ false };   // false: not valid JSON, or not a mission
  bool                  same_format{ false }; // true: "format" is the one this plugin reads
};

// <X-Plane>/Custom Scenery/missionx_v4 for an X-Plane root folder.
std::filesystem::path default_missions_folder_cai(const std::filesystem::path& xplane_root);

// The missions in "folder", sorted by name. A missing folder gives an empty list.
std::vector<mission_entry> list_missions_cai(const std::filesystem::path& folder);

// The sub-folder names of "folder", sorted. A missing folder gives an empty list.
std::vector<std::string> list_folders_cai(const std::filesystem::path& folder);

// Why "name" cannot be a mission folder; "" when it can.
std::string folder_name_problem_cai(const std::string& name);

} // namespace mx::designer
