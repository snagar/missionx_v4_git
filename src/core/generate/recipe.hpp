#pragma once
// =====================================================================================
// core/generate/recipe.hpp
// Developer: Snagar.Dev
//
// Role:
//   build 82: a recipe = the rules Generate follows for one mission type: what each leg
//   looks for, in which order of fallback, and how far. Two recipes for now (the test bed):
//     medevac - helicopters: pick up at a spot, fly to a hospital, ... , back to base
//     ga_explore - build 86 fix1 (was cargo): "GA: explore nearby airports" as v3's GA screen: small
//                  planes, airport to airport, for the fun of finding new places (cargo comes later)
//   Recipes are C++ data now; later they can be read from JSON files.
//   The leg contents (tasks, messages, inventory, objects) come in build 84.
//
// Functions:
//   recipe::step_for_leg_cai()     - what leg N looks for
//   medevac_recipe_cai(), ga_explore_recipe_cai(), recipe_for_cai()
//   mission_type_key_cai() / mission_type_from_key_cai()
//   leg_role_label_cai()           - "Pick up", "Hospital" ...
// =====================================================================================

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/db/xp_queries.hpp"
#include "core/generate/place.hpp"

namespace mx::generate
{

// medevac: v3 used 5..25 nm for the accident and the nearest hospital up to about 40 nm
inline constexpr double k_medevac_pickup_min_nm   = 5.0;
inline constexpr double k_medevac_pickup_max_nm   = 25.0;
inline constexpr double k_medevac_hospital_max_nm = 40.0;
inline constexpr double k_medevac_call_lowest_nm  = 1.0;     // build 89: the "distance to the calls" range's ends
inline constexpr double k_medevac_call_highest_nm = 80.0;
inline constexpr int    k_medevac_default_legs    = 3;   // pick up, hospital, back to base
// GA explore (v3's GA screen: "Flight area: 41 to 62", "up to 4 landing locations")
inline constexpr int    k_ga_min_landings         = 1;
inline constexpr int    k_ga_max_landings         = 4;
inline constexpr int    k_ga_default_landings     = 4;
inline constexpr double k_ga_min_max_leg_nm       = 15.0;    // the "longest leg" slider
inline constexpr double k_ga_max_max_leg_nm       = 150.0;
inline constexpr double k_ga_default_max_leg_nm   = 62.0;
inline constexpr double k_ga_shortest_leg_part    = 0.66;
inline constexpr double k_ga_default_min_leg_nm   = 41.0;    // build 89: "leg length" from (v3: 41 of 62)
inline constexpr double k_ga_lowest_leg_nm        = 5.0;     // build 89: the range's ends
inline constexpr double k_range_min_gap_nm        = 1.0;     // build 89: "to" stays at least this above "from"    // the shortest leg: this part of the longest (v3: 41 of 62)
// build 94: the landings by plane: GA (props, floats, turboprops) 1-4, weights 40 / 40 / 15 / 5;
// jets and bigger 1-2, weights 80 / 20. The longest leg: 150 nm for GA, 1500 nm for jets and bigger.
inline constexpr double k_ga_jets_max_max_leg_nm = 1500.0;
struct landings_range
{
  int              lowest{ k_ga_min_landings };
  int              highest{ k_ga_max_landings };
  std::vector<int> weights;   // weights[0] for "lowest" ...
};
landings_range ga_landings_range_cai(std::optional<db::plane_category> plane);
int            draw_landings_cai(const landings_range& range, std::uint32_t seed);
double         ga_highest_leg_nm_cai(std::optional<db::plane_category> plane);

// a fallback "the same kind, further out"
inline constexpr double k_wider_ring_scale = 2.0;

enum class mission_type
{
  medevac,
  ga_explore,   // build 86 fix1: was cargo (its key "cargo" is still read)
};

const char*                 mission_type_key_cai(mission_type type);
std::optional<mission_type> mission_type_from_key_cai(std::string_view key);

enum class leg_role
{
  pickup,        // medevac: the patient
  hospital,      // medevac: unload the patient
  landing,       // build 86 fix1 (was delivery): GA explore: land at the next airport
  return_home,   // back to where the mission started
};

const char* leg_role_label_cai(leg_role role);
const char* leg_role_key_cai(leg_role role);   // build 84: "pickup", "hospital", "landing", "return_home"

// one try of the fallback order: a kind, maybe in a wider ring
struct place_try
{
  place_kind kind{ place_kind::airport };
  double     ring_scale{ 1.0 };   // max_nm times this
};

struct leg_step
{
  leg_role               role{ leg_role::landing };
  std::vector<place_try> order;           // tried first to last; start_point always works
  double                 min_nm{ 0.0 };
  double                 max_nm{ 50.0 };
  bool                   avoid_back{ false };   // not back toward where the leg started from
  bool                   landing_spot{ false }; // build 83: an OSM spot must be flat and dry (terrain checks)
  std::string              way_kind;              // build 84: OSM spots: "road", "trail", "" (both)
  std::vector<std::string> way_classes;           // build 84: OSM spots: the classes to keep (a scenario's filter)
};

struct recipe
{
  mission_type                      type{ mission_type::ga_explore };
  std::string                       title;          // "Medevac"
  std::optional<db::plane_category> plane;          // fixed for the recipe (medevac: helos); none = the pilot's plane
  int                               default_legs{ 3 };

  // What leg leg_index (0 = the first) of leg_count looks for.
  [[nodiscard]] leg_step step_for_leg_cai(int leg_index, int leg_count) const;
};

recipe medevac_recipe_cai();
recipe ga_explore_recipe_cai();
// GA explore: the legs between the shortest (k_ga_shortest_leg_part of it) and the longest
// build 89: the pilot's own range (from / to, kept in order and inside the limits)
leg_step ga_leg_range_cai(leg_step step, double min_leg_nm, double max_leg_nm, double highest_nm = k_ga_max_max_leg_nm);
leg_step ga_leg_ring_cai(leg_step step, double max_leg_nm);
recipe recipe_for_cai(mission_type type);

} // namespace mx::generate
