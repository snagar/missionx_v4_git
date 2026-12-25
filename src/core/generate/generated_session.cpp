// =====================================================================================
// core/generate/generated_session.cpp
// Developer: Snagar.Dev
// build 85: see generated_session.hpp.
// =====================================================================================

#include "core/generate/generated_session.hpp"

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

double distance_nm_cai(double from_lat, double from_lon, double to_lat, double to_lon)
{
  return engine::distance_m_cai({ from_lat, from_lon }, { to_lat, to_lon }) / engine::k_m_per_nm;
}

} // namespace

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
            { "cargo_legs", choices.cargo_legs },
            { "plane_type", choices.plane_type },
            { "next_leg", next_leg_mode_key_cai(choices.mode) },
            { "show_next_leg", choices.show_next_leg },
            { "seed", choices.seed } } },
    { "start", place_to_json_cai(plan.start) },
    { "leg_count", plan.leg_count },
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
    choices.cargo_legs   = in.value("cargo_legs", 3);
    choices.plane_type   = in.value("plane_type", std::string{});
    choices.mode         = next_leg_mode_from_key_cai(in.value("next_leg", std::string("prefetch"))).value_or(next_leg_mode::prefetch);
    choices.show_next_leg = in.value("show_next_leg", true);
    choices.seed         = in.value("seed", static_cast<std::uint32_t>(0));
  }
  if (doc.contains("start"))
    plan.start = place_from_json_cai(doc["start"]);
  plan.leg_count = std::max(1, doc.value("leg_count", 1));
  plan.calls     = std::max(1, doc.value("calls", 1));
  if (doc.contains("targets") && doc["targets"].is_array())
    for (const auto& target : doc["targets"])
      plan.targets.push_back(place_from_json_cai(target));
  for (const char* key : { "used_ids", "scenario_ids" })
    if (doc.contains(key) && doc[key].is_array())
      for (const auto& item : doc[key])
        if (item.is_string())
          (std::string_view(key) == "used_ids" ? plan.used_ids : plan.scenario_ids).push_back(item.get<std::string>());
  return plan;
}

// --- the session ------------------------------------------------------------------------

generated_session_cai::generated_session_cai(place_sources sources, util::status_board_cai& board, terrain_fn terrain, std::filesystem::path saves_folder)
  : m_service(std::move(sources), board, std::move(terrain)), m_saves_folder(std::move(saves_folder))
{
}

generated_session_cai::~generated_session_cai() = default;

bool generated_session_cai::begin_cai(const generate_choices& choices, const place& start)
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
  m_plan.mission_id = fmt::format("generated_{}_{}", mission_type_key_cai(choices.type), stamp_now_cai());

  // how many legs: Medevac: calls x (pick-up, hospital) + back to base; Cargo: the deliveries
  const recipe used = recipe_for_cai(choices.type);
  std::string  story;
  if (choices.type == mission_type::medevac)
  {
    std::mt19937    rng(m_plan.choices.seed);
    const scenario* first = m_data != nullptr ? pick_scenario_cai(*m_data, choices.scenario_id, choices.plane_type, rng) : nullptr;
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
    m_plan.leg_count = std::clamp(choices.cargo_legs, k_cargo_min_legs, k_cargo_max_legs);
    story            = fmt::format("Cargo flights: {} deliveries, the next airport given as you go.", m_plan.leg_count);
  }

  m_mission         = new_generated_mission_cai(used, m_plan.start, story);
  m_mission->info.id = m_plan.mission_id;
  m_mission_file    = m_saves_folder / k_generated_folder / m_plan.mission_id / "mission.json";
  LOG_INFO("generate: new {} mission {}: {} legs, seed {}, from {:.5f},{:.5f}, next leg: {}{}", mission_type_key_cai(choices.type), m_plan.mission_id,
           m_plan.leg_count, m_plan.choices.seed, start.lat, start.lon, next_leg_mode_key_cai(choices.mode),
           choices.show_next_leg ? "" : ", the next leg hidden until it starts");
  m_phase = generate_phase::building_first;
  request_leg_cai(0);
  return true;
}

place generated_session_cai::from_place_cai(int leg_index) const
{
  if (leg_index <= 0 || m_plan.targets.empty())
    return m_plan.start;
  const auto index = static_cast<std::size_t>(std::min<int>(leg_index - 1, static_cast<int>(m_plan.targets.size()) - 1));
  return m_plan.targets[index];
}

