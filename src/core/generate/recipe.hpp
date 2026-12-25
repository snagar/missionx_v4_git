#pragma once
// =====================================================================================
// core/generate/recipe.hpp
// Developer: Snagar.Dev
//
// Role:
//   build 82: a recipe = the rules Generate follows for one mission type: what each leg
//   looks for, in which order of fallback, and how far. Two recipes for now (the test bed):
//     medevac - helicopters: pick up at a spot, fly to a hospital, ... , back to base
//     cargo   - the pilot's plane: airport to airport, the plane decides which airports suit
//   Recipes are C++ data now; later they can be read from JSON files.
//   The leg contents (tasks, messages, inventory, objects) come in build 84.
//
// Functions:
//   recipe::step_for_leg_cai()     - what leg N looks for
//   medevac_recipe_cai(), cargo_recipe_cai(), recipe_for_cai()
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
inline constexpr int    k_medevac_default_legs    = 3;   // pick up, hospital, back to base
// cargo
inline constexpr double k_cargo_min_nm       = 30.0;
inline constexpr double k_cargo_max_nm       = 150.0;
inline constexpr int    k_cargo_default_legs = 3;
// a fallback "the same kind, further out"
inline constexpr double k_wider_ring_scale = 2.0;

enum class mission_type
{
  medevac,
  cargo,
};

const char*                 mission_type_key_cai(mission_type type);
std::optional<mission_type> mission_type_from_key_cai(std::string_view key);

enum class leg_role
{
  pickup,        // medevac: the patient
  hospital,      // medevac: unload the patient
  delivery,      // cargo: the next airport
  return_home,   // back to where the mission started
};

const char* leg_role_label_cai(leg_role role);
const char* leg_role_key_cai(leg_role role);   // build 84: "pickup", "hospital", "delivery", "return_home"

// one try of the fallback order: a kind, maybe in a wider ring
struct place_try
{
  place_kind kind{ place_kind::airport };
  double     ring_scale{ 1.0 };   // max_nm times this
};

struct leg_step
{
  leg_role               role{ leg_role::delivery };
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
  mission_type                      type{ mission_type::cargo };
  std::string                       title;          // "Medevac"
  std::optional<db::plane_category> plane;          // fixed for the recipe (medevac: helos); none = the pilot's plane
  int                               default_legs{ 3 };

  // What leg leg_index (0 = the first) of leg_count looks for.
  [[nodiscard]] leg_step step_for_leg_cai(int leg_index, int leg_count) const;
};

recipe medevac_recipe_cai();
recipe cargo_recipe_cai();
recipe recipe_for_cai(mission_type type);

} // namespace mx::generate
