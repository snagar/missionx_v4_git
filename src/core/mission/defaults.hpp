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
inline constexpr double k_default_hover_hold_sec   = 10.0;
inline constexpr double k_default_land_hold_sec    = 5.0;
inline constexpr double k_default_hover_agl_low_ft = 0.0;
inline constexpr double k_default_hover_agl_high_ft = 30.0;
inline constexpr int    k_marker_ring_count_low    = 4;
inline constexpr int    k_marker_ring_count_high   = 72;
inline constexpr const char* k_default_marker_object = "marker";   // land / hover markers (always shown) use this object id (else the first object; later the default pack)
inline constexpr int    k_land_hover_ring_count    = 16;

} // namespace mx::mission
