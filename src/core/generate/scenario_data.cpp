// =====================================================================================
// core/generate/scenario_data.cpp
// Developer: Snagar.Dev
// build 84: see scenario_data.hpp.
// =====================================================================================

#include "core/generate/scenario_data.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include "core/engine/geo.hpp"
#include "core/log/log.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::generate
{

namespace
{

std::vector<std::string> strings_of_cai(const nlohmann::json& list)
{
  std::vector<std::string> out;
  if (list.is_array())
    for (const auto& item : list)
      if (item.is_string())
        out.push_back(item.get<std::string>());
  return out;
}

scene_variant variant_of_cai(const nlohmann::json& list)
{
  scene_variant variant;
  if (!list.is_array())
    return variant;
  for (const auto& item : list)
  {
    if (!item.is_object())
      continue;
    scene_object object;
    object.name               = item.value("name", std::string{});
    object.pool               = item.value("pool", std::string{});
    object.bearing_deg        = item.value("bearing", 0.0);
    object.distance_m         = item.value("distance_m", 0.0);
    object.heading_spread_deg = item.value("heading_spread", 0.0);
    object.chance_pct         = item.value("chance", 100);
    if (item.contains("heading") && item["heading"].is_number())
      object.heading_deg = item["heading"].get<double>();
    if (item.contains("roll") && item["roll"].is_number())
      object.roll_deg = item["roll"].get<double>();
    if (!object.pool.empty())
      variant.push_back(std::move(object));
  }
  return variant;
}

std::vector<scene_variant> variants_of_cai(const nlohmann::json& list)
{
  std::vector<scene_variant> variants;
  if (list.is_array())
    for (const auto& item : list)
      if (auto variant = variant_of_cai(item); !variant.empty())
        variants.push_back(std::move(variant));
  return variants;
}

double wrap_deg_cai(double degrees)
{
  double wrapped = std::fmod(degrees, 360.0);
  return wrapped < 0.0 ? wrapped + 360.0 : wrapped;
}

} // namespace

std::optional<scenario_data> parse_scenario_data_cai(std::string_view json_text, std::string& error)
{
  error.clear();
  const nlohmann::json doc = nlohmann::json::parse(json_text.begin(), json_text.end(), nullptr, false);
  if (doc.is_discarded() || !doc.is_object())
  {
    error = "not JSON";
    return std::nullopt;
  }
  if (doc.value("format", 0) != k_scenario_data_format)
  {
    error = fmt::format("format {} (this build reads {})", doc.value("format", 0), k_scenario_data_format);
    return std::nullopt;
  }
  scenario_data data;
  if (doc.contains("filters") && doc["filters"].is_object())
    for (const auto& [name, list] : doc["filters"].items())
      data.filters[name] = strings_of_cai(list);
  if (doc.contains("pools") && doc["pools"].is_object())
    for (const auto& [name, list] : doc["pools"].items())
      data.pools[name] = strings_of_cai(list);
  if (doc.contains("scenes") && doc["scenes"].is_object())
    for (const auto& [name, list] : doc["scenes"].items())
      if (auto variants = variants_of_cai(list); !variants.empty())
        data.scenes[name] = std::move(variants);
  if (doc.contains("hospital_scene"))
    data.hospital_scene = variants_of_cai(doc["hospital_scene"]);
  if (doc.contains("scenarios") && doc["scenarios"].is_array())
    for (const auto& item : doc["scenarios"])
    {
      if (!item.is_object() || item.value("id", std::string{}).empty())
        continue;
      scenario made;
      made.id          = item.value("id", std::string{});
      made.title       = item.value("title", made.id);
      made.weight      = item.value("weight", 0);
      made.plane_types = strings_of_cai(item.value("plane_types", nlohmann::json::array()));
      made.story       = item.value("story", std::string{});
      if (item.contains("pickup") && item["pickup"].is_object())
      {
        const auto& pickup = item["pickup"];
        made.pickup.way    = pickup.value("way", std::string("road"));
        made.pickup.filter = pickup.value("filter", std::string{});
        made.pickup.scenes = strings_of_cai(pickup.value("scenes", nlohmann::json::array()));
        // 102 fix7: the land / hover hint (an unknown one: our rules)
        made.pickup.task = pickup.value("task", std::string{});
        if (!made.pickup.task.empty() && made.pickup.task != k_pickup_task_land && made.pickup.task != k_pickup_task_land_hover)
        {
          LOG_WARN("generate: scenario \"{}\": pickup task \"{}\" is not \"land\" or \"land_hover\": the usual rules", made.id, made.pickup.task);
          made.pickup.task.clear();
        }
      }
      if (item.contains("calls") && item["calls"].is_array() && item["calls"].size() == 2 && item["calls"][0].is_number_integer()
          && item["calls"][1].is_number_integer())
      {
        made.min_calls = std::max(1, item["calls"][0].get<int>());
        made.max_calls = std::max(made.min_calls, item["calls"][1].get<int>());
      }
      data.scenarios.push_back(std::move(made));
    }
  if (data.scenarios.empty())
  {
    error = "no scenarios";
    return std::nullopt;
  }
  return data;
}

std::optional<scenario_data> load_scenario_data_cai(const std::filesystem::path& file, std::string& error)
{
  std::ifstream input(file, std::ios::binary);
  if (!input)
  {
    error = fmt::format("cannot read {}", util::to_utf8_cai(file));
    return std::nullopt;
  }
  std::ostringstream text;
  text << input.rdbuf();
  auto data = parse_scenario_data_cai(text.str(), error);
  if (data)
    data->source_name = util::to_utf8_cai(file.filename());
  if (data)
    LOG_INFO("generate: {}: {} scenarios, {} scenes, {} object pools", util::to_utf8_cai(file.filename()), data->scenarios.size(), data->scenes.size(),
             data->pools.size());
  else
    LOG_WARN("generate: {}: {}", util::to_utf8_cai(file), error);
  return data;
}

std::filesystem::path scenario_data_file_cai(const std::filesystem::path& file)
{
  const auto      custom = file.parent_path() / util::from_utf8_cai(std::string(k_custom_data_prefix) + util::to_utf8_cai(file.filename()));
  std::error_code error;
  return std::filesystem::is_regular_file(custom, error) ? custom : file;
}

std::filesystem::path scenario_data_file_cai(const std::filesystem::path& file, const std::filesystem::path& old_file, bool& from_old)
{
  from_old         = false;
  const auto found = scenario_data_file_cai(file);
  if (found != file)
    return found;
  const auto old_custom = scenario_data_file_cai(old_file);
  if (old_custom == old_file)
    return file;
  from_old = true;
  return old_custom;
}

const scenario* pick_scenario_cai(const scenario_data& data, std::string_view wanted_id, std::string_view plane_type, std::mt19937& rng)
{
  auto lmbda_suits = [&](const scenario& candidate) {
    if (plane_type.empty() || candidate.plane_types.empty())
      return true;
    return std::find(candidate.plane_types.begin(), candidate.plane_types.end(), plane_type) != candidate.plane_types.end();
  };
  if (wanted_id != k_scenario_any)
  {
    for (const auto& candidate : data.scenarios)
      if (candidate.id == wanted_id)
        return &candidate;
    LOG_WARN("generate: no scenario \"{}\": one by weight instead", wanted_id);
  }
  int total = 0;
  for (const auto& candidate : data.scenarios)
    if (lmbda_suits(candidate))
      total += std::max(0, candidate.weight);
  if (total <= 0)
    return nullptr;
  std::uniform_int_distribution<int> pick(1, total);
  int                                ticket = pick(rng);
  for (const auto& candidate : data.scenarios)
  {
    if (!lmbda_suits(candidate) || candidate.weight <= 0)
      continue;
    ticket -= candidate.weight;
    if (ticket <= 0)
      return &candidate;
  }
  return nullptr;
}

void apply_scenario_cai(leg_step& step, const scenario& chosen, const scenario_data& data)
{
  if (step.role != leg_role::pickup)
    return;
  step.way_kind = chosen.pickup.way;
  if (const auto found = data.filters.find(chosen.pickup.filter); found != data.filters.end())
    step.way_classes = found->second;
  else
    step.way_classes.clear();
}

std::string pick_pool_object_cai(const std::vector<std::string>& pool, std::mt19937& rng, const object_exists_fn& exists)
{
  std::vector<std::string> shuffled = pool;
  std::shuffle(shuffled.begin(), shuffled.end(), rng);
  for (const auto& file : shuffled)
    if (!exists || exists(file))
      return file;
  return {};
}

std::vector<placed_object> place_scene_cai(const std::vector<scene_variant>& variants, const scenario_data& data, double lat, double lon,
                                           std::optional<double> road_bearing_deg, std::mt19937& rng, const object_exists_fn& exists)
{
  std::vector<std::string> pools_missing;   // logged once per pool
  std::vector<placed_object> placed;
  if (variants.empty())
    return placed;
  std::uniform_int_distribution<std::size_t> pick_variant(0, variants.size() - 1);
  const scene_variant&                       variant = variants[pick_variant(rng)];
  const double                               road    = road_bearing_deg.value_or(0.0);
  std::uniform_int_distribution<int>         chance(1, 100);
  std::uniform_real_distribution<double>     unit(-1.0, 1.0);
  for (const auto& object : variant)
  {
    if (object.chance_pct < 100 && chance(rng) > object.chance_pct)
      continue;
    const auto pool = data.pools.find(object.pool);
    if (pool == data.pools.end() || pool->second.empty())
      continue;
    // 102 fix7: the first of the shuffled pool that X-Plane has
    std::string file = pick_pool_object_cai(pool->second, rng, exists);
    if (file.empty())
    {
      if (std::find(pools_missing.begin(), pools_missing.end(), object.pool) == pools_missing.end())
      {
        pools_missing.push_back(object.pool);
        LOG_WARN("generate: pool \"{}\": no object found ({} tried)", object.pool, pool->second.size());
      }
      continue;
    }
    const engine::geo_point at = engine::destination_cai({ lat, lon }, wrap_deg_cai(road + object.bearing_deg), object.distance_m);
    placed_object           made;
    made.name        = object.name;
    made.pool        = object.pool;
    made.file        = std::move(file);
    made.lat         = at.lat;
    made.lon         = at.lon;
    made.heading_deg = wrap_deg_cai(road + object.heading_deg.value_or(0.0) + unit(rng) * object.heading_spread_deg);
    made.roll_deg    = object.roll_deg;
    placed.push_back(std::move(made));
  }
  return placed;
}

} // namespace mx::generate
