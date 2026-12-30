#pragma once
// =====================================================================================
// src/core/flightplan/vfr_data.hpp
// Developer: Snagar.Dev
//
// Role:
//   Build 106: the VFR search's candidates in the boxes along the line (vfr_route.hpp):
//   VORs and NDBs from the nav data in memory (not TACANs, not IFR fixes), land airports from
//   the airport database (no heliports or seaplane bases), with "hard runway" and elevation.
//   Runs on the VFR worker thread: the caller gives a database reader of the thread's own.
// =====================================================================================

#include <atomic>
#include <vector>

#include "core/flightplan/vfr_route.hpp"

namespace mx::db
{
class xp_queries_cai;
}
namespace mx::nav
{
class nav_index_cai;
}

namespace mx::flightplan
{

inline constexpr std::size_t k_vfr_navaids_per_box  = 200;
inline constexpr int         k_vfr_airports_per_box = 400;

// index or queries may be nullptr (then that part is left out). stop: Cancel / the time limit.
std::vector<vfr_candidate> vfr_candidates_cai(mx::db::xp_queries_cai* queries, const mx::nav::nav_index_cai* index, const std::vector<vfr_box>& boxes,
                                              const std::atomic<bool>* stop);

} // namespace mx::flightplan
