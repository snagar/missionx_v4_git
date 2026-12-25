// =====================================================================================
// core/generate/place_pick.cpp
// Developer: Snagar.Dev
// build 82: see place_pick.hpp.
// =====================================================================================

#include "core/generate/place_pick.hpp"

#include <algorithm>
#include <cmath>

#include <fmt/format.h>

#include "core/engine/geo.hpp"

namespace mx::generate
{

double bearing_gap_deg_cai(double first_deg, double second_deg)
{
  const double gap = std::fmod(std::fabs(first_deg - second_deg), 360.0);
  return gap > 180.0 ? 360.0 - gap : gap;
}

pick_result pick_place_cai(const std::vector<place>& candidates, const place_query& query, std::mt19937& rng)
{
  pick_result result;
  result.candidates = static_cast<int>(candidates.size());

  // step 1: the ring (distance and bearing again from the query's point: sources differ)
  const engine::geo_point from{ query.from_lat, query.from_lon };
  std::vector<place>      in_ring;
  for (const auto& candidate : candidates)
  {
    place measured       = candidate;
    measured.distance_nm = engine::distance_m_cai(from, { candidate.lat, candidate.lon }) / engine::k_m_per_nm;
    measured.bearing_deg = engine::bearing_deg_cai(from, { candidate.lat, candidate.lon });
    if (measured.distance_nm >= query.min_nm && measured.distance_nm <= query.max_nm)
      in_ring.push_back(std::move(measured));
  }
  result.in_ring = static_cast<int>(in_ring.size());
  if (in_ring.empty())
  {
    result.reason = result.candidates == 0 ? "none found" : fmt::format("none in {:.0f}..{:.0f} nm", query.min_nm, query.max_nm);
    return result;
  }

  // step 2: not used before
  std::vector<place> not_used;
  for (const auto& candidate : in_ring)
    if (std::find(query.used_ids.begin(), query.used_ids.end(), candidate.id) == query.used_ids.end())
      not_used.push_back(candidate);
  result.not_used = static_cast<int>(not_used.size());
  if (not_used.empty())
  {
    result.reason = fmt::format("all {} in the ring were used", result.in_ring);
    return result;
  }

  // step 3: not toward the direction to avoid (soft)
  std::vector<place> choices;
  if (query.avoid_bearing_deg)
  {
    for (const auto& candidate : not_used)
      if (bearing_gap_deg_cai(candidate.bearing_deg, *query.avoid_bearing_deg) > query.avoid_half_width_deg)
        choices.push_back(candidate);
    result.not_avoided = static_cast<int>(choices.size());
    if (choices.empty())
    {
      choices              = not_used;
      result.avoid_ignored = true;
    }
  }
  else
  {
    choices            = not_used;
    result.not_avoided = result.not_used;
  }

  // the same order every time before the random pick (sources may return rows in any order)
  std::sort(choices.begin(), choices.end(), [](const place& first, const place& second) { return first.id < second.id; });
  std::uniform_int_distribution<std::size_t> pick_index(0, choices.size() - 1);
  result.chosen = choices[pick_index(rng)];
  return result;
}

std::string describe_pick_cai(const pick_result& pick)
{
  std::string text = fmt::format("{} found, {} in ring, {} not used", pick.candidates, pick.in_ring, pick.not_used);
  if (pick.avoid_ignored)
    text += ", direction rule dropped (nothing else)";
  else if (pick.not_avoided != pick.not_used)
    text += fmt::format(", {} away from the direction to avoid", pick.not_avoided);
  if (pick.chosen)
  {
    const auto& chosen = *pick.chosen;
    text += fmt::format(" -> picked {} \"{}\" ({:.1f} nm, {:.0f} deg)", chosen.icao.empty() ? chosen.id : chosen.icao, chosen.name,
                        chosen.distance_nm, chosen.bearing_deg);
  }
  else
    text += fmt::format(" -> none: {}", pick.reason);
  return text;
}

} // namespace mx::generate
