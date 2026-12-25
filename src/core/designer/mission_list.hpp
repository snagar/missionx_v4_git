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
//   <missions folder>/<pack>/mission/<pack>.json       (the layout, build 32)
//   <missions folder>/random/mission/random*.json      (all random missions kept)
//   <missions folder>/<pack>/mission.json              (old layout: listed with a note)
//   <missions folder>/<file>.json                      (single files, e.g. examples/)
//   Files named *.schema.json are skipped.
//
// Functions:
//   default_missions_folder_cai() - <X-Plane>/Custom Scenery/missionx_v4
//   list_missions_cai()           - the missions found, sorted by folder / file name.
//   list_folders_cai()            - the sub-folders of the missions folder (for Save as).
//   recent_missions_cai()         - the recent files that still exist, newest first, at most
//                                   "limit" (the Designer's start page, build 26).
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
  std::string           note;                 // a layout remark shown under the row ("" = none)
};

// <X-Plane>/Custom Scenery/missionx_v4 for an X-Plane root folder.
std::filesystem::path default_missions_folder_cai(const std::filesystem::path& xplane_root);

// The missions in "folder", sorted by name. A missing folder gives an empty list.
std::vector<mission_entry> list_missions_cai(const std::filesystem::path& folder);

// The recent mission files (newest first) that still exist, read like list_missions_cai()
// (name: the folder name, or the file name for a single file), at most "limit".
std::vector<mission_entry> recent_missions_cai(const std::vector<std::string>& files, std::size_t limit);

// The sub-folder names of "folder", sorted. A missing folder gives an empty list.
std::vector<std::string> list_folders_cai(const std::filesystem::path& folder);

// Why "name" cannot be a mission folder; "" when it can.
std::string folder_name_problem_cai(const std::string& name);

// build 89 fix1: deleting generated missions (never a hand-made one)
inline constexpr const char* k_generated_id_prefix          = "generated_";   // every Generate mission's id starts so
inline constexpr const char* k_generated_plan_extension_text = ".plan";        // the slot's plan next to it (generate: k_generate_plan_extension)

struct delete_result
{
  bool        ok{ false };
  std::string text;   // what was removed, or why nothing was
};

// A mission made by Generate (its id starts with k_generated_id_prefix).
bool is_generated_entry_cai(const mission_entry& entry);
// Deletes a generated mission of the missions folder. The one slot (random/mission/generated.json):
// that file and its .plan only. A mission pack of its own (<missions>/<id>/): the whole folder, only
// when it is directly in the missions folder and its file's id (read again) is a generated one.
delete_result delete_generated_cai(const mission_entry& entry, const std::filesystem::path& missions_folder);
// Deletes a checkpoint of the saves folder and its own copy of the mission (saves/<name>/).
delete_result delete_checkpoint_cai(const std::filesystem::path& checkpoint_file, const std::filesystem::path& saves_folder);

} // namespace mx::designer
