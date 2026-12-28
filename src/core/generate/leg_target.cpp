// =====================================================================================
// core/generate/leg_target.cpp
// Developer: Snagar.Dev
// build 82: see leg_target.hpp.
// =====================================================================================

#include "core/generate/leg_target.hpp"

#include <algorithm>

#include <cctype>
#include <chrono>
#include <cstdint>

#include <fmt/format.h>
#include <fmt/ranges.h>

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

// "an airport", "a road or trail spot" (build 88: the review's notes)
std::string kind_words_cai(place_kind kind)
{
  switch (kind)
  {
    case place_kind::airport:     return "an airport";
    case place_kind::heliport:    return "a heliport";
    case place_kind::helipad:     return "an airport helipad";
    case place_kind::oil_rig:     return "an oil rig";
    case place_kind::hospital:    return "a hospital";
    case place_kind::osm_spot:    return "a road or trail spot";
    case place_kind::start_point: return "the start";
  }
  return "a place";
}

std::string place_short_cai(const place& found)
{
  const std::string label = found.icao.empty() ? found.name : fmt::format("{} {}", found.icao, found.name);
  return fmt::format("{} ({}, {:.0f} nm)", label, place_kind_key_cai(found.kind), found.distance_nm);
}

} // namespace

std::string target_note_cai(const target_result& result)
{
  const std::string why = result.source_errors.empty() ? std::string{} : fmt::format("{}", fmt::join(result.source_errors, "; "));
  if (!result.target)
    return why.empty() ? result.summary : fmt::format("{}. {}", why, result.summary);
  if (!result.fell_back)
    return why.empty() ? std::string{} : fmt::format("{}. Another source answered.", why);
  const std::string used = kind_words_cai(result.target->kind);
  std::string       text = why.empty() ? fmt::format("No {} was found", result.wanted) : why;
  text += fmt::format(". {}{} was used instead.", static_cast<char>(std::toupper(static_cast<unsigned char>(used.front()))), used.substr(1));
  return text;
}

target_result find_leg_target_cai(const leg_step& step, const build_state& state, const place_sources& sources, std::mt19937& rng,
                                  const progress_fn& progress, const cancel_check& cancel, const terrain_fn& terrain, const pad_check_fn& has_pad)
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

  if (!step.order.empty())
    result.wanted = kind_words_cai(step.order.front().kind).substr(kind_words_cai(step.order.front().kind).find(' ') + 1);   // "road or trail spot"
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
      result.target    = start_place_cai(state);
      result.fell_back = &attempt != &step.order.front();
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
    if (state.weights)   // build 93: the route's shape; not near an earlier stop
    {
      query.weights        = state.weights;
      query.turn_side      = state.turn_side;
      query.keep_away_from = state.visited;
      query.keep_away_nm   = step.min_nm * k_keep_away_part;
    }
    if (attempt.kind == place_kind::airport)   // build 94
      query.sizes = state.sizes;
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
        const std::string error_line = fmt::format("{}: {}", source->name_cai(), answer.error);
        if (std::find(result.source_errors.begin(), result.source_errors.end(), error_line) == result.source_errors.end())
          result.source_errors.push_back(error_line);   // build 88: for the review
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
      // 102 fix5: a hospital without a helipad: another one (k_hospital_pad_tries in all; the last is kept)
      if (pick.chosen && attempt.kind == place_kind::hospital && has_pad)
        for (int pad_try = 1; pad_try <= k_hospital_pad_tries; ++pad_try)
        {
          if (has_pad(*pick.chosen))
            break;
          const std::string pad_line = fmt::format("{} \"{}\": no helipad (X-Plane or OpenStreetMap){}", pick.chosen->id, pick.chosen->name,
                                                   pad_try < k_hospital_pad_tries ? ": another hospital" : ": used anyway (the last try)");
          LOG_INFO("generate: helipad: {}", pad_line);
          result.tries.push_back("helipad: " + pad_line);
          if (pad_try == k_hospital_pad_tries)
            break;
          recheck.used_ids.push_back(pick.chosen->id);
          auto other = pick_place_cai(answer.places, recheck, rng);
          if (!other.chosen)
            break;   // no other hospital: this one
          pick = std::move(other);
        }
      if (pick.chosen)
      {
        // build 95: the exact spot is not known: a search marker near it
        if (state.unknown_location && step.role == leg_role::pickup)
        {
          std::string note;
          pick.chosen->search_at = search_marker_at_cai(pick.chosen->lat, pick.chosen->lon, rng, terrain, note);
          LOG_INFO("generate: search marker for \"{}\": {}", pick.chosen->name, note);
          result.tries.push_back("search marker: " + note);
        }
        result.target    = pick.chosen;
        result.fell_back = !step.order.empty() && (&attempt != &step.order.front()) && attempt.kind != step.order.front().kind;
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

std::pair<double, double> search_marker_at_cai(double lat, double lon, std::mt19937& rng, const terrain_fn& terrain, std::string& note)
{
  std::uniform_real_distribution<double> bearing(0.0, 360.0);
  std::uniform_real_distribution<double> away(k_search_marker_min_nm, k_search_marker_max_nm);
  engine::geo_point                      first{ lat, lon };
  for (int attempt = 1; attempt <= k_search_marker_tries; ++attempt)
  {
    const double      heading  = bearing(rng);
    const double      distance = away(rng);
    const auto        point    = engine::destination_cai({ lat, lon }, heading, distance * engine::k_m_per_nm);
    if (attempt == 1)
      first = point;
    if (!terrain)
    {
      note = fmt::format("{:.2f} nm at {:.0f} deg (no terrain check)", distance, heading);
      return { point.lat, point.lon };
    }
    const point_check check = check_point_cai(point.lat, point.lon, terrain);
    if (point_suits_landing_cai(check))
    {
      note = fmt::format("{:.2f} nm at {:.0f} deg ({}, try {})", distance, heading, describe_point_check_cai(check), attempt);
      return { point.lat, point.lon };
    }
  }
  note = fmt::format("no flat, dry point in {} tries: the first one is used", k_search_marker_tries);
  return { first.lat, first.lon };
}

} // namespace mx::generate
