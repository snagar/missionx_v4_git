// =====================================================================================
// src/core/flightplan/vfr_data.cpp
// Developer: Snagar.Dev
//
// Role: see vfr_data.hpp (build 106).
// =====================================================================================

#include "core/flightplan/vfr_data.hpp"

#include <set>

#include "core/db/xp_queries.hpp"
#include "core/nav/nav_index.hpp"

namespace mx::flightplan
{

namespace
{
constexpr int k_land_airport = 1;   // apt.dat 1 (16 seaplane base, 17 heliport)
}

std::vector<vfr_candidate> vfr_candidates_cai(mx::db::xp_queries_cai* queries, const mx::nav::nav_index_cai* index, const std::vector<vfr_box>& boxes,
                                              const std::atomic<bool>* stop)
{
  std::vector<vfr_candidate> out;
  // navaids: around each box's centre, as far as its corners
  if (index != nullptr)
    for (const auto& box : boxes)
    {
      if (stop != nullptr && stop->load())
        return out;
      const double lat    = (box.min_lat + box.max_lat) * 0.5;
      const double lon    = (box.min_lon + box.max_lon) * 0.5;
      const double radius = route_distance_nm_cai(lat, lon, box.max_lat, box.max_lon);
      for (const auto& f : index->navaids_near_cai(lat, lon, radius, k_vfr_navaids_per_box))
      {
        if ((f.kind != mx::nav::fix_kind::vor && f.kind != mx::nav::fix_kind::ndb) || f.type == "TACAN")
          continue;   // a TACAN is military: no VOR receiver shows it
        out.push_back({ f.ident, f.kind == mx::nav::fix_kind::vor ? point_kind::vor : point_kind::ndb, f.lat, f.lon, false, 0 });
      }
    }
  // airports, with their runways' surfaces
  if (queries == nullptr || !queries->ready_cai())
    return out;
  for (const auto& box : boxes)
  {
    if (stop != nullptr && stop->load())
      return out;
    const auto airports = queries->airports_in_box_cai(box.min_lat, box.max_lat, box.min_lon, box.max_lon, 0, k_vfr_airports_per_box);
    if (airports.empty())
      continue;
    std::set<std::int64_t> hard;
    for (const auto& runway : queries->runways_in_box_cai(box.min_lat, box.max_lat, box.min_lon, box.max_lon))
      if (hard_surface_cai(runway.surface))
        hard.insert(runway.airport_id);
    for (const auto& a : airports)
      if (a.ap_type == k_land_airport && !a.icao.empty())
        out.push_back({ a.icao, point_kind::airport, a.lat, a.lon, hard.count(a.id) > 0, a.elev_ft });
  }
  return out;
}

} // namespace mx::flightplan
