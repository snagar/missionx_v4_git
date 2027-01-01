#pragma once
// =====================================================================================
// core/generate/point_checks.hpp
// Developer: Snagar.Dev
//
// Role:
//   build 83: is a spot good to land on? (v3: get_slope_at_point, get_is_wet_at_point,
//   get_terrain_elevation_at_point_in_mt). The terrain is probed at the spot and at four
//   points k_slope_probe_m around it; the slope is the steepest of the four. Water is a
//   "no" for a landing spot.
//   X-Plane may only be asked on its main thread: main_thread_terrain_cai() makes a probe
//   function that a worker can call: it posts the probe to the plugin's main queue and waits
//   (at most k_probe_wait_ms). A spot whose scenery is not loaded is "not known" and is
//   accepted (the log says it was not checked).
//
// Functions:
//   check_point_cai()           - the samples -> elevation, slope, water
//   point_suits_landing_cai()   - flat enough and dry (or not known)
//   main_thread_terrain_cai()   - a worker-safe probe over the main queue and the sim
// =====================================================================================

#include <functional>
#include <optional>
#include <string>

#include <type_traits>
#include <utility>
#include <vector>

#include "core/sim/sim_interface.hpp"
#include "core/util/main_queue.hpp"

namespace mx::generate
{

inline constexpr double k_slope_probe_m          = 15.0;   // the four points around the spot
inline constexpr double k_max_landing_slope_deg  = 8.0;    // steeper: no landing spot
inline constexpr int    k_probe_wait_ms          = 2000;   // a worker waits this long for the main thread

// a terrain probe at a place (std::nullopt = not known)
using terrain_one_fn  = std::function<std::optional<sim::terrain_sample>(double lat, double lon)>;
// 112: many places at once (one trip to the main thread); the answers in the same order
using terrain_many_fn = std::function<std::vector<std::optional<sim::terrain_sample>>(const std::vector<std::pair<double, double>>& places)>;

// terrain_fn: a probe that can also answer many places at once. Made from a plain lambda (one
// place), it asks them one by one; main_thread_terrain_cai() gives it a batch (build 112).
class terrain_fn
{
public:
  terrain_fn() = default;
  template <class Fn, class = std::enable_if_t<std::is_invocable_r_v<std::optional<sim::terrain_sample>, Fn, double, double> &&
                                                !std::is_same_v<std::decay_t<Fn>, terrain_fn>>>
  terrain_fn(Fn&& one) : m_one(std::forward<Fn>(one))   // NOLINT: made from a lambda on purpose
  {
  }
  terrain_fn(terrain_one_fn one, terrain_many_fn many) : m_one(std::move(one)), m_many(std::move(many)) {}

  explicit operator bool() const { return static_cast<bool>(m_one) || static_cast<bool>(m_many); }
  std::optional<sim::terrain_sample> operator()(double lat, double lon) const
  {
    if (m_one)
      return m_one(lat, lon);
    return many_cai({ { lat, lon } }).front();
  }
  std::vector<std::optional<sim::terrain_sample>> many_cai(const std::vector<std::pair<double, double>>& places) const
  {
    if (m_many)
      return m_many(places);
    std::vector<std::optional<sim::terrain_sample>> out;
    out.reserve(places.size());
    for (const auto& [lat, lon] : places)
      out.push_back(m_one ? m_one(lat, lon) : std::nullopt);
    return out;
  }

private:
  terrain_one_fn  m_one;
  terrain_many_fn m_many;
};

struct point_check
{
  bool   known{ false };     // the centre was probed
  double elev_m{ 0.0 };
  double slope_deg{ 0.0 };   // steepest towards the four points (those that were probed)
  bool   is_wet{ false };
};

point_check check_point_cai(double lat, double lon, const terrain_fn& terrain);
bool        point_suits_landing_cai(const point_check& check, double max_slope_deg = k_max_landing_slope_deg);
std::string describe_point_check_cai(const point_check& check);

// A probe a worker may call: runs sim.terrain_at_cai on the main thread through the queue.
terrain_fn main_thread_terrain_cai(util::main_queue_cai& queue, const sim::sim_interface_cai& sim);

} // namespace mx::generate
