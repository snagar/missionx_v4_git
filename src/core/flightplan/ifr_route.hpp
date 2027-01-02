#pragma once
// =====================================================================================
// src/core/flightplan/ifr_route.hpp
// Developer: Snagar.Dev
//
// Role: build 116: "Make it for me: Low IFR / High IFR" (docs/FLIGHT_PLAN_DESIGN.md 4.3).
//   The airway network (build 115) in, route options out; plain data (the caller gives the
//   SIDs' exits and the STARs' entries, read from its procedures).
//
// How a route is made:
//   Usable segments: the chosen level (1 low / 2 high), the cruise flight level between the
//   segment's floor and ceiling, one-way segments in their direction only.
//   On: a SID's exit fix that is on a usable airway (the SID's own length counted as the
//   straight line to it); none: a direct leg to airway fixes within k_ifr_join_nm (then twice).
//   Off: the same at the arrival with STARs' entry fixes.
//   The search: the shortest route (A*: nm flown + k_ifr_change_nm for each change of airway).
//   Up to k_ifr_max_options routes: after each, its segments cost k_ifr_repeat_factor more, and a
//   new route counts when at least k_ifr_min_difference of its fixes are new and it is no more
//   than k_ifr_max_longer longer than the first. A route longer than k_ifr_max_detour times the
//   straight line is dropped. Same input, same routes.
//
// Functions:
//   make_ifr_routes_cai()    - the options (empty: nothing found, or stopped before the first).
//   ifr_cruise_cai()         - the cruise altitude when the plan has none (116 fix1): the plane
//                              type, the route's length (climb + descent), the airways' band, the
//                              grid MORA, then the semicircular rule.
//   ifr_direction_fits_cai() - an altitude follows the semicircular rule (east odd, west even).
// =====================================================================================

#include <atomic>
#include <optional>
#include <string>
#include <vector>

#include "core/nav/airways.hpp"

