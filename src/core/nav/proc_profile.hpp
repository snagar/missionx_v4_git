#pragma once
// =====================================================================================
// core/nav/proc_profile.hpp
// Developer: Snagar.Dev
//
// Role:
//   Build 53: the side view of a procedure (the plate's profile): the fixes along the
//   route with their distance from the start and their altitude limit, the final approach
//   fix, the missed approach point and the glide path. Built from the drawn route
//   (proc_path), so the distances match the map. Holds, open legs and the missed approach
//   are not part of it (the plate says "Missed approach" at the end).
//
// Functions:
//   build_profile_cai() - the points of a route.
//   profile_altitude_cai() - the one altitude a limit draws at (between: the lower one).
// =====================================================================================

#include <optional>
#include <string>
#include <vector>

#include "core/nav/proc_path.hpp"

namespace mx::nav
{

inline constexpr int k_default_tch_ft = 50;   // threshold crossing height when the data has none

struct profile_point
{
  std::string           ident;
  double                dist_nm{ 0.0 };    // from the start of the route
  std::optional<double> alt_ft;            // the limit drawn here
  std::string           alt_text;          // "3000+", "FL120/8000", ...
  bool                  faf{ false };
  bool                  map{ false };
  bool                  runway{ false };
};

struct proc_profile
{
  std::vector<profile_point> points;
  double                     total_nm{ 0.0 };
  std::optional<double>      glide_deg;        // approaches with a vertical angle (3.00)
  std::optional<int>         threshold_ft;     // the runway threshold elevation (approaches)
  bool                       has_missed{ false };
};

std::optional<double> profile_altitude_cai(const proc_leg& leg);

// build 68: the approach's rate of descent table (as on a plate's bottom): for each ground
// speed the vertical speed on the glide path and the time from the FAF to the MAP.
inline constexpr int k_descent_speeds_kt[] = { 90, 100, 120, 140, 160 };
struct descent_row
{
  int gs_kt{ 0 };
  int fpm{ 0 };       // feet per minute, rounded to 10
  int seconds{ 0 };   // FAF to MAP (0 = no FAF / MAP distance)
};
std::vector<descent_row> descent_table_cai(double glide_deg, double faf_to_map_nm);
// the FAF to MAP distance on the profile (none without both)
std::optional<double> faf_to_map_nm_cai(const proc_profile& prof);
proc_profile          build_profile_cai(const airport_procedures& ap, const procedure& p, const proc_path& path);

} // namespace mx::nav
