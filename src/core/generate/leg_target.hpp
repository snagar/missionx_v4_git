#pragma once
// =====================================================================================
// core/generate/leg_target.hpp
// Developer: Snagar.Dev
//
// Role:
//   build 82: "where does the next leg go?" Walks a leg step's fallback order: for each
//   kind, every source that has that kind is asked, and place_pick chooses one. The first
//   kind that gives a place wins; "back to start" always does. Each try goes to the log:
//   what was asked, what came back, how long it took. Runs on the next-leg worker.
//
// Functions:
//   find_leg_target_cai()   - the place for one leg (or why none)
// =====================================================================================

#include <functional>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "core/generate/place.hpp"
#include "core/generate/place_source.hpp"
#include "core/generate/point_checks.hpp"
#include "core/generate/recipe.hpp"
#include "core/generate/safe_spot.hpp"

namespace mx::generate
{

// What the mission looks like when the leg is built (the expected state at the current target).
struct build_state
{
  double                            lat{ 0.0 };   // where the leg starts
  double                            lon{ 0.0 };
  std::optional<double>             came_from_lat;   // where the previous leg started (the direction not to go back to)
  std::optional<double>             came_from_lon;
  double                            start_lat{ 0.0 };   // where the mission started ("back to start")
  double                            start_lon{ 0.0 };
  std::string                       start_name;
  std::optional<db::plane_category> plane;
  int                               leg_index{ 0 };     // the leg being built (0 = the first)
  int                               leg_count{ 1 };
  std::vector<std::string>          used_ids;
  // build 93: the route's shape (GA explore): direction weights, the loop's side, the stops so far
  std::optional<route_weights>           weights;
  int                                    turn_side{ 0 };
  std::vector<std::pair<double, double>> visited;
  std::optional<size_weights>            sizes;   // build 94: GA explore: airports by size
  bool                                   unknown_location{ false };   // build 95: Medevac pickups: a search marker
};

// build 95: the search marker: this far from the scene, in a random direction; on flat, dry ground
// when the terrain can be probed (else as it falls); tries before it is placed without the check
inline constexpr double k_search_marker_min_nm = 0.4;
inline constexpr double k_search_marker_max_nm = 0.6;
inline constexpr int    k_search_marker_tries  = 8;
std::pair<double, double> search_marker_at_cai(double lat, double lon, std::mt19937& rng, const terrain_fn& terrain, std::string& note);

// The stage line for the status bar ("Heliport: X-Plane database")
using progress_fn = std::function<void(const std::string& stage)>;

struct target_result
{
  std::optional<place>     target;
  std::vector<std::string> tries;      // one line per try, for the log and "why"
  std::string              summary;    // "LLHA Haifa (heliport, 34 nm)" or why none
  bool                     cancelled{ false };
  double                   elapsed_ms{ 0.0 };
  // build 88: for the review and the deck
  std::vector<std::string> source_errors;   // "Overpass: Overpass did not answer (overpass-api.de: 504, ...)"
  bool                     fell_back{ false };   // the place is not of the step's first kind
  std::string              wanted;           // the step's first kind ("road / trail spot")
  airport_features         features;         // build 89: runways, helipads, ramps around the target (the scene keeps off them)
};

// build 88: one line for the review when the place is not the one wanted or a source failed
// ("Overpass did not answer (...); an airport was used instead."); "" = nothing to say
std::string target_note_cai(const target_result& result);

inline constexpr int k_max_spot_checks = 6;   // build 83: spots tried per answer when they fail the terrain check

// terrain (build 83): when set, a landing step's OSM spots are checked (flat, dry); a spot that
// fails is dropped and another is picked from the same answer.
// 102 fix5: true when a hospital has a helipad (X-Plane's near it, or OSM's): a hospital without
// one is skipped, up to k_hospital_pad_tries hospitals (the last one tried is then used anyway)
using pad_check_fn = std::function<bool(const place& hospital)>;
inline constexpr int k_hospital_pad_tries = 2;

target_result find_leg_target_cai(const leg_step& step, const build_state& state, const place_sources& sources, std::mt19937& rng,
                                  const progress_fn& progress, const cancel_check& cancel, const terrain_fn& terrain = {},
                                  const pad_check_fn& has_pad = {});

} // namespace mx::generate
