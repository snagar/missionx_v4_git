// =====================================================================================
// core/generate/leg_target.cpp
// Developer: Snagar.Dev
// build 82: see leg_target.hpp.
// =====================================================================================

#include "core/generate/leg_target.hpp"

#include <chrono>
#include <cstdint>

#include <fmt/format.h>

#include "core/engine/geo.hpp"
#include "core/generate/place_pick.hpp"
#include "core/log/log.hpp"

namespace mx::generate
{

namespace
{

place start_place_cai(const build_state& state)
{
  place home;
  home.kind = place_kind::start_point;
  home.id   = "start";
  home.name = state.start_name.empty() ? std::string("Mission start") : state.start_name;
  home.lat  = state.start_lat;
  home.lon  = state.start_lon;
  home.source      = "mission start";
  home.distance_nm = engine::distance_m_cai({ state.lat, state.lon }, { state.start_lat, state.start_lon }) / engine::k_m_per_nm;
  home.bearing_deg = engine::bearing_deg_cai({ state.lat, state.lon }, { state.start_lat, state.start_lon });
  return home;
}

std::string place_short_cai(const place& found)
{
  const std::string label = found.icao.empty() ? found.name : fmt::format("{} {}", found.icao, found.name);
  return fmt::format("{} ({}, {:.0f} nm)", label, place_kind_key_cai(found.kind), found.distance_nm);
}

} // namespace

target_result find_leg_target_cai(const leg_step& step, const build_state& state, const place_sources& sources, std::mt19937& rng,
                                  const progress_fn& progress, const cancel_check& cancel, const terrain_fn& terrain)
{
  const auto    started = std::chrono::steady_clock::now();
  target_result result;
  auto          lmbda_finish = [&](std::string summary) {
    result.summary    = std::move(summary);
    result.elapsed_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    LOG_INFO_AS("lmbda_finish", "generate: leg {} ({}) target: {} in {:.0f} ms", state.leg_index + 1, leg_role_label_cai(step.role),
                result.summary, result.elapsed_ms);
    return result;
  };

  std::optional<double> avoid_bearing;
  if (step.avoid_back && state.came_from_lat && state.came_from_lon)
    avoid_bearing = engine::bearing_deg_cai({ state.lat, state.lon }, { *state.came_from_lat, *state.came_from_lon });

  for (const auto& attempt : step.order)
  {
    if (cancel && cancel())
    {
      result.cancelled = true;
      return lmbda_finish("cancelled");
    }
    if (attempt.kind == place_kind::start_point)
    {
      result.target = start_place_cai(state);
      result.tries.push_back("start_point: always found");
      return lmbda_finish(place_short_cai(*result.target));
    }

    place_query query;
    query.kind              = attempt.kind;
    query.from_lat          = state.lat;
    query.from_lon          = state.lon;
    query.min_nm            = step.min_nm;
    query.max_nm            = step.max_nm * attempt.ring_scale;
    query.avoid_bearing_deg = avoid_bearing;
    query.plane             = state.plane;
    query.used_ids          = state.used_ids;
    query.seed              = static_cast<std::uint32_t>(rng());   // build 83: a road's point, seeded
    query.way_kind          = step.way_kind;                        // build 84: the scenario's roads / trails
    query.way_classes       = step.way_classes;

    bool asked_any = false;
    for (const auto& source : sources)
    {
      if (!source || !source->serves_cai(attempt.kind))
        continue;
      asked_any = true;
      if (progress)
        progress(fmt::format("{}: {}", place_kind_label_cai(attempt.kind), source->name_cai()));
      LOG_TRACE(generate, "generate: asking {} for {}", source->name_cai(), describe_query_cai(query));
      const source_result answer = source->find_cai(query, cancel);
      if (answer.cancelled)
      {
        result.cancelled = true;
        return lmbda_finish("cancelled");
      }
      if (!answer.error.empty())
      {
        const std::string line = fmt::format("{} via {}: error \"{}\" ({:.0f} ms)", place_kind_key_cai(attempt.kind), source->name_cai(),
                                             answer.error, answer.elapsed_ms);
        LOG_WARN("generate: {}", line);
        result.tries.push_back(line);
        continue;
      }
      pick_result pick = pick_place_cai(answer.places, query, rng);
      const std::string line =
        fmt::format("{} via {}: asked [{}]: {} ({:.0f} ms)", place_kind_key_cai(attempt.kind), source->name_cai(), answer.asked,
                    describe_pick_cai(pick), answer.elapsed_ms);
      LOG_INFO("generate: {}", line);
      result.tries.push_back(line);

      // build 83: a landing spot from OSM must be flat and dry; another one when it is not
      const bool check_terrain = step.landing_spot && attempt.kind == place_kind::osm_spot && static_cast<bool>(terrain);
      place_query recheck = query;
      for (int spot_check = 1; check_terrain && pick.chosen && spot_check <= k_max_spot_checks; ++spot_check)
      {
        if (cancel && cancel())
        {
          result.cancelled = true;
          return lmbda_finish("cancelled");
        }
        if (progress)
          progress(fmt::format("{}: checking the terrain ({} of {})", place_kind_label_cai(attempt.kind), spot_check, k_max_spot_checks));
        const point_check check = check_point_cai(pick.chosen->lat, pick.chosen->lon, terrain);
        const bool        suits = point_suits_landing_cai(check);
        const std::string check_line = fmt::format("{} \"{}\": {} -> {}", pick.chosen->id, pick.chosen->name, describe_point_check_cai(check), suits ? "ok" : "not a landing spot");
        LOG_INFO("generate: terrain: {}", check_line);
        result.tries.push_back("terrain: " + check_line);
        if (suits)
          break;
        recheck.used_ids.push_back(pick.chosen->id);
        pick = pick_place_cai(answer.places, recheck, rng);
        if (spot_check == k_max_spot_checks)
          pick.chosen.reset();   // too many tries on this answer: the next source or kind
      }
      if (pick.chosen)
      {
        result.target = pick.chosen;
        return lmbda_finish(place_short_cai(*result.target));
      }
    }
    if (!asked_any)
    {
      const std::string line = fmt::format("{}: no source has it yet", place_kind_key_cai(attempt.kind));
      LOG_TRACE(generate, "generate: {}", line);
      result.tries.push_back(line);
    }
  }
  return lmbda_finish(fmt::format("nothing found after {} tries", result.tries.size()));
}

} // namespace mx::generate
