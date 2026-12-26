#pragma once
// core/map/airport_start.hpp
//
// Role:
//   Where a mission can start at an airport (build 40, the map's airport panel):
//   its ramps (each marked "fits" for the mission's plane type, a suggestion only: the
//   designer may pick any of them), and the start of each runway.
//
// Functions:
//   start_choices_cai()   - every ramp and runway start, the suggested one first
//   ramp_fits_cai()       - true when a ramp's "for planes" allows the plane type
//   ramp_search_order_cai() / pick_ramp_cai() - build 41: a random ramp for a target, as in
//                           v3: the plane's own size first, then bigger ramps for a small
//                           plane, smaller ones for a big plane (heavies stop at jets).
//                           Helicopters: helipads, then GA / turboprop ramps away from gates.
//   land_area_cai()       - build 41: the "land at the airport" polygon: the airport
//                           boundary, else the runways (with a grace margin) as one polygon
//
// Notes:
//   - The suggestion: a ramp that fits the plane type (unknown type: any ramp that is not a
//     helipad), else the start of the longest runway (end 1, heading along the runway).
//   - Pure functions over xp_queries rows, so the tests check them without a window.

#include <cstddef>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "core/db/xp_queries.hpp"

namespace mx::map
{

struct start_choice
{
  enum class kind
  {
    ramp,
    runway,
  };
  kind        what{ kind::ramp };
  std::string label;        // "Gate A1" / "Runway 08"
  double      lat{ 0.0 };
  double      lon{ 0.0 };
  double      heading_deg{ 0.0 };
  bool        fits{ true }; // ramps: allowed for the plane type (runways: always true)
  bool        suggested{ false };
};

// No category: as props (build 42).
bool ramp_fits_cai(const mx::db::ramp_row& ramp, std::optional<mx::db::plane_category> category);

// build 42: the plane type the map uses, and where it came from (shown to the user):
// Mission info > plane type, else Settings > Force plane type, else the plane in X-Plane,
// else props (the order then climbs to bigger ramps).
struct plane_type_choice
{
  mx::db::plane_category category{ mx::db::plane_category::props };
  std::string            source;   // "Mission info", "the plane in X-Plane", ...
};
plane_type_choice effective_plane_type_cai(const std::string& mission_type, const std::string& forced_type, const std::string& guessed_type);

// Suggested first, then the other ramps (fitting ones first), then every runway end.
std::vector<start_choice> start_choices_cai(const std::vector<mx::db::ramp_row>& ramps, const std::vector<mx::db::runway_row>& runways,
                                            std::optional<mx::db::plane_category> category);

// build 41 ------------------------------------------------------------------------------
inline constexpr double k_default_runway_grace_m     = 30.0;    // around the runways (user range 10..50)
inline constexpr double k_default_park_radius_m      = 30.0;    // "park at a ramp": this close, on the ground
inline constexpr double k_default_runway_park_radius_m = 60.0;  // no ramp: the runway's centre, this close
inline constexpr double k_helo_gate_clearance_m      = 150.0;   // a helicopter uses a GA ramp this far from airline gates

// The sizes tried, in order (build 92: GA never above jets):
//   props, floats: props, turboprops, jets      turboprops: turboprops, jets
//   jets: jets, airliner, heavy                  airliner: airliner, heavy, jets
//   heavy: heavy, airliner, jets
// Helicopters are handled apart (empty here): helipads, then prop and turboprop ramps.
std::vector<mx::db::plane_category> ramp_search_order_cai(mx::db::plane_category category);

// A random ramp for the plane type (index into ramps), std::nullopt when none suits.
// No type: as props (build 42; was any ramp).
std::optional<std::size_t> pick_ramp_cai(const std::vector<mx::db::ramp_row>& ramps, std::optional<mx::db::plane_category> category,
                                         std::mt19937& rng);

// build 92: what a ramp is for, besides the plane's size --------------------------------
// any: no wish; cargo: the ramps marked "cargo" first; airline: the gates (location "gate" or
// operation "airline", or a name with "term") first, the airline's own gates before them.
enum class ramp_use
{
  any,
  cargo,
  airline,
};
const char* ramp_use_text_cai(ramp_use use);

struct ramp_wish
{
  std::optional<mx::db::plane_category> category;   // none: as props
  ramp_use                              use{ ramp_use::any };
  // placeholder (build 92): where the airline comes from (the flight plan, the plane's livery)
  // is not decided yet: empty = any airline's gates
  std::string airline;
};

// Airliners and heavies fly for an airline (their gates first); others: any ramp.
ramp_use default_ramp_use_cai(std::optional<mx::db::plane_category> category);

// True when the ramp is marked for that use (any: always).
bool ramp_is_for_use_cai(const mx::db::ramp_row& ramp, ramp_use use, const std::string& airline = {});

struct ramp_pick
{
  std::optional<std::size_t> index;   // into the ramps (none: no ramp suits the plane)
  std::string                why;     // for the log: "jets ramp, an airline gate"
};

// A random ramp for the wish: the plane's size order (above); with a use, a ramp for that use
// in any size of the order first, then any ramp of the order.
ramp_pick pick_ramp_for_cai(const std::vector<mx::db::ramp_row>& ramps, const ramp_wish& wish, std::mt19937& rng);

using lat_lon = std::pair<double, double>;

// "lat,lon|lat,lon|..." (xp_airports.boundary) to points; empty when fewer than 3.
std::vector<lat_lon> parse_boundary_cai(const std::string& text);

// The boundary when it has 3 points or more, else the convex hull of every runway's
// rectangle grown by grace_m on each side and end. Empty when neither exists.
std::vector<lat_lon> land_area_cai(const std::string& boundary, const std::vector<mx::db::runway_row>& runways,
                                   double grace_m = k_default_runway_grace_m);

// build 92: "End this leg here": the plane is at the airport when it is inside its runways'
// area (grown by k_at_airport_grace_m), or this near one of its ramps or helipads, or (no
// runways and no ramps) this near its datum.
inline constexpr double k_at_airport_grace_m  = 150.0;
inline constexpr double k_at_airport_ramp_m   = 300.0;
inline constexpr double k_at_airport_datum_m  = 1852.0;
bool plane_at_airport_cai(double plane_lat, double plane_lon, double airport_lat, double airport_lon, const std::vector<mx::db::runway_row>& runways,
                          const std::vector<mx::db::ramp_row>& ramps);

} // namespace mx::map
