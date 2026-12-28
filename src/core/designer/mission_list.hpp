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
//                                   name (random, temp, tmp, generated, saves, templates) and not
//                                   starting with _ (_recovery and other plugin folders).
// =====================================================================================

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace mx::designer
{

// 102 fix4: the checkpoints folder in the missions folder (a reserved pack name)
inline constexpr const char* k_saves_folder_name = "saves";
std::filesystem::path saves_folder_cai(const std::filesystem::path& missions_folder);


// mission_entry
// Role: one mission file found in the missions folder.
// build 90: one point of a mission's route sketch (the start, then each leg's target)
struct route_point
{
  double      lat{ 0.0 };
  double      lon{ 0.0 };
  bool        known{ false };   // false: hidden (revealed when the leg starts), or no point in the file
  std::string label;            // the leg's target name, or the start's ICAO
};

// build 90: the mission's category: the colour of its row edge, filter chip and route square
enum class mission_category { helicopter, ga, jet, any, other };
mission_category category_for_cai(const std::string& plane_type, const std::string& id);
const char*      category_label_cai(mission_category category);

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
  // build 90: what the mission screens show without loading the mission (D1-D3)
  std::string              written_by, plane_type, difficulty, estimate_time;
  std::string              weather_notes, scenery_notes;
  std::string              start_icao, start_name;
  std::optional<bool>      cold_and_dark;
  std::filesystem::path    image;          // the picture (pack/images/...), "" = none
  std::vector<route_point> route;          // the start first
  int                      legs_to_come{ 0 };   // a generated mission made leg by leg: legs not made yet
  mission_category         category{ mission_category::any };
  bool                     has_save{ false };   // set by the screen: a checkpoint of it is in the saves folder
};

// <X-Plane>/Custom Scenery/missionx_v4 for an X-Plane root folder.
std::filesystem::path default_missions_folder_cai(const std::filesystem::path& xplane_root);

// build 90: one mission file read like a row of the list (any folder: the recent files too).
mission_entry read_mission_entry_cai(const std::filesystem::path& file);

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
inline constexpr const char* k_images_folder                = "images";       // build 90: a pack's pictures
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
