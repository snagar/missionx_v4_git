// =====================================================================================
// core/generate/recipe.cpp
// Developer: Snagar.Dev
// build 82: see recipe.hpp.
// =====================================================================================

#include "core/generate/recipe.hpp"

namespace mx::generate
{

const char* mission_type_key_cai(mission_type type)
{
  switch (type)
  {
    case mission_type::medevac: return "medevac";
    case mission_type::cargo:   return "cargo";
  }
  return "cargo";
}

std::optional<mission_type> mission_type_from_key_cai(std::string_view key)
{
  if (key == "medevac")
    return mission_type::medevac;
  if (key == "cargo")
    return mission_type::cargo;
  return std::nullopt;
}

const char* leg_role_label_cai(leg_role role)
{
  switch (role)
  {
    case leg_role::pickup:      return "Pick up";
    case leg_role::hospital:    return "Hospital";
    case leg_role::delivery:    return "Delivery";
    case leg_role::return_home: return "Back to base";
  }
  return "Delivery";
}

const char* leg_role_key_cai(leg_role role)
{
  switch (role)
  {
    case leg_role::pickup:      return "pickup";
    case leg_role::hospital:    return "hospital";
    case leg_role::delivery:    return "delivery";
    case leg_role::return_home: return "return_home";
  }
  return "delivery";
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

  // cargo: airport to airport; the plane decides which airports suit
  step.role       = leg_role::delivery;
  step.min_nm     = k_cargo_min_nm;
  step.max_nm     = k_cargo_max_nm;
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

recipe cargo_recipe_cai()
{
  recipe made;
  made.type         = mission_type::cargo;
  made.title        = "Cargo";
  made.default_legs = k_cargo_default_legs;
  return made;
}

recipe recipe_for_cai(mission_type type)
{
  return type == mission_type::medevac ? medevac_recipe_cai() : cargo_recipe_cai();
}

} // namespace mx::generate