namespace mx::flightplan
{

inline constexpr double k_ifr_join_nm          = 30.0;   // a direct leg on / off the airways (then twice)
inline constexpr double k_ifr_change_nm        = 10.0;   // a change of airway costs this much
inline constexpr int    k_ifr_max_options      = 3;
inline constexpr double k_ifr_repeat_factor    = 1.6;    // an option's segments cost this much more for the next
inline constexpr double k_ifr_min_difference   = 0.2;    // a new option: 20% of its fixes are new
inline constexpr double k_ifr_max_longer       = 1.3;    // and no more than 30% longer than the first
inline constexpr double k_ifr_max_detour       = 2.0;    // no route longer than twice the straight line
inline constexpr int    k_ifr_low_high_fl      = 180;    // Low IFR: at most FL180; High IFR: at least
inline constexpr const char* k_ifr_style_low  = "Low IFR";
inline constexpr const char* k_ifr_style_high = "High IFR";

// 116 fix2: two ways to build a route, both offered (cards name them)
inline constexpr const char* k_ifr_way_direct  = "Airways + direct";   // SimBrief's way: a long direct leg off (or on) the airways
inline constexpr const char* k_ifr_way_airways = "Airways only";       // on the airways until near the arrival
inline constexpr double k_ifr_direct_part     = 0.35;    // a direct leg: up to 35% of the straight line ...
inline constexpr double k_ifr_direct_min_nm   = 60.0;    // ... between these
inline constexpr double k_ifr_direct_max_nm   = 250.0;
inline constexpr double k_ifr_direct_factor   = 1.15;    // a direct nm costs 15% more than an airway nm
inline constexpr double k_ifr_away_factor     = 2.0;     // flying away from the arrival: twice the extra distance on top
inline constexpr double k_ifr_max_turn_deg    = 120.0;   // a sharper turn at a fix (in mid-route): dropped
inline constexpr double k_ifr_max_away_part   = 0.10;    // legs away from the arrival: at most 10% of the route
inline constexpr double k_ifr_long_part       = 1.4;     // longer than 1.4 x the straight line: marked "long"

enum class ifr_level
{
  low,    // low airways (earth_awy level 1)
  high,   // high airways (level 2)
};

// a SID's exit (or a STAR's entry) fix
struct ifr_gate
{
  std::string procedure;   // "TRUKN2"
  std::string fix;         // "ORRCA"
  double      lat{ 0.0 };
  double      lon{ 0.0 };
};

struct ifr_request
{
  std::string           from;   // the airports' ICAOs and places
  double                from_lat{ 0.0 }, from_lon{ 0.0 };
  std::string           to;
  double                to_lat{ 0.0 }, to_lon{ 0.0 };
  ifr_level             level{ ifr_level::high };
  int                   cruise_fl{ 350 };      // flight level (hundreds of feet)
  std::vector<ifr_gate> sid_exits;             // the departure runway's SIDs
  std::vector<ifr_gate> star_entries;          // the arrival runway's STARs
  // build 117: no STAR onto the airways: the route ends at an approach's first fix (the arrival
  // runway's approaches: procedure = the approach, fix = its initial fix)
  std::vector<ifr_gate> approach_entries;
  bool                  departure_has_sids{ false };   // 116 fix2: any SID at all (for the notes)
  bool                  arrival_has_stars{ false };
};

struct ifr_fix
{
  std::string ident;
  std::string airway;   // the airway flown to it ("" = direct / the SID's exit)
  double      lat{ 0.0 };
  double      lon{ 0.0 };
};

struct ifr_option
{
  std::string          style;        // k_ifr_style_*
  std::string          way;          // 116 fix2: k_ifr_way_*
  bool                 long_route{ false };   // longer than k_ifr_long_part x the straight line
  std::string          route_text;   // "TRUKN2 ORRCA Q120 GALLI ... STAR"; no SID / STAR: "VECTORS" (ATC) there
  std::string          sid;          // "" = none (a direct leg on)
  std::string          star;
  std::string          approach;      // build 117: the route ends at this approach's first fix ("" = none)
  std::string          approach_fix;
  std::vector<ifr_fix> fixes;        // from the first fix on the airways to the last
  double               length_nm{ 0.0 };
  int                  airways{ 0 };   // how many airways it flies
};

enum class ifr_outcome
{
  found,
  no_airways,      // no airway data
  no_way_on,       // no usable airway near the departure (or its SIDs)
  no_way_off,      // ... near the arrival
  no_route,        // on and off, but no way between (at that level)
  stopped,         // Cancel / the time limit before the first route
  only_zigzag,     // 116 fix2: routes found, but each crossed itself, turned back or flew away
};

struct ifr_result
{
  ifr_outcome             outcome{ ifr_outcome::no_airways };
  std::vector<ifr_option> options;
  bool                    departure_has_sids{ false };   // 116 fix2: copied from the request (the notes)
  bool                    arrival_has_stars{ false };
};

// 116 fix2: a route that no one would file: it crosses itself, turns more than k_ifr_max_turn_deg
// at a fix in mid-route, or flies away from the arrival more than k_ifr_max_away_part of it
// (the polyline: the fixes, then the arrival); why it failed in "why" (for the log / tests)
bool ifr_shape_ok_cai(const std::vector<ifr_fix>& fixes, double to_lat, double to_lon, std::string* why = nullptr);

ifr_result make_ifr_routes_cai(const mx::nav::airway_network_cai& network, const ifr_request& request, const std::atomic<bool>* stop = nullptr);

// 116 fix1: the cruise altitude when the plan has none
enum class ifr_plane
{
  piston,
  turboprop,
  jet,
};

inline constexpr int    k_ifr_jet_ft            = 35000;   // the plane type's own level
inline constexpr int    k_ifr_turboprop_ft      = 24000;
inline constexpr int    k_ifr_piston_ft         = 9000;
inline constexpr double k_ifr_descent_nm_per_kft = 3.0;    // the 3:1 rule
inline constexpr double k_ifr_jet_climb_nm_per_kft       = 2.0;
inline constexpr double k_ifr_turboprop_climb_nm_per_kft = 3.0;
inline constexpr double k_ifr_piston_climb_nm_per_kft    = 4.0;
inline constexpr double k_ifr_climb_descent_part = 0.8;    // the climb and descent in 80% of the route
inline constexpr int    k_ifr_low_top_ft        = 17000;   // Low IFR: at most
inline constexpr int    k_ifr_high_floor_ft     = 18000;   // High IFR: at least (FL180)
inline constexpr int    k_ifr_lowest_ft         = 3000;
inline constexpr int    k_ifr_rvsm_top_ft       = 41000;   // the semicircular rule in 1 000 ft steps up to here

struct ifr_cruise_input
{
  ifr_plane          plane{ ifr_plane::piston };
  ifr_level          level{ ifr_level::low };
  double             distance_nm{ 0.0 };
  double             magnetic_course{ 0.0 };   // the straight line's, 0-360
  std::optional<int> terrain_ft;               // the highest grid MORA on the way (nullopt: not known)
};

struct ifr_cruise
{
  int  feet{ 0 };
  int  length_top_ft{ 0 };   // the highest the route's length allows (climb + descent)
  int  terrain_ft{ 0 };      // the grid MORA floor (0: not known)
  bool short_for_high{ false };   // High IFR: the route is too short for FL180 (it asks for it anyway)
};

ifr_cruise ifr_cruise_cai(const ifr_cruise_input& input);
// east (0-179 magnetic): odd thousands; west: even; above FL410 / not whole thousands: not checked (true)
bool ifr_direction_fits_cai(int feet, double magnetic_course);
// the level the menu lists first: jets High; turboprops High on long routes (their length allows FL180)
ifr_level ifr_first_level_cai(ifr_plane plane, double distance_nm);

} // namespace mx::flightplan
