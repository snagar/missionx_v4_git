// =====================================================================================
// core/generate/generated_session.cpp
// Developer: Snagar.Dev
// build 85: see generated_session.hpp.
// =====================================================================================

#include "core/generate/generated_session.hpp"

#include <algorithm>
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

std::string plan_to_json_cai(const generate_plan& plan)
{
  nlohmann::json targets = nlohmann::json::array();
  for (const auto& target : plan.targets)
    targets.push_back(place_to_json_cai(target));
  const auto&    choices = plan.choices;
  nlohmann::json doc     = {
    { "format", k_generate_plan_format },
    { "mission_id", plan.mission_id },
    { "choices",
          { { "type", mission_type_key_cai(choices.type) },
            { "scenario_id", choices.scenario_id },
            { "ga_landings", choices.ga_landings },
            { "ga_max_leg_nm", choices.ga_max_leg_nm },
            { "plane_type", choices.plane_type },
            { "legs", legs_plan_key_cai(choices.legs) },
            { "reveal_one_at_a_time", choices.reveal_one_at_a_time },
            { "seed", choices.seed } } },
    { "start", place_to_json_cai(plan.start) },
    { "air_start", plan.air_start },
    { "leg_count", plan.leg_count },
    { "next_step", plan.next_step },
    { "skipped", plan.skipped },
    { "calls", plan.calls },
    { "targets", targets },
    { "used_ids", plan.used_ids },
    { "scenario_ids", plan.scenario_ids },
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
  {
    const auto& in       = doc["choices"];
    auto&       choices  = plan.choices;
    choices.type         = mission_type_from_key_cai(in.value("type", std::string("medevac"))).value_or(mission_type::medevac);
    choices.scenario_id  = in.value("scenario_id", std::string(k_scenario_any));
    choices.ga_landings   = in.value("ga_landings", in.value("cargo_legs", k_ga_default_landings));
    choices.ga_max_leg_nm = in.value("ga_max_leg_nm", k_ga_default_max_leg_nm);
    choices.plane_type   = in.value("plane_type", std::string{});
    choices.legs         = legs_plan_from_key_cai(in.value("legs", std::string("full"))).value_or(legs_plan::full);
    choices.reveal_one_at_a_time = in.value("reveal_one_at_a_time", false);
    choices.seed         = in.value("seed", static_cast<std::uint32_t>(0));
  }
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
  plan.next_step = std::clamp(doc.value("next_step", static_cast<int>(plan.targets.size())), 0, plan.leg_count);
  return plan;
}

// --- the session ------------------------------------------------------------------------

generated_session_cai::generated_session_cai(place_sources sources, util::status_board_cai& board, terrain_fn terrain, std::filesystem::path output_folder)
  : m_service(std::move(sources), board, std::move(terrain)), m_output_folder(std::move(output_folder))
{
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
    m_plan.leg_count  = std::clamp(choices.ga_landings, k_ga_min_landings, k_ga_max_landings);
    const auto ring   = ga_leg_ring_cai(leg_step{}, choices.ga_max_leg_nm);
    story             = fmt::format("Flight area: {:.0f} to {:.0f} nm per leg. You will have up to {} landing locations. Discover the airfields around you!",
                                    ring.min_nm, ring.max_nm, m_plan.leg_count);
  }
  if (air_start)
    story += " You start in the air: the first leg begins as you fly.";

  m_mission          = new_generated_mission_cai(used, m_plan.start, story);
  m_mission->info.id = m_plan.mission_id;
  m_mission_file     = m_output_folder / k_generated_mission_file;   // fix4: one slot, replaced by each Generate
  LOG_INFO("generate: new {} mission {}: {} steps, legs {}{}, seed {}, from {} {:.5f},{:.5f}{}", mission_type_key_cai(choices.type), m_plan.mission_id,
           m_plan.leg_count, legs_plan_key_cai(choices.legs), choices.reveal_one_at_a_time ? " (revealed one at a time)" : "", m_plan.choices.seed,
           m_plan.start.name, start.lat, start.lon, air_start ? " (in the air)" : "");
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
  if (m_plan.choices.type == mission_type::ga_explore)
    step = ga_leg_ring_cai(step, m_plan.choices.ga_max_leg_nm);   // the pilot's longest leg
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
  request.seed             = m_plan.choices.seed + static_cast<std::uint32_t>(step_index) * k_leg_seed_step;
  if (m_service.start_cai(request))
    m_building_step = step_index;
}

void generated_session_cai::add_leg_cai(leg_role role, const place& target)
{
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
  built_leg built     = build_leg_cai(input);
  // the full plan, "Reveal one leg at a time": each leg hidden (and out of the GPS) until it starts
  if (m_plan.choices.legs == legs_plan::full && m_plan.choices.reveal_one_at_a_time && leg_index > 0)
    built.leg.hidden = true;

  m_plan.targets.push_back(target);
  if (target.kind != place_kind::start_point)
    m_plan.used_ids.push_back(target.id);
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

  const leg_step step = step_for_cai(step_index);
  if (state == next_leg_state::ready && result->target)
  {
    add_leg_cai(step.role, *result->target);
    m_plan.next_step = step_index + 1;
  }
  else
    skip_step_cai(step_index, step, result->summary);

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
  if (runner->is_finished_cai() || m_building_step >= 0 || !m_plan.more_steps_cai() || m_plan.choices.legs == legs_plan::full)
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
  m_runner = &runner;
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
  LOG_INFO("generate: resumed {} from its checkpoint", m_plan.mission_id);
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
  const auto report = mission::io::save_mission_cai(*m_mission, file);
  if (fs_error || report.has_errors())
  {
    error = fmt::format("Could not write {}", util::to_utf8_cai(file));
    return {};
  }
  LOG_INFO("generate: {} saved as a mission pack: {}", m_plan.mission_id, util::to_utf8_cai(file));
  return file;
}

void generated_session_cai::cancel_cai()
{
  m_service.cancel_cai();
}

void generated_session_cai::end_now_cai()
{
  if (m_service.state_cai() == next_leg_state::running)
    m_service.cancel_cai();
  m_plan.next_step = m_plan.leg_count;
  if (m_runner != nullptr)
  {
    LOG_INFO("generate: {}: the pilot ended it now", m_plan.mission_id);
    m_runner->end_early_cai();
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

} // namespace mx::generate