leg_step generated_session_cai::step_for_cai(int leg_index)
{
  const recipe used = recipe_for_cai(m_plan.choices.type);
  leg_step     step = used.step_for_leg_cai(leg_index, m_plan.leg_count);
  m_building_scenario = nullptr;
  if (step.role == leg_role::pickup && m_data != nullptr)
  {
    // Medevac: each call's scenario, chosen in flight (the first one at Generate)
    const auto call = static_cast<std::size_t>(leg_index / 2);
    if (call >= m_plan.scenario_ids.size())
    {
      std::mt19937 rng(m_plan.choices.seed + static_cast<std::uint32_t>(leg_index) * k_leg_seed_step + 1u);
      if (const auto* chosen = pick_scenario_cai(*m_data, m_plan.choices.scenario_id, m_plan.choices.plane_type, rng))
        m_plan.scenario_ids.push_back(chosen->id);
    }
    if (call < m_plan.scenario_ids.size())
      for (const auto& candidate : m_data->scenarios)
        if (candidate.id == m_plan.scenario_ids[call])
          m_building_scenario = &candidate;
    if (m_building_scenario != nullptr)
      apply_scenario_cai(step, *m_building_scenario, *m_data);
  }
  return step;
}

void generated_session_cai::request_leg_cai(int leg_index)
{
  const recipe     used = recipe_for_cai(m_plan.choices.type);
  next_leg_request request;
  request.step               = step_for_cai(leg_index);
  const place from           = from_place_cai(leg_index);
  request.state.lat          = from.lat;
  request.state.lon          = from.lon;
  if (leg_index >= 1)
  {
    const place before          = from_place_cai(leg_index - 1);
    request.state.came_from_lat = before.lat;
    request.state.came_from_lon = before.lon;
  }
  request.state.start_lat  = m_plan.start.lat;
  request.state.start_lon  = m_plan.start.lon;
  request.state.start_name = m_plan.start.name;
  request.state.plane      = used.plane ? used.plane : db::plane_category_from_text_cai(m_plan.choices.plane_type);
  request.state.leg_index  = leg_index;
  request.state.leg_count  = m_plan.leg_count;
  request.state.used_ids   = m_plan.used_ids;
  request.seed             = m_plan.choices.seed + static_cast<std::uint32_t>(leg_index) * k_leg_seed_step;
  if (m_service.start_cai(request))
    m_building_index = leg_index;
}

void generated_session_cai::take_result_cai()
{
  const next_leg_state state = m_service.state_cai();
  if (state == next_leg_state::idle || state == next_leg_state::running)
    return;
  auto       result     = m_service.take_result_cai();
  const int  leg_index  = m_building_index;
  m_building_index      = -1;
  const bool first      = m_phase == generate_phase::building_first;

  if (state == next_leg_state::cancelled || !result)
  {
    LOG_INFO("generate: leg {} cancelled", leg_index + 1);
    if (first)
    {
      m_phase   = generate_phase::idle;
      m_failure = "Cancelled.";
      m_mission.reset();
    }
    else
    {
      // no more legs: the mission ends after the one being flown
      m_plan.leg_count = static_cast<int>(m_plan.targets.size());
      if (m_runner != nullptr)
        m_runner->set_more_legs_coming_cai(false);
      save_cai();
    }
    return;
  }

  place    target;
  leg_role role = step_for_cai(leg_index).role;
  if (state == next_leg_state::ready && result->target)
    target = *result->target;
  else if (first)
  {
    m_phase   = generate_phase::failed;
    m_failure = fmt::format("No place was found for the first leg ({}).", result->summary);
    LOG_WARN("generate: {}", m_failure);
    m_mission.reset();
    return;
  }
  else
  {
    // nothing for this leg: back to base, and that is the last leg
    LOG_WARN("generate: leg {}: {}; the mission ends back at the start", leg_index + 1, result->summary);
    target             = m_plan.start;
    target.kind        = place_kind::start_point;
    role               = leg_role::return_home;
    m_building_scenario = nullptr;
    m_plan.leg_count   = leg_index + 1;
  }

  // the leg itself
  const recipe used       = recipe_for_cai(m_plan.choices.type);
  const auto   plane      = used.plane ? used.plane : db::plane_category_from_text_cai(m_plan.choices.plane_type);
  leg_build_input input;
  input.role          = role;
  input.target        = target;
  input.leg_index     = leg_index;
  input.helicopter    = !plane || *plane == db::plane_category::helos;
  input.scenario_used = role == leg_role::pickup ? m_building_scenario : nullptr;
  input.data          = m_data;
  input.seed          = m_plan.choices.seed + static_cast<std::uint32_t>(leg_index) * k_leg_seed_step + 2u;
  built_leg built     = build_leg_cai(input);
  if (!m_plan.choices.show_next_leg && leg_index > 0)
    built.leg.hidden = true;   // opt-out: shown when it starts

  m_plan.targets.push_back(target);
  if (target.kind != place_kind::start_point)
    m_plan.used_ids.push_back(target.id);
  if (m_runner != nullptr)
    m_runner->append_leg_cai(built.leg, built.messages, built.triggers, built.objects);
  add_built_leg_cai(*m_mission, std::move(built));
  if (m_runner != nullptr && static_cast<int>(m_plan.targets.size()) >= m_plan.leg_count)
    m_runner->set_more_legs_coming_cai(false);
  save_cai();
  if (first)
    m_phase = generate_phase::ready;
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
  if (runner->is_finished_cai() || m_building_index >= 0 || static_cast<int>(m_plan.targets.size()) >= m_plan.leg_count)
    return;

  // the next leg follows the last one built: build it when the pilot flies that one
  const int   next_index = static_cast<int>(m_plan.targets.size());
  const bool  leg_done   = runner->waiting_for_leg_cai();
  const auto* active     = runner->active_leg_cai();
  if (!leg_done && (active == nullptr || active->id != leg_id_for_index_cai(next_index - 1)))
    return;
  double distance_nm = 0.0;
  double length_nm   = 0.0;
  if (!leg_done)
  {
    const place& target = m_plan.targets.back();
    const place  from   = from_place_cai(next_index - 1);
    const auto   plane  = runner->sim_cai().plane_cai();
    distance_nm         = distance_nm_cai(plane.lat, plane.lon, target.lat, target.lon);
    length_nm           = distance_nm_cai(from.lat, from.lon, target.lat, target.lon);
  }
  if (should_build_next_leg_cai(m_plan.choices.mode, distance_nm, length_nm, leg_done))
  {
    LOG_INFO("generate: building leg {} of {} ({}: {:.1f} nm to the target)", next_index + 1, m_plan.leg_count,
             leg_done ? "the leg is done" : "on the way", distance_nm);
    request_leg_cai(next_index);
  }
}

