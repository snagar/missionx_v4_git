// =====================================================================================
// core/generate/recipe.cpp
// Developer: Snagar.Dev
// build 82: see recipe.hpp.
// =====================================================================================

#include "core/generate/recipe.hpp"

#include <random>

#include <algorithm>

namespace mx::generate
{

const char* mission_type_key_cai(mission_type type)
{
  switch (type)
  {
    case mission_type::medevac: return "medevac";
    case mission_type::ga_explore: return "ga_explore";
  }
  return "ga_explore";
}

std::optional<mission_type> mission_type_from_key_cai(std::string_view key)
{
  if (key == "medevac")
    return mission_type::medevac;
  if (key == "ga_explore" || key == "cargo")   // build 86 fix1: "cargo" from builds 82-86
    return mission_type::ga_explore;
  return std::nullopt;
}

const char* leg_role_label_cai(leg_role role)
{
  switch (role)
  {
    case leg_role::pickup:      return "Pick up";
    case leg_role::hospital:    return "Hospital";
    case leg_role::landing:     return "Land at";
    case leg_role::return_home: return "Back to base";
  }
  return "Land at";
}

const char* leg_role_key_cai(leg_role role)
{
  switch (role)
  {
    case leg_role::pickup:      return "pickup";
    case leg_role::hospital:    return "hospital";
    case leg_role::landing:     return "landing";
    case leg_role::return_home: return "return_home";
  }
  return "landing";
}

leg_step recipe::step_for_leg_cai(int leg_index, int leg_count) const
{
  leg_step step;
  const bool last_leg = leg_index >= leg_count - 1;
  if (type == mission_type::medevac)
  {
    // pick up, hospital, pick up, hospital ... ; an odd count ends back at base
    if (last_leg && leg_count % 2 == 1)
    {
      step.role  = leg_role::return_home;
      step.order = { { place_kind::start_point } };
      return step;
    }
    if (leg_index % 2 == 0)
    {
      // build 83: OSM spots (a point on a road or a trail) first, checked flat and dry
      step.role       = leg_role::pickup;
      step.min_nm     = k_medevac_pickup_min_nm;
      step.max_nm     = k_medevac_pickup_max_nm;
      step.avoid_back = true;
      step.landing_spot = true;
      step.order      = { { place_kind::osm_spot },
                          { place_kind::helipad },
                          { place_kind::heliport },
                          { place_kind::airport },
                          { place_kind::heliport, k_wider_ring_scale },
                          { place_kind::airport, k_wider_ring_scale } };
      return step;
    }
    // the hospital: the nearest suitable one is fine (no ring minimum, no direction rule)
    step.role   = leg_role::hospital;
    step.min_nm = 0.0;
    step.max_nm = k_medevac_hospital_max_nm;
    step.order  = { { place_kind::hospital }, { place_kind::heliport }, { place_kind::helipad }, { place_kind::airport },
                    { place_kind::start_point } };
    return step;
  }

  // GA explore: airport to airport, airports that suit the plane
  step            = ga_leg_ring_cai(step, k_ga_default_max_leg_nm);
  step.role       = leg_role::landing;
  step.avoid_back = true;
  step.order      = { { place_kind::airport }, { place_kind::airport, k_wider_ring_scale }, { place_kind::start_point } };
  return step;
}

recipe medevac_recipe_cai()
{
  recipe made;
  made.type         = mission_type::medevac;
  made.title        = "Medevac";
  made.plane        = db::plane_category::helos;
  made.default_legs = k_medevac_default_legs;
  return made;
}

recipe ga_explore_recipe_cai()
{
  recipe made;
  made.type         = mission_type::ga_explore;
  made.title        = "GA: explore nearby airports";
  made.plane        = db::plane_category::props;   // by the mission type, not the plane flown (an opt-in on the page)
  made.default_legs = k_ga_default_landings;
  return made;
}

leg_step ga_leg_range_cai(leg_step step, double min_leg_nm, double max_leg_nm, double highest_nm)
{
  const double longest = std::clamp(max_leg_nm, k_ga_min_max_leg_nm, std::max(k_ga_min_max_leg_nm, highest_nm));
  step.max_nm          = longest;
  step.min_nm          = std::clamp(min_leg_nm, k_ga_lowest_leg_nm, longest - k_range_min_gap_nm);
  return step;
}

leg_step ga_leg_ring_cai(leg_step step, double max_leg_nm)
{
  const double longest = std::clamp(max_leg_nm, k_ga_min_max_leg_nm, k_ga_max_max_leg_nm);
  step.min_nm          = longest * k_ga_shortest_leg_part;
  step.max_nm          = longest;
  return step;
}

recipe recipe_for_cai(mission_type type)
{
  return type == mission_type::medevac ? medevac_recipe_cai() : ga_explore_recipe_cai();
}

// build 94 -------------------------------------------------------------------------------

landings_range ga_landings_range_cai(std::optional<db::plane_category> plane)
{
  using pc = db::plane_category;
  if (plane && (*plane == pc::jets || *plane == pc::airliner || *plane == pc::heavy_airliner))
    return { 1, 2, { 80, 20 } };
  return { k_ga_min_landings, k_ga_max_landings, { 40, 40, 15, 5 } };
}

int draw_landings_cai(const landings_range& range, std::uint32_t seed)
{
  if (range.weights.empty())
    return range.lowest;
  std::mt19937                     rng(seed);
  std::discrete_distribution<int>  draw(range.weights.begin(), range.weights.end());
  return std::clamp(range.lowest + draw(rng), range.lowest, range.highest);
}

double ga_highest_leg_nm_cai(std::optional<db::plane_category> plane)
{
  using pc = db::plane_category;
  return plane && (*plane == pc::jets || *plane == pc::airliner || *plane == pc::heavy_airliner) ? k_ga_jets_max_max_leg_nm : k_ga_max_max_leg_nm;
}

} // namespace mx::generate
