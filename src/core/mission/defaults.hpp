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

namespace mx::mission
{

inline constexpr bool   k_default_task_mandatory   = true;    // a task is mandatory unless "mandatory": false
inline constexpr double k_default_hover_radius_m   = 40.0;    // land_hover: hover area
inline constexpr double k_default_land_radius_m    = 500.0;   // land_hover: landing area

// 3D objects are shown only while the plane is this close (FIXES E1). An instance's own
// show_distance_m wins, then its object's, then this default. Allowed: 100 m .. 50 nm.
inline constexpr double k_default_show_distance_m = 18520.0;   // 10 nm
inline constexpr double k_show_distance_min_m     = 100.0;
inline constexpr double k_show_distance_max_m     = 92600.0;   // 50 nm
inline constexpr double k_default_hover_hold_sec   = 10.0;
inline constexpr double k_default_land_hold_sec    = 5.0;
inline constexpr double k_default_hover_agl_low_ft = 0.0;
inline constexpr double k_default_hover_agl_high_ft = 30.0;
inline constexpr int    k_marker_ring_count_low    = 4;
inline constexpr int    k_marker_ring_count_high   = 72;
inline constexpr const char* k_default_marker_object = "marker";   // land / hover markers (always shown) use this object id (the Designer adds it as ../random/obj/land_hover01.obj; else the first object)
inline constexpr int    k_land_hover_ring_count    = 16;

} // namespace mx::mission
