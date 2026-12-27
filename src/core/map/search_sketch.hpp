#pragma once
// =====================================================================================
// core/map/search_sketch.hpp
// Developer: Snagar.Dev
//
// Role:
//   build 95: a search area drawn as if by hand (a marker pen on a paper chart): a circle or a
//   box, 5-10 nm across its middle, never centred on the real spot, wobbly, drawn twice. A new
//   sketch for each seed (Generate gives each result its own).
//
// Functions:
//   make_search_sketch_cai() - the shape (centre, size, circle or box) and its two strokes
// =====================================================================================

#include <cstdint>
#include <vector>

#include "core/engine/geo.hpp"

namespace mx::map
{

inline constexpr double k_sketch_min_radius_nm   = 2.5;   // half of 5 nm
inline constexpr double k_sketch_max_radius_nm   = 5.0;   // half of 10 nm
inline constexpr double k_sketch_max_offset_part = 0.5;   // the real spot: up to this part of the radius off the centre
inline constexpr int    k_sketch_circle_points   = 56;
inline constexpr int    k_sketch_edge_points     = 10;
inline constexpr double k_sketch_wobble_part     = 0.05;  // the line wanders this part of the radius
inline constexpr double k_sketch_overshoot_part  = 0.12;  // a circle's end runs past its start (part of a turn)

struct search_sketch
{
  mx::engine::geo_point                 centre;
  double                                radius_m{ 0.0 };
  bool                                  box{ false };
  std::vector<mx::engine::geo_point>    stroke;    // the main line
  std::vector<mx::engine::geo_point>    stroke2;   // the second, lighter pass
};

// build 98: the size of a sketch (Generate's result: 2.5-5 nm; in flight: about 1 nm round the "?" marker)
struct sketch_size
{
  double min_radius_nm{ k_sketch_min_radius_nm };
  double max_radius_nm{ k_sketch_max_radius_nm };
  double min_offset_part{ 0.15 };
  double max_offset_part{ k_sketch_max_offset_part };
};
// build 98: in flight, around the search ("?") marker: the scene (0.4-0.6 nm from it) stays inside
inline constexpr sketch_size k_flight_sketch_size{ 1.0, 1.2, 0.0, 0.25 };

search_sketch make_search_sketch_cai(const mx::engine::geo_point& spot, std::uint32_t seed, const sketch_size& size = sketch_size{});
// build 98: the flight maps' sketch around the search marker: the same for the whole leg (the
// seed comes from the marker's place, so a checkpoint draws it again the same way)
search_sketch flight_search_sketch_cai(const mx::engine::geo_point& search_marker);

// build 98: an "unknown location" leg: the readout is rounded, and off within this of the search marker
inline constexpr double k_search_assist_off_nm    = 5.0;
inline constexpr double k_search_bearing_step_deg = 10.0;
struct search_readout
{
  bool   assist{ true };     // false: "Navigation assistance is inactive"
  double distance_nm{ 0.0 };   // whole nm
  double bearing_deg{ 0.0 };   // magnetic, to k_search_bearing_step_deg (360, not 0)
};
search_readout search_readout_cai(double distance_nm, double magnetic_bearing_deg);


} // namespace mx::map
