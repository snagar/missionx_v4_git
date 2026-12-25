// =====================================================================================
// core/generate/point_checks.cpp
// Developer: Snagar.Dev
// build 83: see point_checks.hpp.
// =====================================================================================

#include "core/generate/point_checks.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <future>

#include <fmt/format.h>

#include "core/engine/geo.hpp"
#include "core/log/log.hpp"

namespace mx::generate
{

point_check check_point_cai(double lat, double lon, const terrain_fn& terrain)
{
  point_check check;
  if (!terrain)
    return check;
  const auto centre = terrain(lat, lon);
  if (!centre)
    return check;
  check.known  = true;
  check.elev_m = centre->elev_m;
  check.is_wet = centre->is_wet;

  constexpr double k_pi           = 3.14159265358979323846;
  constexpr double k_bearings[]   = { 0.0, 90.0, 180.0, 270.0 };
  for (const double bearing : k_bearings)
  {
    const engine::geo_point around = engine::destination_cai({ lat, lon }, bearing, k_slope_probe_m);
    const auto              sample = terrain(around.lat, around.lon);
    if (!sample)
      continue;
    const double slope = std::atan(std::fabs(sample->elev_m - centre->elev_m) / k_slope_probe_m) * 180.0 / k_pi;
    check.slope_deg    = std::max(check.slope_deg, slope);
    check.is_wet       = check.is_wet || sample->is_wet;
  }
  return check;
}

bool point_suits_landing_cai(const point_check& check, double max_slope_deg)
{
  if (!check.known)
    return true;   // not loaded: not checked
  return !check.is_wet && check.slope_deg <= max_slope_deg;
}

std::string describe_point_check_cai(const point_check& check)
{
  if (!check.known)
    return "terrain not checked (scenery not loaded there)";
  return fmt::format("elevation {:.0f} m, slope {:.1f} deg{}", check.elev_m, check.slope_deg, check.is_wet ? ", water" : "");
}

terrain_fn main_thread_terrain_cai(util::main_queue_cai& queue, const sim::sim_interface_cai& sim)
{
  return [&queue, &sim](double lat, double lon) -> std::optional<sim::terrain_sample> {
    auto answer = queue.post_cai([&sim, lat, lon]() { return sim.terrain_at_cai(lat, lon); });
    if (answer.wait_for(std::chrono::milliseconds(k_probe_wait_ms)) != std::future_status::ready)
    {
      LOG_WARN_AS("lmbda_terrain", "generate: terrain probe at {:.5f},{:.5f}: no answer from the main thread in {} ms", lat, lon, k_probe_wait_ms);
      return std::nullopt;
    }
    try
    {
      return answer.get();
    }
    catch (const std::exception& problem)
    {
      LOG_WARN_AS("lmbda_terrain", "generate: terrain probe at {:.5f},{:.5f} failed: {}", lat, lon, problem.what());
      return std::nullopt;
    }
  };
}

} // namespace mx::generate
