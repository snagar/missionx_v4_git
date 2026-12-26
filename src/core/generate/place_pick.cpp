// =====================================================================================
// core/generate/place_pick.cpp
// Developer: Snagar.Dev
// build 82: see place_pick.hpp.
// =====================================================================================

#include "core/generate/place_pick.hpp"

#include <algorithm>
#include <array>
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

int route_part_cai(double heading_deg, double bearing_deg, int& side)
{
  side             = 0;
  const double gap = bearing_gap_deg_cai(heading_deg, bearing_deg);
  if (gap <= k_route_straight_half_deg)
    return 0;
  if (gap >= 180.0 - k_route_back_half_deg)
    return 2;
  const double turn = std::fmod(bearing_deg - heading_deg + 540.0, 360.0) - 180.0;   // -180..180, + = right
  side              = turn >= 0.0 ? 1 : -1;
  return 1;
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

  // build 93: step 2b: not near an earlier stop (soft)
  if (query.keep_away_nm > 0.0 && !query.keep_away_from.empty())
  {
    std::vector<place> away;
    for (const auto& candidate : not_used)
    {
      const bool near_one = std::any_of(query.keep_away_from.begin(), query.keep_away_from.end(), [&](const auto& stop) {
        return engine::distance_m_cai({ candidate.lat, candidate.lon }, { stop.first, stop.second }) / engine::k_m_per_nm < query.keep_away_nm;
      });
      if (!near_one)
        away.push_back(candidate);
    }
    result.kept_away = static_cast<int>(away.size());
    if (away.empty())
      result.keep_away_ignored = true;
    else
      not_used = std::move(away);
  }

  // build 94: step 2c: the airport's size, by weight (a size with none gives its share away)
  if (query.sizes && !not_used.empty())
  {
    std::array<std::vector<place>, 3> by_size;
    for (const auto& candidate : not_used)
      by_size[static_cast<std::size_t>(candidate.size.value_or(airport_size::medium))].push_back(candidate);
    const std::array<int, 3> wanted = { query.sizes->small, query.sizes->medium, query.sizes->large };
    std::array<double, 3>    weight{};
    double                   total = 0.0;
    for (std::size_t size = 0; size < 3; ++size)
    {
      weight[size] = by_size[size].empty() ? 0.0 : static_cast<double>(std::max(0, wanted[size]));
      total += weight[size];
    }
    if (total <= 0.0)   // only sizes with weight 0 are there: any of them
      for (std::size_t size = 0; size < 3; ++size)
      {
        weight[size] = by_size[size].empty() ? 0.0 : 1.0;
        total += weight[size];
      }
    std::uniform_real_distribution<double> draw(0.0, total);
    double                                 at     = draw(rng);
    std::size_t                            chosen = 0;
    for (; chosen < 2; ++chosen)
    {
      if (weight[chosen] > 0.0 && at < weight[chosen])
        break;
      at -= weight[chosen];
    }
    if (by_size[chosen].empty())   // rounding at the end: the nearest size that has places
    {
      chosen = 0;
      while (by_size[chosen].empty() && chosen < 2)
        ++chosen;
    }
    result.size = airport_size_text_cai(static_cast<airport_size>(chosen));
    not_used    = std::move(by_size[chosen]);
  }

  // build 93: step 3 (the route's shape): a weighted pick by direction
  if (query.weights && query.avoid_bearing_deg)
  {
    const double heading = std::fmod(*query.avoid_bearing_deg + 180.0, 360.0);   // the way the plane flew in
    // the parts: 0 straight, 1 turn (on the wanted side when one is set), 2 back
    std::array<std::vector<place>, 3> parts;
    std::vector<place>                other_side;
    for (const auto& candidate : not_used)
    {
      int        side = 0;
      const int  part = route_part_cai(heading, candidate.bearing_deg, side);
      if (part == 1 && query.turn_side != 0 && side != query.turn_side)
        other_side.push_back(candidate);
      else
        parts[static_cast<std::size_t>(part)].push_back(candidate);
    }
    if (parts[1].empty())
      parts[1] = std::move(other_side);   // soft: the other side when the wanted one has none
    const std::array<int, 3> wanted = { query.weights->straight, query.weights->turn, query.weights->back };
    std::array<double, 3>    weight{};
    double                   total = 0.0;
    for (std::size_t part = 0; part < 3; ++part)
    {
      weight[part] = parts[part].empty() ? 0.0 : static_cast<double>(std::max(0, wanted[part]));
      total += weight[part];
    }
    if (total <= 0.0)   // only parts with weight 0 have places: any of them, as before
      for (std::size_t part = 0; part < 3; ++part)
      {
        weight[part] = parts[part].empty() ? 0.0 : 1.0;
        total += weight[part];
      }
    std::uniform_real_distribution<double> draw(0.0, total);
    double                                 at   = draw(rng);
    std::size_t                            pick = 0;
    for (; pick < 2; ++pick)
    {
      if (weight[pick] > 0.0 && at < weight[pick])
        break;
      at -= weight[pick];
    }
    while (parts[pick].empty() && pick > 0)   // rounding at the end
      --pick;
    auto& choices = parts[pick];
    std::sort(choices.begin(), choices.end(), [](const place& first, const place& second) { return first.id < second.id; });
    std::uniform_int_distribution<std::size_t> pick_index(0, choices.size() - 1);
    result.chosen      = choices[pick_index(rng)];
    result.not_avoided = static_cast<int>(parts[0].size() + parts[1].size());
    int side           = 0;
    route_part_cai(heading, result.chosen->bearing_deg, side);
    result.turn_side = pick == 1 ? side : 0;
    result.direction = pick == 0 ? "straight" : pick == 2 ? "back" : (side < 0 ? "turn left" : "turn right");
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
  if (pick.keep_away_ignored)
    text += ", all near an earlier stop (rule dropped)";
  else if (pick.kept_away > 0)
    text += fmt::format(", {} away from earlier stops", pick.kept_away);
  if (!pick.size.empty())   // build 94
    text += fmt::format(", size: {}", pick.size);
  if (!pick.direction.empty())
    text += fmt::format(", direction: {}", pick.direction);
  else if (pick.avoid_ignored)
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
