// =====================================================================================
// core/generate/generated_session.cpp
// Developer: Snagar.Dev
// build 85: see generated_session.hpp.
// =====================================================================================

#include "core/generate/generated_session.hpp"

#include "core/generate/place_pick.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <ctime>
#include <fstream>
#include <random>
#include <sstream>
#include <system_error>

#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include "core/engine/geo.hpp"
#include "core/log/log.hpp"
#include "core/mission/io/mission_io.hpp"
#include "core/mission/io/paths.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::generate
{

namespace
{

inline constexpr std::uint32_t k_leg_seed_step = 7919;   // each leg's own seed: the mission's seed + index x this
inline constexpr const char*   k_old_random_prefix = "../random/";   // build 89: written as "{random}/" in a pack copy
inline constexpr std::uint32_t k_reroll_seed_step = 104729;   // build 88: a rebuild / "Try again" draws again
inline constexpr std::uint32_t k_landings_seed_step = 15485863;   // build 94: the landings draw: the mission's seed + this

std::string stamp_now_cai()
{
  const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
  std::tm           local{};
#if defined(_WIN32)
  localtime_s(&local, &now);
#else
  localtime_r(&now, &local);
#endif
  return fmt::format("{:04}{:02}{:02}_{:02}{:02}{:02}", local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min, local.tm_sec);
}

nlohmann::json place_to_json_cai(const place& item)
{
  nlohmann::json out = { { "kind", place_kind_key_cai(item.kind) }, { "id", item.id },   { "name", item.name },
                         { "icao", item.icao },                     { "lat", item.lat }, { "lon", item.lon },
                         { "detail", item.detail },                 { "source", item.source } };
  if (item.way_bearing_deg)
    out["way_bearing_deg"] = *item.way_bearing_deg;
  if (item.search_at)   // build 95
    out["search_at"] = { item.search_at->first, item.search_at->second };
  return out;
}

place place_from_json_cai(const nlohmann::json& in)
{
  place item;
  if (!in.is_object())
    return item;
  item.kind   = place_kind_from_key_cai(in.value("kind", std::string("airport"))).value_or(place_kind::airport);
  item.id     = in.value("id", std::string{});
  item.name   = in.value("name", std::string{});
  item.icao   = in.value("icao", std::string{});
  item.lat    = in.value("lat", 0.0);
  item.lon    = in.value("lon", 0.0);
  item.detail = in.value("detail", std::string{});
  item.source = in.value("source", std::string{});
  if (in.contains("way_bearing_deg") && in["way_bearing_deg"].is_number())
    item.way_bearing_deg = in["way_bearing_deg"].get<double>();
  if (in.contains("search_at") && in["search_at"].is_array() && in["search_at"].size() == 2 && in["search_at"][0].is_number() &&
      in["search_at"][1].is_number())   // build 95
    item.search_at = std::make_pair(in["search_at"][0].get<double>(), in["search_at"][1].get<double>());
  return item;
}

std::string plane_text_cai(std::optional<db::plane_category> category)
{
  return category ? std::string(db::plane_category_text_cai(*category)) : std::string{};
}

double distance_nm_cai(double from_lat, double from_lon, double to_lat, double to_lon)
{
  return engine::distance_m_cai({ from_lat, from_lon }, { to_lat, to_lon }) / engine::k_m_per_nm;
}

} // namespace

const char* legs_plan_key_cai(legs_plan plan)
{
  switch (plan)
  {
    case legs_plan::full:       return "full";
    case legs_plan::on_the_way: return "on_the_way";
    case legs_plan::after_each: return "after_each";
  }
  return "full";
}

std::optional<legs_plan> legs_plan_from_key_cai(std::string_view key)
{
  for (const legs_plan plan : { legs_plan::full, legs_plan::on_the_way, legs_plan::after_each })
    if (key == legs_plan_key_cai(plan))
      return plan;
  return std::nullopt;
}

// --- generate.json --------------------------------------------------------------------

// 102 fix10: the choices as JSON (generate.json, and the settings: the last Generate's choices)
static nlohmann::json choices_to_json_plain_cai(const generate_choices& choices)
{
  return { { "type", mission_type_key_cai(choices.type) },
            { "scenario_id", choices.scenario_id },
            { "ga_landings", choices.ga_landings },
            { "ga_max_leg_nm", choices.ga_max_leg_nm },
            { "ga_min_leg_nm", choices.ga_min_leg_nm },   // build 89
            { "call_min_nm", choices.call_min_nm },
            { "call_max_nm", choices.call_max_nm },
            { "plane_type", choices.plane_type },
            { "legs", legs_plan_key_cai(choices.legs) },
            { "reveal_one_at_a_time", choices.reveal_one_at_a_time },
            { "seed", choices.seed },
            { "route_shape", route_shape_key_cai(choices.shape) },   // build 93
            { "ga_landings_random", choices.ga_landings_random },     // build 94
            { "unknown_location", choices.unknown_location },         // build 95
            { "route_weights", { choices.custom_weights.straight, choices.custom_weights.turn, choices.custom_weights.back } } };
}

// build 110: the resolved Advanced settings (kept in generate.json for a checkpoint)
namespace
{
void put_start_values_cai(nlohmann::json& out, const generate_choices& choices)
{
  if (choices.start_time)
    out["start_time"] = { { "day_of_year", choices.start_time->day_of_year }, { "hour", choices.start_time->hour }, { "minute", choices.start_time->minute } };
  if (choices.payload_kg)
    out["payload_kg"] = *choices.payload_kg;
  if (choices.fuel_kg)
    out["fuel_kg"] = *choices.fuel_kg;
  if (choices.weather)   // 114
  {
    nlohmann::json values = nlohmann::json::object();
    for (const auto& [name, value] : choices.weather->values)
      values[name] = value;
    out["weather"] = { { "name", choices.weather->name }, { "change_mode", choices.weather->change_mode }, { "values", values } };
  }
}

void read_start_values_cai(const nlohmann::json& in, generate_choices& choices)
{
  if (const auto time = in.find("start_time"); time != in.end() && time->is_object())
  {
    mission::mission_info::start_time_info info;
    info.day_of_year   = std::clamp(time->value("day_of_year", 172), 1, 365);
    info.hour          = std::clamp(time->value("hour", 10), 0, 23);
    info.minute        = std::clamp(time->value("minute", 0), 0, 59);
    choices.start_time = info;
  }
  if (const auto kg = in.find("payload_kg"); kg != in.end() && kg->is_number())
    choices.payload_kg = std::max(0.0, kg->get<double>());
  if (const auto kg = in.find("fuel_kg"); kg != in.end() && kg->is_number())
    choices.fuel_kg = std::max(0.0, kg->get<double>());
  if (const auto wx = in.find("weather"); wx != in.end() && wx->is_object())   // 114
  {
    mission::mission_info::weather_info weather;
    weather.name        = wx->value("name", std::string{});
    weather.change_mode = std::clamp(wx->value("change_mode", 3), 0, 6);
    if (const auto values = wx->find("values"); values != wx->end() && values->is_object())
      for (const auto& [name, value] : values->items())
        if (value.is_string())
          weather.values.emplace_back(name, value.get<std::string>());
    choices.weather = std::move(weather);
  }
}
} // namespace

nlohmann::json choices_to_json_cai(const generate_choices& choices)
{
  auto out = choices_to_json_plain_cai(choices);
  put_start_values_cai(out, choices);
  return out;
}

generate_choices choices_from_json_cai(const nlohmann::json& in)
{
  generate_choices choices;
  if (!in.is_object())
    return choices;
  read_start_values_cai(in, choices);   // build 110
  choices.type         = mission_type_from_key_cai(in.value("type", std::string("medevac"))).value_or(mission_type::medevac);
  choices.scenario_id  = in.value("scenario_id", std::string(k_scenario_any));
  choices.ga_landings   = in.value("ga_landings", in.value("cargo_legs", k_ga_default_landings));
  choices.ga_max_leg_nm = in.value("ga_max_leg_nm", k_ga_default_max_leg_nm);
  // build 89: older plans: the shortest leg was two thirds of the longest
  choices.ga_min_leg_nm = in.value("ga_min_leg_nm", choices.ga_max_leg_nm * k_ga_shortest_leg_part);
  choices.call_min_nm   = in.value("call_min_nm", k_medevac_pickup_min_nm);
  choices.call_max_nm   = in.value("call_max_nm", k_medevac_pickup_max_nm);
  choices.plane_type   = in.value("plane_type", std::string{});
  choices.legs         = legs_plan_from_key_cai(in.value("legs", std::string("full"))).value_or(legs_plan::full);
  choices.reveal_one_at_a_time = in.value("reveal_one_at_a_time", false);
  choices.seed         = in.value("seed", static_cast<std::uint32_t>(0));
  choices.ga_landings_random = in.value("ga_landings_random", false);   // build 94: older plans: as set
  choices.unknown_location   = in.value("unknown_location", false);     // build 95
  // build 93: older plans: wander
  choices.shape = route_shape_from_key_cai(in.value("route_shape", std::string(route_shape_key_cai(k_default_route_shape)))).value_or(k_default_route_shape);
  if (in.contains("route_weights") && in["route_weights"].is_array() && in["route_weights"].size() == 3)
  {
    const auto& weights            = in["route_weights"];
    choices.custom_weights.straight = weights[0].is_number_integer() ? weights[0].get<int>() : choices.custom_weights.straight;
    choices.custom_weights.turn     = weights[1].is_number_integer() ? weights[1].get<int>() : choices.custom_weights.turn;
    choices.custom_weights.back     = weights[2].is_number_integer() ? weights[2].get<int>() : choices.custom_weights.back;
  }
  return choices;
}

std::string plan_to_json_cai(const generate_plan& plan)
{
  nlohmann::json targets = nlohmann::json::array();
  for (const auto& target : plan.targets)
    targets.push_back(place_to_json_cai(target));
  nlohmann::json doc     = {
    { "format", k_generate_plan_format },
    { "mission_id", plan.mission_id },
    { "choices", choices_to_json_cai(plan.choices) },
    { "start", place_to_json_cai(plan.start) },
    { "air_start", plan.air_start },
    { "leg_count", plan.leg_count },
    { "next_step", plan.next_step },
    { "skipped", plan.skipped },
    { "calls", plan.calls },
    { "targets", targets },
    { "used_ids", plan.used_ids },
    { "scenario_ids", plan.scenario_ids },
    { "target_steps", plan.target_steps },   // build 88
    { "notes", plan.notes },
    { "skipped_steps", plan.skipped_steps },
    { "reroll", plan.reroll },
  };
  return doc.dump(1);
}

std::optional<generate_plan> plan_from_json_cai(std::string_view text, std::string& error)
{
  error.clear();
  const nlohmann::json doc = nlohmann::json::parse(text.begin(), text.end(), nullptr, false);
  if (doc.is_discarded() || !doc.is_object())
  {
    error = "not JSON";
    return std::nullopt;
  }
  if (doc.value("format", 0) != k_generate_plan_format)
  {
    error = fmt::format("format {} (this build reads {})", doc.value("format", 0), k_generate_plan_format);
    return std::nullopt;
  }
  generate_plan plan;
  plan.mission_id = doc.value("mission_id", std::string{});
  if (doc.contains("choices") && doc["choices"].is_object())
    plan.choices = choices_from_json_cai(doc["choices"]);
  if (doc.contains("start"))
    plan.start = place_from_json_cai(doc["start"]);
  plan.air_start = doc.value("air_start", false);
  plan.leg_count = std::max(1, doc.value("leg_count", 1));
  plan.calls     = std::max(1, doc.value("calls", 1));
  if (doc.contains("targets") && doc["targets"].is_array())
    for (const auto& target : doc["targets"])
      plan.targets.push_back(place_from_json_cai(target));
  auto lmbda_strings = [&doc](const char* key, std::vector<std::string>& out) {
    if (doc.contains(key) && doc[key].is_array())
      for (const auto& item : doc[key])
        if (item.is_string())
          out.push_back(item.get<std::string>());
  };
  lmbda_strings("used_ids", plan.used_ids);
  lmbda_strings("scenario_ids", plan.scenario_ids);
  lmbda_strings("skipped", plan.skipped);
  lmbda_strings("notes", plan.notes);   // build 88
  auto lmbda_ints = [&doc](const char* key, std::vector<int>& out) {
    if (doc.contains(key) && doc[key].is_array())
      for (const auto& item : doc[key])
        if (item.is_number_integer())
          out.push_back(item.get<int>());
  };
  lmbda_ints("target_steps", plan.target_steps);
  lmbda_ints("skipped_steps", plan.skipped_steps);
  plan.reroll = doc.value("reroll", static_cast<std::uint32_t>(0));
  plan.notes.resize(plan.targets.size());   // older plans: no notes
  plan.next_step = std::clamp(doc.value("next_step", static_cast<int>(plan.targets.size())), 0, plan.leg_count);
  return plan;
}

// --- the session ------------------------------------------------------------------------

generated_session_cai::generated_session_cai(place_sources sources, util::status_board_cai& board, terrain_fn terrain, std::filesystem::path output_folder)
  : m_service(std::move(sources), board, std::move(terrain)), m_output_folder(std::move(output_folder)), m_board(board)
{
}

const char* leg_choice_label_cai(leg_choice choice)
{
  switch (choice)
  {
    case leg_choice::use_found:    return "Use it";
    case leg_choice::try_again:    return "Try again";
    case leg_choice::try_farther:  return "Try farther";
    case leg_choice::skip_call:    return "Skip this call";
    case leg_choice::back_to_base: return "Back to base";
    case leg_choice::end_here:     return "End here";
  }
  return "End here";
}

generated_session_cai::~generated_session_cai() = default;

bool generated_session_cai::begin_cai(const generate_choices& choices, const place& start, bool air_start)
{
  if (m_service.state_cai() == next_leg_state::running)
    return false;
  clear_cai();
  m_plan         = generate_plan{};
  m_plan.choices = choices;
  if (m_plan.choices.seed == 0)
    m_plan.choices.seed = std::random_device{}();
  m_plan.start      = start;
  m_plan.start.kind = place_kind::start_point;
  if (m_plan.start.id.empty())
    m_plan.start.id = "start";
  m_plan.air_start  = air_start;
  m_plan.mission_id = fmt::format("generated_{}_{}", mission_type_key_cai(choices.type), stamp_now_cai());

  // how many steps: Medevac: calls x (pick-up, hospital) + back to base; Cargo: the deliveries
  const recipe used = recipe_for_cai(choices.type);
  std::string  story;
  if (choices.type == mission_type::medevac)
  {
    std::mt19937    rng(m_plan.choices.seed);
    const scenario* first = m_data != nullptr ? pick_scenario_cai(*m_data, choices.scenario_id, plane_text_cai(plane_category_cai()), rng) : nullptr;
    if (first != nullptr)
    {
      std::uniform_int_distribution<int> pick_calls(first->min_calls, first->max_calls);
      m_plan.calls = pick_calls(rng);
      m_plan.scenario_ids.push_back(first->id);
      story = fmt::format("{}: {}", first->title, first->story);
    }
    m_plan.leg_count = m_plan.calls * 2 + 1;
  }
  else
  {
    // v3's GA screen: "Flight area: 41 to 62. You will have up to 4 landing locations."
    // build 94: the landings: drawn by weight for the plane, or as set (within the plane's range)
    const auto landings = ga_landings_range_cai(plane_category_cai());
    if (choices.ga_landings_random)
      m_plan.choices.ga_landings = draw_landings_cai(landings, m_plan.choices.seed + k_landings_seed_step);
    m_plan.choices.ga_landings = std::clamp(m_plan.choices.ga_landings, landings.lowest, landings.highest);
    m_plan.leg_count  = m_plan.choices.ga_landings;
    LOG_INFO("generate: {} landings ({}, {}..{})", m_plan.leg_count, choices.ga_landings_random ? "drawn" : "as set", landings.lowest, landings.highest);
    const auto ring   = ga_leg_range_cai(leg_step{}, choices.ga_min_leg_nm, choices.ga_max_leg_nm, ga_highest_leg_nm_cai(plane_category_cai()));   // build 89
    story             = fmt::format("Flight area: {:.0f} to {:.0f} nm per leg. You will have up to {} landing locations. Discover the airfields around you!",
                                    ring.min_nm, ring.max_nm, m_plan.leg_count);
  }
  if (air_start)
    story += " You start in the air: the first leg begins as you fly.";

  m_mission          = new_generated_mission_cai(used, m_plan.start, story);
  // build 110: the Advanced settings (the start time, payload and fuel)
  m_mission->info.start_time = m_plan.choices.start_time;
  m_mission->start.payload_kg = m_plan.choices.payload_kg;
  m_mission->start.fuel_kg    = m_plan.choices.fuel_kg;
  m_mission->info.weather     = m_plan.choices.weather;   // 114
  m_mission->info.id = m_plan.mission_id;
  // 102 fix2: the Generate choice, written in the mission (its saved copy keeps it)
  if (choices.reveal_one_at_a_time)
    m_mission->flight_plan.legs_shown = mission::k_legs_shown_one_by_one;
  m_mission_file     = m_output_folder / k_generated_mission_file;   // fix4: one slot, replaced by each Generate
  LOG_INFO("generate: new {} mission {}: {} steps, legs {}{}, seed {}, from {} {:.5f},{:.5f}{}", mission_type_key_cai(choices.type), m_plan.mission_id,
           m_plan.leg_count, legs_plan_key_cai(choices.legs), choices.reveal_one_at_a_time ? " (revealed one at a time)" : "", m_plan.choices.seed,
           m_plan.start.name, start.lat, start.lon, air_start ? " (in the air)" : "");
  if (choices.type == mission_type::medevac)   // build 89: the pilot's range
    LOG_INFO("generate: the calls {:.0f} to {:.0f} nm away", choices.call_min_nm, choices.call_max_nm);
  else
    LOG_INFO("generate: legs of {:.0f} to {:.0f} nm", choices.ga_min_leg_nm, choices.ga_max_leg_nm);
  m_phase = generate_phase::building_first;
  request_step_cai(0);
  return true;
}

std::optional<db::plane_category> generated_session_cai::plane_category_cai() const
{
  // the mission type decides (Medevac: helicopters; GA: props); the pilot's opt-in "airports for
  // my plane" (GA) wins when set; Medevac stays helicopters
  const recipe used = recipe_for_cai(m_plan.choices.type);
  if (m_plan.choices.type != mission_type::medevac && !m_plan.choices.plane_type.empty())
    if (const auto chosen = db::plane_category_from_text_cai(m_plan.choices.plane_type))
      return chosen;
  return used.plane;
}

place generated_session_cai::last_place_cai() const
{
  return m_plan.targets.empty() ? m_plan.start : m_plan.targets.back();
}

leg_step generated_session_cai::step_for_cai(int step_index)
{
  const recipe used = recipe_for_cai(m_plan.choices.type);
  leg_step     step = used.step_for_leg_cai(step_index, m_plan.leg_count);
  m_building_scenario = nullptr;
  if (m_home_now)
  {
    // build 88: "Back to base" on the deck: the way home now (an air start: below)
    step       = leg_step{};
    step.role  = leg_role::return_home;
    step.order = { { place_kind::start_point } };
  }
  if (m_plan.choices.type == mission_type::ga_explore)
    step = ga_leg_range_cai(step, m_plan.choices.ga_min_leg_nm, m_plan.choices.ga_max_leg_nm, ga_highest_leg_nm_cai(plane_category_cai()));   // build 89: the pilot's range
  if (step.role == leg_role::pickup)
  {
    // build 89: the pilot's distance to the calls
    const double highest = std::clamp(m_plan.choices.call_max_nm, k_medevac_call_lowest_nm + k_range_min_gap_nm, k_medevac_call_highest_nm);
    step.max_nm          = highest;
    step.min_nm          = std::clamp(m_plan.choices.call_min_nm, 0.0, highest - k_range_min_gap_nm);
  }
  if (step.role == leg_role::pickup && m_data != nullptr)
  {
    // Medevac: each call's scenario (the full plan: all at Generate; dynamic: in flight)
    const auto call = static_cast<std::size_t>(step_index / 2);
    while (call >= m_plan.scenario_ids.size())
    {
      std::mt19937 rng(m_plan.choices.seed + static_cast<std::uint32_t>(step_index) * k_leg_seed_step + 1u);
      const auto*  chosen = pick_scenario_cai(*m_data, m_plan.choices.scenario_id, plane_text_cai(plane_category_cai()), rng);
      if (chosen == nullptr)
        break;
      m_plan.scenario_ids.push_back(chosen->id);
    }
    if (call < m_plan.scenario_ids.size())
      for (const auto& candidate : m_data->scenarios)
        if (candidate.id == m_plan.scenario_ids[call])
          m_building_scenario = &candidate;
    if (m_building_scenario != nullptr)
      apply_scenario_cai(step, *m_building_scenario, *m_data);
  }
  // build 86: an air start has no "back to start": a heliport or an airport near the start
  if (step.role == leg_role::return_home && m_plan.air_start)
  {
    const bool helicopter = plane_category_cai() == db::plane_category::helos;
    step.min_nm           = 0.0;
    step.max_nm           = k_air_return_max_nm;
    step.order.clear();
    if (helicopter)
      step.order.push_back({ place_kind::heliport });
    step.order.push_back({ place_kind::airport });
  }
  // build 88: "Try farther" on the deck
  if (m_farther_scale > 1.0 && step_index == m_offer_step)
    step.max_nm *= m_farther_scale;
  return step;
}

void generated_session_cai::request_step_cai(int step_index)
{
  next_leg_request request;
  request.step = step_for_cai(step_index);
  // the leg starts where the last one ended (an air start's way home: looked for around the start)
  const bool  home_from_start = request.step.role == leg_role::return_home && m_plan.air_start;
  const place from            = home_from_start ? m_plan.start : last_place_cai();
  request.state.lat           = from.lat;
  request.state.lon           = from.lon;
  if (!m_plan.targets.empty() && !home_from_start)
  {
    const place before          = m_plan.targets.size() >= 2 ? m_plan.targets[m_plan.targets.size() - 2] : m_plan.start;
    request.state.came_from_lat = before.lat;
    request.state.came_from_lon = before.lon;
  }
  request.state.start_lat  = m_plan.start.lat;
  request.state.start_lon  = m_plan.start.lon;
  request.state.start_name = m_plan.start.name;
  request.state.plane      = plane_category_cai();
  request.state.leg_index  = static_cast<int>(m_plan.targets.size());
  request.state.leg_count  = m_plan.leg_count;
  request.state.used_ids   = m_plan.used_ids;
  // build 95: Medevac: the exact spot of a call is not known (a search marker near it)
  request.state.unknown_location = m_plan.choices.type == mission_type::medevac && m_plan.choices.unknown_location;
  // build 93: GA explore: the route's shape, and not near an earlier stop
  if (m_plan.choices.type == mission_type::ga_explore)
  {
    request.state.weights = route_weights_for_cai(m_plan.choices.shape, m_plan.choices.custom_weights);
    request.state.sizes   = airport_size_weights_cai(plane_category_cai());   // build 94
    if (m_plan.choices.shape == route_shape::loop)
      request.state.turn_side = loop_turn_side_cai(m_plan.start, m_plan.targets);
    // the loop's last leg may come back near the start
    const bool loop_last = m_plan.choices.shape == route_shape::loop && static_cast<int>(m_plan.targets.size()) + 1 >= m_plan.leg_count;
    if (!loop_last)
      request.state.visited.emplace_back(m_plan.start.lat, m_plan.start.lon);
    for (const auto& target : m_plan.targets)
      request.state.visited.emplace_back(target.lat, target.lon);
  }
  // build 88: a rebuild / "Try again" draws again
  request.seed = m_plan.choices.seed + static_cast<std::uint32_t>(step_index) * k_leg_seed_step + m_plan.reroll * k_reroll_seed_step;
  if (m_service.start_cai(request))
    m_building_step = step_index;
}

void generated_session_cai::add_leg_cai(leg_role role, const place& target, int step_index, std::string note, const airport_features& features)
{
  if (m_runner == nullptr)
    m_snapshots.push_back(*m_mission);   // build 88: for "Build again from this leg"
  const auto   plane     = plane_category_cai();
  const int    leg_index = static_cast<int>(m_plan.targets.size());
  leg_build_input input;
  input.role          = role;
  input.target        = target;
  input.leg_index     = leg_index;
  input.helicopter    = !plane || *plane == db::plane_category::helos;
  input.scenario_used = role == leg_role::pickup ? m_building_scenario : nullptr;
  input.data          = m_data;
  input.seed          = m_plan.choices.seed + static_cast<std::uint32_t>(leg_index) * k_leg_seed_step + 2u;
  input.features      = &features;   // build 89
  // build 92: a ramp to park at (the last leg's ramp is where the mission finishes)
  map::ramp_wish wish;
  wish.category       = plane;
  wish.use            = map::default_ramp_use_cai(plane);
  input.park_wish     = wish;
  input.object_exists = m_object_exists;   // 102 fix7
  built_leg built     = build_leg_cai(input);
  // 101 fix1: a hospital without a known helipad: in the leg's note and on the status bar
  if (!built.land_warning.empty())
  {
    note += (note.empty() ? "" : " ") + built.land_warning;
    m_board.warn_cai(fmt::format("Leg {}: {}", leg_index + 1, built.land_warning));
  }
  // build 89: the scene moved aside or left out: in the leg's note (the review) and on the status bar
  if (!built.scene_note.empty())
  {
    note += (note.empty() ? "" : " ") + std::string(1, static_cast<char>(std::toupper(static_cast<unsigned char>(built.scene_note.front())))) +
            built.scene_note.substr(1) + ".";
    if (built.leg.instances.empty())
      m_board.warn_cai(fmt::format("Leg {}: {}", leg_index + 1, built.scene_note));
  }
  // the full plan, "Reveal one leg at a time": each leg hidden (and out of the GPS) until it starts
  if (m_plan.choices.legs == legs_plan::full && m_plan.choices.reveal_one_at_a_time && leg_index > 0)
    built.leg.hidden = true;

  m_plan.targets.push_back(target);
  m_plan.target_steps.push_back(step_index);
  m_plan.notes.push_back(std::move(note));
  if (target.kind != place_kind::start_point)
    m_plan.used_ids.push_back(target.id);
  // build 96: the pause after the leg is in the mission file (any start reads it)
  {
    mission::leg_wait wait;
    wait.sec  = role == leg_role::pickup ? k_pickup_countdown_sec : k_leg_countdown_sec;
    wait.text = role == leg_role::pickup ? "Loading the patient" : role == leg_role::hospital ? "Handing over the patient" : "Getting ready for the next leg";
    built.leg.wait_after = wait;
  }
  if (m_runner != nullptr)
    m_runner->append_leg_cai(built.leg, built.messages, built.triggers, built.objects);
  add_built_leg_cai(*m_mission, std::move(built));
}

void generated_session_cai::skip_step_cai(int step_index, const leg_step& step, const std::string& why)
{
  std::string line;
  if (step.role == leg_role::return_home)
    line = fmt::format("The flight ends at the last leg: no place to land near the start ({}).", why);
  else if (step.role == leg_role::pickup)
    line = fmt::format("Call {} skipped: no pick-up place ({}).", step_index / 2 + 1, why);
  else
    line = fmt::format("Leg {} ({}) skipped: {}.", m_plan.targets.size() + 1, leg_role_label_cai(step.role), why);
  LOG_WARN("generate: {}", line);
  m_plan.skipped.push_back(line);
  m_plan.skipped_steps.push_back(step_index);
  // a Medevac call is skipped whole (its hospital needs the pick-up)
  m_plan.next_step = step.role == leg_role::pickup ? step_index + 2 : step_index + 1;
}

void generated_session_cai::finish_building_cai()
{
  m_plan.next_step = m_plan.leg_count;
  if (m_runner != nullptr)
    m_runner->set_more_legs_coming_cai(false);
}

void generated_session_cai::take_result_cai()
{
  const next_leg_state state = m_service.state_cai();
  if (state == next_leg_state::idle || state == next_leg_state::running)
    return;
  auto       result     = m_service.take_result_cai();
  const int  step_index = m_building_step;
  m_building_step       = -1;
  const bool first      = m_phase == generate_phase::building_first;

  if (state == next_leg_state::cancelled || !result)
  {
    LOG_INFO("generate: building cancelled (step {})", step_index + 1);
    if (first)
    {
      m_phase   = generate_phase::idle;
      m_failure = "Cancelled.";
      m_mission.reset();
      return;
    }
    finish_building_cai();   // no more legs: the mission ends after the one being flown
    save_cai();
    return;
  }

  const leg_step    step = step_for_cai(step_index);
  const std::string note = target_note_cai(*result);
  // build 88: in flight (dynamic plans): no place, or not the place wanted: the deck asks
  if (!first && m_runner != nullptr && (!(state == next_leg_state::ready && result->target) || result->fell_back || !result->source_errors.empty()) &&
      step.role != leg_role::return_home)
  {
    offer_cai(step_index, step, std::move(*result));
    save_cai();
    return;
  }
  m_home_now      = false;
  m_farther_scale = 1.0;
  if (state == next_leg_state::ready && result->target)
  {
    if (!note.empty())
      warn_note_cai(static_cast<int>(m_plan.targets.size()) + 1, step, note);
    add_leg_cai(step.role, *result->target, step_index, note, result->features);
    m_plan.next_step = step.role == leg_role::return_home ? m_plan.leg_count : step_index + 1;
  }
  else
    skip_step_cai(step_index, step, note.empty() ? result->summary : note);

  if (!m_plan.more_steps_cai())
    finish_building_cai();
  if (first)
  {
    // the full plan: every leg now; dynamic: until the first leg is there
    const bool keep_building = m_plan.more_steps_cai() && (m_plan.choices.legs == legs_plan::full || m_plan.targets.empty());
    if (keep_building)
    {
      request_step_cai(m_plan.next_step);
      return;
    }
    // only "back to base" (every other leg skipped) is not a mission
    const bool nothing = std::all_of(m_plan.targets.begin(), m_plan.targets.end(), [](const place& target) { return target.kind == place_kind::start_point; });
    if (nothing)
    {
      m_phase   = generate_phase::failed;
      m_failure = m_plan.skipped.empty() ? std::string("No place was found for the mission.") : m_plan.skipped.front();
      LOG_WARN("generate: {}", m_failure);
      m_mission.reset();
      return;
    }
    m_phase = generate_phase::ready;
  }
  save_cai();
}

void generated_session_cai::update_cai(engine::mission_runner_cai* runner)
{
  take_result_cai();
  if (m_phase != generate_phase::flying)
    return;
  if (runner == nullptr || runner != m_runner)
  {
    // the flight ended or another mission is flown: stop building for this one
    if (m_service.state_cai() == next_leg_state::running)
      m_service.cancel_cai();
    m_runner = nullptr;
    m_phase  = generate_phase::idle;
    return;
  }
  if (runner->is_finished_cai() || m_building_step >= 0 || m_offer || !m_plan.more_steps_cai() || m_plan.choices.legs == legs_plan::full)
    return;

  // dynamic: the next leg follows the last one built: build it when the pilot flies that one
  const bool  leg_done = runner->waiting_for_leg_cai();
  const auto* active   = runner->active_leg_cai();
  const int   built    = static_cast<int>(m_plan.targets.size());
  if (!leg_done && (active == nullptr || built == 0 || active->id != leg_id_for_index_cai(built - 1)))
    return;
  double distance_nm = 0.0;
  double length_nm   = 0.0;
  if (!leg_done)
  {
    const place& target = m_plan.targets.back();
    const place  from   = built >= 2 ? m_plan.targets[static_cast<std::size_t>(built - 2)] : m_plan.start;
    const auto   plane  = runner->sim_cai().plane_cai();
    distance_nm         = distance_nm_cai(plane.lat, plane.lon, target.lat, target.lon);
    length_nm           = distance_nm_cai(from.lat, from.lon, target.lat, target.lon);
  }
  const next_leg_mode mode = m_plan.choices.legs == legs_plan::after_each ? next_leg_mode::after_done : next_leg_mode::prefetch;
  if (should_build_next_leg_cai(mode, distance_nm, length_nm, leg_done))
  {
    LOG_INFO("generate: building step {} of {} ({}: {:.1f} nm to the target)", m_plan.next_step + 1, m_plan.leg_count,
             leg_done ? "the leg is done" : "on the way", distance_nm);
    request_step_cai(m_plan.next_step);
  }
}

void generated_session_cai::flight_started_cai(engine::mission_runner_cai& runner)
{
  m_snapshots.clear();   // build 88: no rebuild in flight (the deck's choices instead)
  m_runner = &runner;
  // build 88: a countdown after each leg (loading the patient ...)
  runner.leg_countdown = [this, followed = &runner](const std::string& leg_id) {
    return m_runner == followed ? countdown_after_cai(leg_id) : engine::mission_runner_cai::countdown_ask{};
  };
  m_phase  = generate_phase::flying;
  runner.set_more_legs_coming_cai(m_plan.more_steps_cai());
  LOG_INFO("generate: flying {}: {} legs built, {}", m_plan.mission_id, m_plan.targets.size(),
           m_plan.more_steps_cai() ? "more on the way" : "all of them");
}

bool generated_session_cai::resume_cai(const std::filesystem::path& mission_file, engine::mission_runner_cai& runner)
{
  const auto    plan_file = std::filesystem::path(mission_file).replace_extension(k_generate_plan_extension);
  std::ifstream input(plan_file, std::ios::binary);
  if (!input)
    return false;
  std::ostringstream text;
  text << input.rdbuf();
  std::string error;
  auto        plan = plan_from_json_cai(text.str(), error);
  if (!plan)
  {
    LOG_WARN("generate: {} cannot be read: {}", util::to_utf8_cai(plan_file), error);
    return false;
  }
  if (m_service.state_cai() == next_leg_state::running)
    m_service.cancel_cai();
  m_service.wait_cai(2.0);
  m_service.take_result_cai();
  m_plan          = std::move(*plan);
  m_mission       = runner.mission_cai();
  m_mission_file  = mission_file;
  m_building_step = -1;
  m_failure.clear();
  LOG_INFO("generate: follows {} again (its plan read: a checkpoint, or a start from the Missions list)", m_plan.mission_id);
  flight_started_cai(runner);
  return true;
}

std::filesystem::path generated_session_cai::save_as_pack_cai(const std::filesystem::path& missions_folder, std::string& error) const
{
  error.clear();
  if (!m_mission)
  {
    error = "There is no generated mission.";
    return {};
  }
  // a folder of its own that is not there yet: <mission id>, <mission id>_2, ...
  std::error_code       fs_error;
  std::filesystem::path folder = missions_folder / util::from_utf8_cai(m_plan.mission_id);
  for (int number = 2; std::filesystem::exists(folder, fs_error); ++number)
    folder = missions_folder / util::from_utf8_cai(fmt::format("{}_{}", m_plan.mission_id, number));
  const auto file = mission::io::pack_mission_file_cai(folder);   // <pack>/mission/<pack>.json
  std::filesystem::create_directories(file.parent_path(), fs_error);
  // build 89: the random pack's objects by "{random}/..." (found wherever the pack is moved)
  mission::mission copy = *m_mission;
  for (auto& object : copy.objects)
    if (object.file.rfind(k_old_random_prefix, 0) == 0)
      object.file = std::string(mission::io::k_random_folder_token) + object.file.substr(std::string_view(k_old_random_prefix).size());
  const auto report = mission::io::save_mission_cai(copy, file);
  if (fs_error || report.has_errors())
  {
    error = fmt::format("Could not write {}", util::to_utf8_cai(file));
    return {};
  }
  // build 96: the plan next to it: Generate follows the pack's flight from any start (legs made on the way)
  {
    std::ofstream plan_out(std::filesystem::path(file).replace_extension(k_generate_plan_extension), std::ios::binary);
    plan_out << plan_to_json_cai(m_plan);
  }
  LOG_INFO("generate: {} saved as a mission pack: {} (with its plan)", m_plan.mission_id, util::to_utf8_cai(file));
  return file;
}

void generated_session_cai::cancel_cai()
{
  m_service.cancel_cai();
}

void generated_session_cai::end_now_cai()
{
  m_offer.reset();
  m_held_target.reset();
  if (m_service.state_cai() == next_leg_state::running)
    m_service.cancel_cai();
  m_plan.next_step = m_plan.leg_count;
  if (m_runner != nullptr)
  {
    // build 92: after the last leg (choosing the finish) "End now" is a success
    LOG_INFO("generate: {}: the pilot ended it now{}", m_plan.mission_id, m_runner->choosing_finish_cai() ? " (after the last leg: a success)" : "");
    m_runner->end_now_cai();
  }
  save_cai();
}

void generated_session_cai::clear_cai()
{
  if (m_service.state_cai() == next_leg_state::running)
  {
    m_service.cancel_cai();
    m_service.wait_cai(2.0);
  }
  m_service.take_result_cai();
  m_phase             = generate_phase::idle;
  m_plan              = generate_plan{};
  m_mission.reset();
  m_mission_file.clear();
  m_runner            = nullptr;
  m_building_step     = -1;
  m_building_scenario = nullptr;
  m_failure.clear();
  m_snapshots.clear();
  m_offer.reset();
  m_offer_step = -1;
  m_held_target.reset();
  m_held_note.clear();
  m_farther_scale = 1.0;
  m_home_now      = false;
}

std::string generated_session_cai::waiting_text_cai() const
{
  if (m_runner == nullptr || !m_runner->waiting_for_leg_cai() || m_service.state_cai() != next_leg_state::running)
    return {};
  const char* what = m_plan.choices.type == mission_type::medevac ? "Getting your next call" : "Getting your next airport";
  return fmt::format("{}... {:.0f} s", what, m_service.running_sec_cai());
}

std::string generated_session_cai::building_text_cai() const
{
  if (m_phase != generate_phase::building_first)
    return {};
  return fmt::format("Building leg {} of about {} ... {:.0f} s", m_plan.targets.size() + 1, m_plan.leg_count, m_service.running_sec_cai());
}

engine::mission_runner_cai::countdown_ask generated_session_cai::countdown_after_cai(const std::string& leg_id) const
{
  int leg_index = -1;
  for (int index = 0; index < static_cast<int>(m_plan.targets.size()); ++index)
    if (leg_id_for_index_cai(index) == leg_id)
      leg_index = index;
  if (leg_index < 0)
    return {};
  const int    step_index = leg_index < static_cast<int>(m_plan.target_steps.size()) ? m_plan.target_steps[static_cast<std::size_t>(leg_index)] : leg_index;
  const recipe used       = recipe_for_cai(m_plan.choices.type);
  const auto   role       = used.step_for_leg_cai(step_index, m_plan.leg_count).role;
  if (role == leg_role::pickup)
    return { k_pickup_countdown_sec, "Loading the patient" };
  if (role == leg_role::hospital)
    return { k_leg_countdown_sec, "Handing over the patient" };
  return { k_leg_countdown_sec, "Getting ready for the next leg" };
}

// build 88: the status bar: one clear warning when a leg's place is not the one wanted
void generated_session_cai::warn_note_cai(int leg_number, const leg_step& step, const std::string& note)
{
  const std::string line = fmt::format("Leg {} ({}): {}", leg_number, leg_role_label_cai(step.role), note);
  LOG_WARN("generate: {}", line);
  m_board.warn_cai(line);
}

void generated_session_cai::offer_cai(int step_index, const leg_step& step, target_result result)
{
  leg_choice_offer offer;
  const std::string note  = target_note_cai(result);
  const char*       label = leg_role_label_cai(step.role);
  if (result.target)
  {
    offer.text    = fmt::format("Next leg ({}): {} Fly to {}?", label, note, result.target->name);
    m_held_target   = result.target;
    m_held_note     = note;
    m_held_features = result.features;
    offer.options.push_back(leg_choice::use_found);
  }
  else
    offer.text = fmt::format("No place was found for the next leg ({}). {}", label, note);
  offer.options.push_back(leg_choice::try_again);
  if (step.role != leg_role::hospital && m_farther_scale * k_farther_scale_step <= k_farther_scale_max)
    offer.options.push_back(leg_choice::try_farther);   // a hospital is the nearest one: farther does not help
  const bool another_call = step.role == leg_role::pickup && step_index + 2 < m_plan.leg_count - (m_plan.leg_count % 2 == 1 ? 1 : 0);
  if (another_call)
    offer.options.push_back(leg_choice::skip_call);
  if (!m_plan.targets.empty() && step.role != leg_role::return_home)
    offer.options.push_back(leg_choice::back_to_base);
  offer.options.push_back(leg_choice::end_here);
  LOG_WARN("generate: the pilot is asked: {}", offer.text);
  m_board.warn_cai(offer.text);
  m_offer      = std::move(offer);
  m_offer_step = step_index;
}

void generated_session_cai::choose_cai(leg_choice choice)
{
  if (!m_offer)
    return;
  const int      step_index = m_offer_step;
  const leg_step step       = step_for_cai(step_index);
  LOG_INFO("generate: the pilot chose \"{}\" for step {} ({})", leg_choice_label_cai(choice), step_index + 1, leg_role_label_cai(step.role));
  m_offer.reset();
  switch (choice)
  {
    case leg_choice::use_found:
      if (m_held_target)
      {
        add_leg_cai(step.role, *m_held_target, step_index, m_held_note, m_held_features);
        m_plan.next_step = step_index + 1;
      }
      break;
    case leg_choice::try_farther:
      m_farther_scale = std::min(k_farther_scale_max, m_farther_scale * k_farther_scale_step);
      [[fallthrough]];
    case leg_choice::try_again:
      ++m_plan.reroll;
      m_held_target.reset();
      request_step_cai(step_index);
      return;
    case leg_choice::skip_call:
      skip_step_cai(step_index, step, "skipped by the pilot");
      break;
    case leg_choice::back_to_base:
      m_home_now        = true;
      m_farther_scale   = 1.0;
      m_held_target.reset();
      request_step_cai(m_plan.leg_count - 1);
      return;
    case leg_choice::end_here:
      m_held_target.reset();
      end_now_cai();
      return;
  }
  m_held_target.reset();
  m_held_note.clear();
  m_farther_scale = 1.0;
  if (!m_plan.more_steps_cai())
    finish_building_cai();
  save_cai();
}

bool generated_session_cai::rebuild_from_cai(int leg_index)
{
  if (!can_rebuild_cai() || leg_index < 0 || leg_index >= static_cast<int>(m_plan.targets.size()) ||
      leg_index >= static_cast<int>(m_snapshots.size()) || leg_index >= static_cast<int>(m_plan.target_steps.size()))
    return false;
  const int step_index = m_plan.target_steps[static_cast<std::size_t>(leg_index)];
  LOG_INFO("generate: building again from leg {} (step {}) of {}", leg_index + 1, step_index + 1, m_plan.mission_id);
  // back to the mission before that leg
  m_mission = m_snapshots[static_cast<std::size_t>(leg_index)];
  m_snapshots.resize(static_cast<std::size_t>(leg_index));
  m_plan.targets.resize(static_cast<std::size_t>(leg_index));
  m_plan.target_steps.resize(static_cast<std::size_t>(leg_index));
  m_plan.notes.resize(static_cast<std::size_t>(leg_index));
  for (std::size_t line = m_plan.skipped_steps.size(); line-- > 0;)
    if (m_plan.skipped_steps[line] >= step_index && line < m_plan.skipped.size())
    {
      m_plan.skipped.erase(m_plan.skipped.begin() + static_cast<std::ptrdiff_t>(line));
      m_plan.skipped_steps.erase(m_plan.skipped_steps.begin() + static_cast<std::ptrdiff_t>(line));
    }
  m_plan.used_ids.clear();
  for (const auto& target : m_plan.targets)
    if (target.kind != place_kind::start_point)
      m_plan.used_ids.push_back(target.id);
  // Medevac: the calls from here draw their scenario again
  const auto calls_kept = static_cast<std::size_t>(step_index / 2);
  if (m_plan.choices.type == mission_type::medevac && m_plan.scenario_ids.size() > calls_kept && calls_kept > 0)
    m_plan.scenario_ids.resize(calls_kept);
  ++m_plan.reroll;
  m_plan.next_step = step_index;
  m_failure.clear();
  m_phase = generate_phase::building_first;
  request_step_cai(step_index);
  return true;
}

void generated_session_cai::save_cai()
{
  if (!m_mission || m_mission_file.empty())
    return;
  std::error_code error;
  std::filesystem::create_directories(m_mission_file.parent_path(), error);
  const auto report = mission::io::save_mission_cai(*m_mission, m_mission_file);
  if (report.has_errors())
    LOG_WARN("generate: the mission could not be saved to {}", util::to_utf8_cai(m_mission_file));
  std::ofstream plan_out(std::filesystem::path(m_mission_file).replace_extension(k_generate_plan_extension), std::ios::binary | std::ios::trunc);
  plan_out << plan_to_json_cai(m_plan);
  if (!plan_out)
    LOG_WARN("generate: the plan could not be saved next to {}", util::to_utf8_cai(m_mission_file));
  LOG_TRACE(generate, "generate: saved {} ({} legs, step {} of {})", util::to_utf8_cai(m_mission_file), m_plan.targets.size(), m_plan.next_step,
            m_plan.leg_count);
}

int loop_turn_side_cai(const place& start, const std::vector<place>& targets)
{
  // the way in to each stop, and the way on from it: the first turn's side
  std::vector<place> stops;
  stops.push_back(start);
  stops.insert(stops.end(), targets.begin(), targets.end());
  for (std::size_t index = 1; index + 1 < stops.size(); ++index)
  {
    const double heading = engine::bearing_deg_cai({ stops[index - 1].lat, stops[index - 1].lon }, { stops[index].lat, stops[index].lon });
    const double onward  = engine::bearing_deg_cai({ stops[index].lat, stops[index].lon }, { stops[index + 1].lat, stops[index + 1].lon });
    int          side    = 0;
    if (route_part_cai(heading, onward, side) == 1)
      return side;
  }
  return 0;
}

// build 92 ---------------------------------------------------------------------------------

bool can_end_now_cai(const generated_session_cai* session, const engine::mission_runner_cai* runner)
{
  if (runner == nullptr || runner->state_cai() != engine::run_state::running)
    return false;
  return (session != nullptr && session->follows_cai(runner)) || mission_is_generated_cai(runner->mission_cai());
}

void end_now_cai(generated_session_cai* session, engine::mission_runner_cai* runner)
{
  if (session != nullptr && session->follows_cai(runner))
    session->end_now_cai();
  else if (runner != nullptr)
  {
    LOG_INFO("generate: {}: the pilot ended it now{}", runner->mission_cai().info.id, runner->choosing_finish_cai() ? " (after the last leg: a success)" : "");
    runner->end_now_cai();
  }
}

} // namespace mx::generate
