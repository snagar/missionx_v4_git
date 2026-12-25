#pragma once
// =====================================================================================
// core/generate/start_finder.hpp
// Developer: Snagar.Dev
//
// Role:
//   build 86: where a generated mission starts (the Generate page's "Start" choice):
//     plane_position - where the plane is (default): named after the airport it is at, or
//                      "your position"; in the air = an air start (no move, no "back to start")
//     ramp_here      - a ramp for the plane at the airport the plane is at, or the nearest one
//     chosen_airport - an ICAO; a ramp for the plane there
//   Ramps come from map::pick_ramp_cai (v3's order by plane size; helicopters: helipads first).
//   plane_needs_move_cai(): on "Fly", the plane is moved when the start is a ramp and the
//   plane is more than k_start_move_m away (or in the air).
//
// Functions:
//   find_start_cai(), plane_needs_move_cai(), start_kind_key_cai() / start_kind_from_key_cai()
// =====================================================================================

#include <optional>
#include <random>
#include <string>
#include <string_view>

#include "core/db/xp_queries.hpp"
#include "core/generate/place.hpp"
#include "core/sim/sim_interface.hpp"

namespace mx::generate
{

inline constexpr double k_start_move_m          = 20.0;   // as "Move the plane to the start" (build 80 fix4)
inline constexpr double k_start_near_airport_nm = 20.0;   // "a ramp here": the nearest airport within this

enum class start_kind
{
  plane_position,
  ramp_here,
  chosen_airport,
};

const char*               start_kind_key_cai(start_kind kind);
std::optional<start_kind> start_kind_from_key_cai(std::string_view key);

struct start_result
{
  std::optional<place> start;     // kind start_point; heading_deg set for a ramp
  bool                 air{ false };   // an air start
  std::string          text;      // for the review: "LLHA Haifa, ramp H1" / "your position (in the air)"
  std::string          error;     // why there is no start
};

// queries may be not ready (no database): plane_position still works ("your position").
start_result find_start_cai(db::xp_queries_cai& queries, start_kind kind, const sim::plane_state& plane, std::optional<db::plane_category> category,
                            std::string_view icao, std::mt19937& rng);

// True when the plane must be moved to the start before flying (a ramp start only).
bool plane_needs_move_cai(const sim::plane_state& plane, const place& start, bool air_start);

} // namespace mx::generate
