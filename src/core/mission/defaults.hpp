#pragma once
// =====================================================================================
// core/mission/defaults.hpp
// Developer: Snagar.Dev
//
// Role:
//   The default values for keys a designer may leave out. The model does not store
//   them (it mirrors the file); the checks and the engine read them from here, so both
//   always agree.
// =====================================================================================

#include <cmath>

namespace mx::mission
{

// build 48: headings keep at most 2 decimals, in every field and in the file.
inline constexpr double k_heading_decimals_scale = 100.0;
inline double round_heading_cai(double deg) { return std::round(deg * k_heading_decimals_scale) / k_heading_decimals_scale; }

inline constexpr bool   k_default_task_mandatory   = true;    // a task is mandatory unless "mandatory": false
inline constexpr double k_default_hover_radius_m   = 40.0;    // land_hover: hover area
inline constexpr double k_default_land_radius_m    = 500.0;   // land_hover: landing area

// 3D objects are shown only while the plane is this close (FIXES E1). An instance's own
// show_distance_m wins, then its object's, then this default. Allowed: 100 m .. 50 nm.
inline constexpr double k_default_show_distance_m = 18520.0;   // 10 nm
inline constexpr double k_show_distance_min_m     = 100.0;
inline constexpr double k_show_distance_max_m     = 92600.0;   // 50 nm
// build 98: target markers (a leg's markers and rings) without a designer's distance: the
// pilot's setting (10, 5 or 2 nm; 2 nm by default)
inline constexpr double k_default_marker_show_distance_m = 3704.0;   // 2 nm
// build 99: a leg title longer than this is cut on the deck (one line): the Designer warns
inline constexpr std::size_t k_leg_title_warn_chars = 60;
inline constexpr double k_default_hover_hold_sec   = 10.0;
inline constexpr double k_default_land_hold_sec    = 5.0;
inline constexpr double k_default_hover_agl_low_ft = 0.0;
inline constexpr double k_default_hover_agl_high_ft = 30.0;
inline constexpr int    k_marker_ring_count_low    = 4;
inline constexpr int    k_marker_ring_count_high   = 72;
inline constexpr double      k_default_marker_agl_ft = 60.0;   // 88 fix3: a target marker with no height of its own floats this high (as v3); rings stay on the ground
inline constexpr const char* k_default_marker_object = "marker";   // the target marker object id; the Designer adds it as ../random/obj/marker_five_parts_02.obj (build 47; else the first object)
inline constexpr int    k_land_hover_ring_count    = 24;    // build 47: the landing ring (v3-like); 36 above k_land_ring_big_m
inline constexpr int    k_land_ring_count_big      = 36;
inline constexpr double k_land_ring_big_m          = 800.0;
inline constexpr int    k_hover_ring_count         = 4;     // build 47: the hover ring
inline constexpr const char* k_default_ring_object = "ring_marker";   // build 47: the rings' object id (the Designer adds ../random/obj/land_hover01.obj)

} // namespace mx::mission