void generated_session_cai::flight_started_cai(engine::mission_runner_cai& runner)
{
  m_runner = &runner;
  m_phase  = generate_phase::flying;
  runner.set_more_legs_coming_cai(static_cast<int>(m_plan.targets.size()) < m_plan.leg_count);
  LOG_INFO("generate: flying {}: {} of {} legs built", m_plan.mission_id, m_plan.targets.size(), m_plan.leg_count);
}

bool generated_session_cai::resume_cai(const std::filesystem::path& mission_file, engine::mission_runner_cai& runner)
{
  const auto    plan_file = mission_file.parent_path() / k_generate_plan_file;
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
  m_plan           = std::move(*plan);
  m_mission        = runner.mission_cai();
  m_mission_file   = mission_file;
  m_building_index = -1;
  m_failure.clear();
  LOG_INFO("generate: resumed {} from its checkpoint", m_plan.mission_id);
  flight_started_cai(runner);
  return true;
}

void generated_session_cai::cancel_cai()
{
  m_service.cancel_cai();
}

void generated_session_cai::clear_cai()
{
  if (m_service.state_cai() == next_leg_state::running)
  {
    m_service.cancel_cai();
    m_service.wait_cai(2.0);
  }
  m_service.take_result_cai();
  m_phase          = generate_phase::idle;
  m_plan           = generate_plan{};
  m_mission.reset();
  m_mission_file.clear();
  m_runner         = nullptr;
  m_building_index = -1;
  m_building_scenario = nullptr;
  m_failure.clear();
}

std::string generated_session_cai::waiting_text_cai() const
{
  if (m_runner == nullptr || !m_runner->waiting_for_leg_cai() || m_service.state_cai() != next_leg_state::running)
    return {};
  const char* what = m_plan.choices.type == mission_type::medevac ? "Getting your next call" : "Getting your next delivery";
  return fmt::format("{}... {:.0f} s", what, m_service.running_sec_cai());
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
  std::ofstream plan_out(m_mission_file.parent_path() / k_generate_plan_file, std::ios::binary | std::ios::trunc);
  plan_out << plan_to_json_cai(m_plan);
  if (!plan_out)
    LOG_WARN("generate: the plan could not be saved next to {}", util::to_utf8_cai(m_mission_file));
  LOG_TRACE(generate, "generate: saved {} ({} of {} legs)", util::to_utf8_cai(m_mission_file), m_plan.targets.size(), m_plan.leg_count);
}

} // namespace mx::generate
