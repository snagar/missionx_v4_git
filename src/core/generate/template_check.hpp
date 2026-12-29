#pragma once
// =====================================================================================
// src/core/generate/template_check.hpp
// Developer: Snagar.Dev
//
// Role:
//   Build 102 fix20: the checks of the template check tool (tools/template_check), without any
//   UI: where X-Plane is, its object library as X-Plane builds it (scenery_packs.ini, the
//   packs' library.txt and X-Plane's own default scenery), the JSON check of a template, and
//   the 3D objects report. The scene sets use place_scene_cai() and cap_scene_cai(), the same
//   code as Generate in the plugin.
//
// Functions:
//   xplane_installs_cai()        - X-Plane 12 folders named in x-plane_install_12.txt.
//   is_xplane_folder_cai()       - a folder with Resources/ and Custom Scenery/.
//   parse_library_txt_cai()      - one library.txt into the index (EXPORT, EXPORT_EXTEND,
//                                  EXPORT_BACKUP, EXPORT_RATIO, EXPORT_SEASON, EXPORT_EXCLUDE,
//                                  REGION, PRIVATE / PUBLIC).
//   read_scenery_packs_cai()     - the enabled packs, in scenery_packs.ini's order.
//   build_library_cai()          - the whole library of an X-Plane folder.
//   object_status_cai()          - is an object file there for the plugin, and from where.
//   check_template_text_cai()    - the JSON check (errors, warnings, notes).
//   objects_report_cai()         - every pool's files with their status.
//   make_scene_set_cai()         - one random set of a scenario / scene, from a seed.
//   local_xy_m_cai()             - a placed object's east / north metres from the spot.
//   pool_kind_cai()              - a pool's kind for the drawing (people, car, truck ...).
// =====================================================================================

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/generate/scenario_data.hpp"

namespace mx::generate
{

struct geo_point_ll
{
  double lat{ 0.0 };
  double lon{ 0.0 };
};

inline constexpr const char* k_xplane_install_file = "x-plane_install_12.txt";
inline constexpr const char* k_scenery_packs_file  = "Custom Scenery/scenery_packs.ini";
inline constexpr const char* k_library_file_name   = "library.txt";
inline constexpr const char* k_region_all          = "all";

// ---------------------------------------------------------------- X-Plane folders
// The folders listed in x-plane_install_12.txt (the OS's place for it; "install_file" for tests),
// only those that are X-Plane folders.
std::vector<std::filesystem::path> xplane_installs_cai(const std::optional<std::filesystem::path>& install_file = std::nullopt);
bool                               is_xplane_folder_cai(const std::filesystem::path& folder);

// ---------------------------------------------------------------- the library
struct library_entry
{
  std::string           pack;          // the pack's folder name ("X-Plane: 1000 roads" for X-Plane's own)
  std::filesystem::path real_file;
  std::string           kind;          // "EXPORT", "EXPORT_BACKUP", ...
  std::string           region;        // k_region_all, or the region's name
  bool                  is_private{ false };
  bool                  file_exists{ false };
};

struct library_index
{
  std::map<std::string, std::vector<library_entry>> paths;   // virtual path -> entries (pack order)
  std::vector<std::string>                          packs_read;
  std::vector<std::string>                          packs_not_listed;   // in Custom Scenery, not in scenery_packs.ini
  std::vector<std::string>                          packs_disabled;     // SCENERY_PACK_DISABLED
  std::vector<std::string>                          problems;           // unreadable files, bad lines
  std::map<std::string, std::string>                excluded;           // EXPORT_EXCLUDE: virtual path -> the pack (lower packs are ignored)
  std::filesystem::path                             xplane_folder;
};

void                     parse_library_txt_cai(std::string_view text, const std::string& pack, const std::filesystem::path& pack_folder,
                                               library_index& index);
// the enabled packs (folders) in scenery_packs.ini's order; *GLOBAL_AIRPORTS* is skipped; the
// disabled packs' folder names go to "disabled"
std::vector<std::filesystem::path> read_scenery_packs_cai(const std::filesystem::path& xplane_folder, std::vector<std::string>& problems,
                                                          std::vector<std::string>* disabled = nullptr);
library_index            build_library_cai(const std::filesystem::path& xplane_folder);

enum class object_state
{
  found,          // in the library (all regions), or a "{random}/" file that is there
  region_only,    // only in REGION blocks: there in some parts of the world
  private_only,   // only PRIVATE exports: a plugin cannot use it
  missing,
};
struct object_status
{
  object_state state{ object_state::missing };
  std::string  where;   // the packs that give it, or the file
};
// The plugin asks X-Plane's library (XPLMLookupObjects); "{random}/..." is the missions folder's
// random pack (Custom Scenery/missionx_v4/random/...).
object_status            object_status_cai(const library_index& library, const std::string& file);
const char*              object_state_text_cai(object_state state);

// ---------------------------------------------------------------- the JSON check
enum class issue_level
{
  error,
  warning,
  note,
};
struct check_issue
{
  issue_level level{ issue_level::note };
  std::string text;
};
struct template_check
{
  std::vector<check_issue>     issues;
  std::optional<scenario_data> data;   // when the plugin can read it
  [[nodiscard]] int            count_cai(issue_level level) const;
};
template_check           check_template_text_cai(std::string_view json_text);
template_check           check_template_file_cai(const std::filesystem::path& file);
const char*              issue_level_text_cai(issue_level level);

// ---------------------------------------------------------------- the 3D objects
struct pool_file_report
{
  std::string   file;
  object_status status;
};
struct pool_report
{
  std::string                   pool;
  std::vector<pool_file_report> files;
  int                           found{ 0 };   // found or region_only
  bool                          used{ false };   // named by a scene
};
std::vector<pool_report> objects_report_cai(const scenario_data& data, const library_index& library);

// ---------------------------------------------------------------- the scene sets
enum class set_source
{
  scenario,   // one of the scenario's scenes, by chance (as Generate)
  scene,      // this scene
  hospital,   // the hospital scene
};
struct set_choice
{
  set_source  source{ set_source::scenario };
  std::string name;   // the scenario's id, or the scene's name
};
inline constexpr double k_set_spot_lat = 45.52;    // the fake place (any spot works: metres are what counts)
inline constexpr double k_set_spot_lon = -122.68;

struct scene_set
{
  unsigned int                seed{ 0 };
  std::string                 scene_name;
  std::optional<double>       road_bearing_deg;   // none: the hospital (no road)
  std::vector<placed_object>  objects;
  std::string                 note;               // what Generate changed (objects pulled back)
  std::optional<geo_point_ll> hover_spot;          // a land / hover pick-up: where the hover ring goes
};
// One set as Generate makes it from this seed. as_in_xplane: objects X-Plane lacks are replaced from
// their pool or left out, and the scene limits apply; off: every object is drawn, found or not.
scene_set                make_scene_set_cai(const scenario_data& data, const set_choice& choice, unsigned int seed, const library_index& library,
                                            bool as_in_xplane);

struct local_xy
{
  double east_m{ 0.0 };
  double north_m{ 0.0 };
};
local_xy                 local_xy_m_cai(double spot_lat, double spot_lon, double lat, double lon);

enum class pool_kind
{
  person,
  small_item,
  car,
  big_vehicle,
  other,
};
pool_kind                pool_kind_cai(std::string_view pool_name);
double                   pool_kind_radius_m_cai(pool_kind kind);   // the drawn circle's size

} // namespace mx::generate
