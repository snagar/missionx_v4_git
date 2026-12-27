// =====================================================================================
// core/map/search_sketch.cpp
// Developer: Snagar.Dev
// build 95: see search_sketch.hpp.
// =====================================================================================

#include "core/map/search_sketch.hpp"

#include <cmath>
#include <numbers>
#include <random>

namespace mx::map
{
namespace
{

// a smooth wobble: two slow waves with random phases (0 at no amplitude)
struct wobble
{
  double phase1{ 0.0 };
  double phase2{ 0.0 };
  double amount{ 0.0 };
  [[nodiscard]] double at_cai(double turn) const
  {
    return amount * (0.6 * std::sin(turn * 2.0 * std::numbers::pi * 2.0 + phase1) + 0.4 * std::sin(turn * 2.0 * std::numbers::pi * 5.0 + phase2));
  }
};

std::vector<mx::engine::geo_point> circle_stroke_cai(const search_sketch& sketch, std::mt19937& rng)
{
  std::uniform_real_distribution<double> phase(0.0, 2.0 * std::numbers::pi);
  std::uniform_real_distribution<double> squash(0.88, 1.0);   // a hand circle is rarely round
  const wobble                           wander{ phase(rng), phase(rng), k_sketch_wobble_part };
  const double                           start  = phase(rng);
  const double                           tilt   = phase(rng);
  const double                           aspect = squash(rng);
  std::vector<mx::engine::geo_point>     points;
  const int count = static_cast<int>(k_sketch_circle_points * (1.0 + k_sketch_overshoot_part));
  for (int index = 0; index <= count; ++index)
  {
    const double turn   = static_cast<double>(index) / k_sketch_circle_points;
    const double angle  = start + turn * 2.0 * std::numbers::pi;
    const double radius = sketch.radius_m * (1.0 + wander.at_cai(turn) + 0.04 * turn);   // the end drifts out a little
    // an ellipse, turned by "tilt"
    const double east_m  = std::cos(angle) * radius;
    const double north_m = std::sin(angle) * radius * aspect;
    const double rot_e   = east_m * std::cos(tilt) - north_m * std::sin(tilt);
    const double rot_n   = east_m * std::sin(tilt) + north_m * std::cos(tilt);
    const double bearing = std::fmod(std::atan2(rot_e, rot_n) * 180.0 / std::numbers::pi + 360.0, 360.0);
    points.push_back(mx::engine::destination_cai(sketch.centre, bearing, std::hypot(rot_e, rot_n)));
  }
  return points;
}

std::vector<mx::engine::geo_point> box_stroke_cai(const search_sketch& sketch, std::mt19937& rng)
{
  std::uniform_real_distribution<double> jitter(-0.08, 0.08);
  std::uniform_real_distribution<double> wiggle(-k_sketch_wobble_part, k_sketch_wobble_part);
  std::uniform_real_distribution<double> turn_deg(-12.0, 12.0);
  const double                           turned = turn_deg(rng);
  // the corners (east, north in radii), each a little off
  const double corners[5][2] = { { -1.0 + jitter(rng), 1.0 + jitter(rng) },
                                 { 1.0 + jitter(rng), 1.0 + jitter(rng) },
                                 { 1.0 + jitter(rng), -1.0 + jitter(rng) },
                                 { -1.0 + jitter(rng), -1.0 + jitter(rng) },
                                 { -1.0 + jitter(rng), 1.0 + 0.15 + jitter(rng) } };   // the pen overshoots the first corner
  std::vector<mx::engine::geo_point> points;
  for (int edge = 0; edge < 4; ++edge)
    for (int step = 0; step < k_sketch_edge_points; ++step)
    {
      const double part    = static_cast<double>(step) / k_sketch_edge_points;
      double       east    = corners[edge][0] + (corners[edge + 1][0] - corners[edge][0]) * part;
      double       north   = corners[edge][1] + (corners[edge + 1][1] - corners[edge][1]) * part;
      const double bow     = std::sin(part * std::numbers::pi) * wiggle(rng);   // a hand line bows a little
      east += edge % 2 == 0 ? 0.0 : bow;
      north += edge % 2 == 0 ? bow : 0.0;
      const double east_m  = east * sketch.radius_m;
      const double north_m = north * sketch.radius_m;
      const double bearing = std::fmod(std::atan2(east_m, north_m) * 180.0 / std::numbers::pi + turned + 360.0, 360.0);
      points.push_back(mx::engine::destination_cai(sketch.centre, bearing, std::hypot(east_m, north_m)));
    }
  {
    const double east_m  = corners[4][0] * sketch.radius_m;
    const double north_m = corners[4][1] * sketch.radius_m;
    const double bearing = std::fmod(std::atan2(east_m, north_m) * 180.0 / std::numbers::pi + turned + 360.0, 360.0);
    points.push_back(mx::engine::destination_cai(sketch.centre, bearing, std::hypot(east_m, north_m)));
  }
  return points;
}

} // namespace

search_sketch make_search_sketch_cai(const mx::engine::geo_point& spot, std::uint32_t seed, const sketch_size& size)
{
  std::mt19937                           rng(seed);
  std::uniform_real_distribution<double> radius_nm(size.min_radius_nm, size.max_radius_nm);
  std::uniform_real_distribution<double> bearing(0.0, 360.0);
  std::uniform_real_distribution<double> offset(size.min_offset_part, size.max_offset_part);
  std::bernoulli_distribution            box(0.35);
  search_sketch                          sketch;
  sketch.radius_m = radius_nm(rng) * mx::engine::k_m_per_nm;
  sketch.box      = box(rng);
  // the real spot is off the centre (the middle never gives it away)
  sketch.centre  = mx::engine::destination_cai(spot, bearing(rng), sketch.radius_m * offset(rng));
  sketch.stroke  = sketch.box ? box_stroke_cai(sketch, rng) : circle_stroke_cai(sketch, rng);
  sketch.stroke2 = sketch.box ? box_stroke_cai(sketch, rng) : circle_stroke_cai(sketch, rng);
  return sketch;
}

// build 98: an "unknown location" leg's readout: rounded far away, none within k_search_assist_off_nm
search_readout search_readout_cai(double distance_nm, double magnetic_bearing_deg)
{
  search_readout out;
  out.assist      = distance_nm > k_search_assist_off_nm;
  out.distance_nm = std::round(distance_nm);
  double rounded  = std::round(magnetic_bearing_deg / k_search_bearing_step_deg) * k_search_bearing_step_deg;
  if (rounded < 0.5)
    rounded = 360.0;
  out.bearing_deg = rounded;
  return out;
}

search_sketch flight_search_sketch_cai(const mx::engine::geo_point& search_marker)
{
  // a seed from the place (1e-5 degrees, about a metre)
  const auto lat  = static_cast<std::uint32_t>(static_cast<std::int64_t>(std::llround(search_marker.lat * 1.0e5)) & 0xFFFFFFFF);
  const auto lon  = static_cast<std::uint32_t>(static_cast<std::int64_t>(std::llround(search_marker.lon * 1.0e5)) & 0xFFFFFFFF);
  const auto seed = lat * 2654435761u ^ lon;
  return make_search_sketch_cai(search_marker, seed, k_flight_sketch_size);
}

} // namespace mx::map
