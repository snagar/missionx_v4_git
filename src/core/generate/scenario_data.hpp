#pragma once
// =====================================================================================
// core/generate/scenario_data.hpp
// Developer: Snagar.Dev
//
// Role:
//   build 84: the Medevac data in assets/templates/medevac.json (102 fix19; was assets/generate/) (made from the v3 template by
//   tools/convert_v3_medevac.py): the accident scenarios, their OSM filters, the 3D accident
//   scenes and the object pools. The scenario is chosen in flight, for each call: the one the
//   pilot asked for, or one by weight ("any"). Its scene is placed around the spot, lined up
//   with the road (v3's "{vec}+bearing|distance").
//
// Functions:
//   parse_scenario_data_cai() / load_scenario_data_cai()
//   scenario_data_file_cai()     - fix2 of 86: custom_<name>.json first (the user's own copy);
//                                  102 fix19: also from the old generate/ folder for one build
//   pick_scenario_cai()          - by id, or "any" by weight (only those for the plane)
//   apply_scenario_cai()         - a pick-up leg step takes the scenario's roads / trails
//   place_scene_cai()            - a scene variant -> objects at world positions
// =====================================================================================

#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include "core/generate/recipe.hpp"

namespace mx::generate
{

inline constexpr int         k_scenario_data_format = 1;
inline constexpr const char* k_scenario_any         = "any";
inline constexpr const char* k_medevac_data_file    = "templates/medevac.json";   // under the plugin's assets (102 fix19: was generate/)
inline constexpr const char* k_old_medevac_data_file = "generate/medevac.json";    // 102 fix19: read for one build (a user's custom_ file)
inline constexpr const char* k_custom_data_prefix   = "custom_";                  // fix2: "custom_medevac.json" next to it wins

// one object of a scene, placed from the spot along the road's direction ({vec})
struct scene_object
{
  std::string           name;
  std::string           pool;              // one of the pool's files is used
  double                bearing_deg{ 0.0 };   // from the road's direction
  double                distance_m{ 0.0 };
  std::optional<double> heading_deg;       // from the road's direction; none = 0
  double                heading_spread_deg{ 0.0 };   // +- random
  std::optional<double> roll_deg;
  int                   chance_pct{ 100 };   // v3 "optional=60%"
};
using scene_variant = std::vector<scene_object>;

struct pickup_rule
{
  std::string              way;      // "road", "trail", "piste" (102 fix7)
  std::string              filter;   // a name in scenario_data::filters
  std::vector<std::string> scenes;   // names in scenario_data::scenes (one is drawn)
  // 102 fix7: a hint: "land" or "land_hover" ("" = our rules: a road lands, a trail / piste may hover)
  std::string              task;
};
inline constexpr const char* k_pickup_task_land       = "land";
inline constexpr const char* k_pickup_task_land_hover = "land_hover";

struct scenario
{
  std::string              id;
  std::string              title;
  int                      weight{ 0 };          // 0 = never chosen by "any"
  std::vector<std::string> plane_types;          // empty = any plane
  std::string              story;
  pickup_rule              pickup;
  int                      min_calls{ 1 };
  int                      max_calls{ 1 };
};

struct scenario_data
{
  std::vector<scenario>                               scenarios;
  std::map<std::string, std::vector<std::string>>     filters;   // name -> OSM classes
  std::map<std::string, std::vector<scene_variant>>   scenes;
  std::map<std::string, std::vector<std::string>>     pools;     // name -> object files
  std::vector<scene_variant>                          hospital_scene;
  std::string                                         source_name;   // fix2: the file read ("custom_medevac.json")
};

std::optional<scenario_data> parse_scenario_data_cai(std::string_view json_text, std::string& error);
std::optional<scenario_data> load_scenario_data_cai(const std::filesystem::path& file, std::string& error);
// build 86 fix2: the file to read: "custom_<name>" next to it when there is one (the user's own,
// never overwritten by a deploy), else the file itself
std::filesystem::path        scenario_data_file_cai(const std::filesystem::path& file);
// 102 fix19: as above; with no custom_ file next to "file", a custom_ file next to "old_file" (the
// folder before the rename) is used and "from_old" is set
std::filesystem::path        scenario_data_file_cai(const std::filesystem::path& file, const std::filesystem::path& old_file, bool& from_old);

// wanted_id: a scenario's id, or k_scenario_any (by weight). plane_type: "helos" ... ("" = any).
const scenario* pick_scenario_cai(const scenario_data& data, std::string_view wanted_id, std::string_view plane_type, std::mt19937& rng);

// A pick-up step takes the scenario's road / trail and its OSM classes.
void apply_scenario_cai(leg_step& step, const scenario& chosen, const scenario_data& data);

struct placed_object
{
  std::string           name;
  std::string           file;
  double                lat{ 0.0 };
  double                lon{ 0.0 };
  double                heading_deg{ 0.0 };
  std::optional<double> roll_deg;
  std::string           pool{};   // 102 fix20: the pool it came from (the template check tool draws by it); last, for brace lists
};

// 102 fix7: is this object (a library path) in X-Plane? (none: every object is taken as there)
using object_exists_fn = std::function<bool(const std::string& file)>;

// 102 fix7: one object from a pool: the pool shuffled (rng), the first one that exists ("" = none)
std::string pick_pool_object_cai(const std::vector<std::string>& pool, std::mt19937& rng, const object_exists_fn& exists);

// One variant of one of the scene names, placed around the spot. road_bearing_deg: the
// way's direction (none: north). Objects whose pool is empty or missing, or none of whose
// objects exists (102 fix7), are left out.
std::vector<placed_object> place_scene_cai(const std::vector<scene_variant>& variants, const scenario_data& data, double lat, double lon,
                                           std::optional<double> road_bearing_deg, std::mt19937& rng, const object_exists_fn& exists = {});

} // namespace mx::generate
