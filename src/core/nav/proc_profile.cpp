// =====================================================================================
// core/nav/proc_profile.cpp
// Developer: Snagar.Dev
//
// Role:
//   The procedure profile (see proc_profile.hpp).
// =====================================================================================

#include "core/nav/proc_profile.hpp"

#include <cmath>

namespace mx::nav
{

std::optional<double> profile_altitude_cai(const proc_leg& leg)
{
  if (!leg.alt1)
    return std::nullopt;
  if (leg.alt == alt_rule::between && leg.alt2)
    return static_cast<double>(leg.alt2->feet);
  return static_cast<double>(leg.alt1->feet);
}

proc_profile build_profile_cai(const airport_procedures& ap, const procedure& p, const proc_path& path)
{
  proc_profile out;
  double       dist = 0.0;
  for (const auto& seg : path.segments)
  {
    if (seg.missed)
    {
      out.has_missed = true;
      continue;
    }
    if (seg.hold || seg.open)
      continue;   // a hold / an open leg has no place on the line (its length is the plane's)
    for (std::size_t i = 1; i < seg.points.size(); ++i)
      dist += mx::engine::distance_m_cai(seg.points[i - 1], seg.points[i]) / mx::engine::k_m_per_nm;
    const auto& leg = seg.transition->legs[seg.leg_index];
    if (leg.fix.empty())
      continue;
    // the same fix twice in a row (a transition ends where the next part starts): once
    if (!out.points.empty() && out.points.back().ident == leg.fix.ident && std::abs(out.points.back().dist_nm - dist) < 0.05)
    {
      auto& last = out.points.back();
      if (!last.alt_ft)
      {
        last.alt_ft   = profile_altitude_cai(leg);
        last.alt_text = altitude_text_cai(leg);
      }
      last.faf = last.faf || leg.is_faf();
      last.map = last.map || leg.is_map();
      continue;
    }
    profile_point pt;
    pt.ident    = leg.fix.ident;
    pt.dist_nm  = dist;
    pt.alt_ft   = profile_altitude_cai(leg);
    pt.alt_text = altitude_text_cai(leg);
    pt.faf      = leg.is_faf();
    pt.map      = leg.is_map();
    pt.runway   = leg.fix.section == 'P' && leg.fix.subsection == 'G';
    if (leg.vertical_angle_deg && *leg.vertical_angle_deg != 0.0 && !out.glide_deg)
      out.glide_deg = std::abs(*leg.vertical_angle_deg);
    out.points.push_back(std::move(pt));
  }
  out.total_nm = dist;
  if (p.kind == proc_kind::approach)
    if (const auto* rw = ap.cifp.runway_cai(runway_of_approach_cai(p.ident)))
    {
      out.threshold_ft = rw->threshold_elev_ft;
      // the runway point with no altitude: the threshold crossing height
      for (auto& pt : out.points)
        if (pt.runway && !pt.alt_ft)
          pt.alt_ft = static_cast<double>(rw->threshold_elev_ft + k_default_tch_ft);
    }
  return out;
}

std::vector<descent_row> descent_table_cai(double glide_deg, double faf_to_map_nm)
{
  std::vector<descent_row> out;
  if (glide_deg <= 0.0)
    return out;
  constexpr double k_ft_per_nm = 6076.12;
  const double     tan_a       = std::tan(glide_deg * 3.14159265358979323846 / 180.0);
  for (const int gs : k_descent_speeds_kt)
  {
    descent_row r;
    r.gs_kt   = gs;
    r.fpm     = static_cast<int>(std::lround(gs * k_ft_per_nm / 60.0 * tan_a / 10.0)) * 10;
    r.seconds = faf_to_map_nm > 0.0 ? static_cast<int>(std::lround(faf_to_map_nm / gs * 3600.0)) : 0;
    out.push_back(r);
  }
  return out;
}

std::optional<double> faf_to_map_nm_cai(const proc_profile& prof)
{
  std::optional<double> faf, map;
  for (const auto& p : prof.points)
  {
    if (p.faf && !faf)
      faf = p.dist_nm;
    if (p.map && !map)
      map = p.dist_nm;
  }
  if (!faf || !map || *map <= *faf)
    return std::nullopt;
  return *map - *faf;
}

} // namespace mx::nav
