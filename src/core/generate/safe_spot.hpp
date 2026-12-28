#pragma once
// =====================================================================================
// core/generate/safe_spot.hpp
// Developer: Snagar.Dev
//
// Role (build 89):
//   Keeps a generated scene (an accident, an ambulance) off the places planes use, read from
//   the airport database around the target:
//     - runways: not on one, nor within k_runway_clear_m of its edges (its centre line and
//       half its width);
//     - helipads: not on the pad, nor within k_helipad_clear_m of it (its size, else
//       k_helipad_default_size_m);
//     - ramps (parking spots, gates): not within k_ramp_clear_m, nor in the cone in front of it
//       (k_ramp_front_half_deg either side of its heading, k_ramp_front_m long), where a plane
//       taxis out. This keeps the spots AI traffic plugins use clear too.
//   A scene that is not clear is moved as a whole, step by step (k_shift_steps_m in
//   k_shift_directions directions), to the first place where every object is clear; when none
//   is, the scene is left out. Taxiways are not in the database (TBD).
//
// Functions:
//   blocked_by_cai()            - what a point is too near to ("" = clear)
//   make_scene_safe_cai()       - the scene moved aside, or left out
//   db_airport_features_cai()   - reads the features around a point (the airport database)
// =====================================================================================

#include <array>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "core/db/xp_queries.hpp"
#include "core/engine/geo.hpp"
#include "core/generate/scenario_data.hpp"

namespace mx::generate
{

inline constexpr double k_runway_clear_m         = 30.0;
inline constexpr double k_helipad_clear_m        = 15.0;
inline constexpr double k_helipad_default_size_m = 20.0;
inline constexpr double k_ramp_clear_m           = 20.0;
inline constexpr double k_ramp_front_m           = 60.0;
inline constexpr double k_ramp_front_half_deg    = 30.0;
inline constexpr double k_features_radius_m      = 1500.0;   // the features read around a target
inline constexpr std::array<double, 4> k_shift_steps_m = { 10.0, 20.0, 40.0, 60.0 };
inline constexpr int    k_shift_directions       = 8;

struct runway_strip
{
  engine::geo_point end1;
  engine::geo_point end2;
  double            width_m{ 0.0 };
  std::string       name;   // "09/27"
};

struct helipad_area
{
  engine::geo_point at;
  double            size_m{ 0.0 };
  std::string       name;
};

struct ramp_place
{
  engine::geo_point at;
  double            heading_deg{ 0.0 };
  std::string       name;
};

struct airport_features
{
  std::vector<runway_strip> runways;
  std::vector<helipad_area> helipads;
  std::vector<ramp_place>   ramps;
  std::vector<db::ramp_row> ramp_rows;   // build 92: the ramps and helipads as read (for the planned ramp)
  // 101 fix1: the airport at the point (when there is one): its boundary ("lat,lon|..."; "" = none)
  // and its own runways, for a plane's "inside the airport" area
  std::int64_t                airport_id{ 0 };
  std::string                 boundary;
  std::vector<db::runway_row> airport_runways;
  [[nodiscard]] bool empty() const { return runways.empty() && helipads.empty() && ramps.empty(); }
};

// Reads the features around a point (empty when there are none or no database).
using features_fn = std::function<airport_features(double lat, double lon, double radius_m)>;

// "runway 09/27", "helipad H1", "the front of ramp A3" ("" = clear)
std::string blocked_by_cai(const airport_features& features, const engine::geo_point& point);

struct safe_scene
{
  std::vector<placed_object> objects;   // empty: left out
  double                     moved_m{ 0.0 };
  std::string                note;      // "" = placed where planned
};
safe_scene make_scene_safe_cai(std::vector<placed_object> placed, const airport_features& features);

// The features from the X-Plane airport database (a reader opened for each call: the worker).
features_fn db_airport_features_cai(std::filesystem::path db_file);

} // namespace mx::generate
