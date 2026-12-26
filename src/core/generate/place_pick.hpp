#pragma once
// =====================================================================================
// core/generate/place_pick.hpp
// Developer: Snagar.Dev
//
// Role:
//   build 82: choose one place from a source's candidates (v3: gen_target_base_on_*).
//   Rules, in order:
//     1. inside the ring (min..max nm from the query's point)      - hard
//     2. not used before in this mission                           - hard
//     3. not toward the direction to avoid (+- half width)         - soft: when it leaves
//        nothing, the places of step 2 are used
//   then one at random (the caller's random engine: a fixed seed gives the same pick).
//   The counts after each step go to the log, so "why this place" can be read later.
// =====================================================================================

#include <optional>
#include <random>
#include <string>
#include <vector>

#include "core/generate/place.hpp"

namespace mx::generate
{

struct pick_result
{
  std::optional<place> chosen;
  int                  candidates{ 0 };
  int                  in_ring{ 0 };
  int                  not_used{ 0 };
  int                  not_avoided{ 0 };
  bool                 avoid_ignored{ false };   // the direction rule left nothing, so it was dropped
  std::string          reason;                   // why none: "none in 5..40 nm", "all 3 used"
  // build 93: the route's shape
  int                  kept_away{ 0 };           // places left after "not near an earlier stop"
  bool                 keep_away_ignored{ false };
  std::string          direction;                // "straight" / "turn left" / "turn right" / "back" ("" = no weights)
  int                  turn_side{ 0 };           // the chosen place's side: -1 left, +1 right, 0 straight / back
  std::string          size;                     // build 94: the size drawn ("" = no size weights)
};

// build 93: the direction of "bearing" from a place the plane flew into on "heading":
// 0 straight, 1 turn, 2 back; side: -1 left, +1 right (0 for straight and back)
int route_part_cai(double heading_deg, double bearing_deg, int& side);

// The angle between two bearings, 0..180.
double bearing_gap_deg_cai(double first_deg, double second_deg);

pick_result pick_place_cai(const std::vector<place>& candidates, const place_query& query, std::mt19937& rng);

// "12 found, 9 in ring, 8 not used, 5 not toward 180 -> picked LLHA (34.2 nm, 120 deg)"
std::string describe_pick_cai(const pick_result& pick);

} // namespace mx::generate
