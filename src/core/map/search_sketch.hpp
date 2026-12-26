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

search_sketch make_search_sketch_cai(const mx::engine::geo_point& spot, std::uint32_t seed);

} // namespace mx::map
