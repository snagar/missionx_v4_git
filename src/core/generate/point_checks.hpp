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

#include "core/sim/sim_interface.hpp"
#include "core/util/main_queue.hpp"

namespace mx::generate
{

inline constexpr double k_slope_probe_m          = 15.0;   // the four points around the spot
inline constexpr double k_max_landing_slope_deg  = 8.0;    // steeper: no landing spot
inline constexpr int    k_probe_wait_ms          = 2000;   // a worker waits this long for the main thread

// a terrain probe at a place (std::nullopt = not known)
using terrain_fn = std::function<std::optional<sim::terrain_sample>(double lat, double lon)>;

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
