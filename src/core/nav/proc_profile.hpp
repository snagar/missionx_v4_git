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
proc_profile          build_profile_cai(const airport_procedures& ap, const procedure& p, const proc_path& path);

} // namespace mx::nav
