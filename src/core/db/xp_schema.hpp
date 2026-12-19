#pragma once
// =====================================================================================
// core/db/xp_schema.hpp
// Developer: Snagar.Dev
//
// Role:
//   The X-Plane data tables (step DB1a), in Resources/plugins/missionx_v4/db/xp_airports.db
//   (build 39; was missionx.db). The file holds X-Plane data only, as in v3:
//     xp_*     X-Plane data (apt.dat, earth_nav.dat). Can always be rebuilt.
//     mx_meta  key/value rows: the schema version and build facts.
//   Stats go to their own stats_{name}.db files later (as in v3), saves later too.
//
//   v3 -> v4 names: xp_rw -> xp_runways, xp_ap_ramps -> xp_ramps, xp_ap_metadata ->
//   xp_ap_meta, xp_ap_frq -> xp_ap_freq, xp_loc -> xp_navaids. airports_vu's columns are
//   stored on xp_airports at build time; ramps_vu is kept as a view.
//
// Functions:
//   create_xp_tables_cai()   - drops and creates every xp_ table (no indexes)
//   create_xp_indexes_cai()  - after loading (faster than indexing while inserting)
//   drop_xp_tables_cai()
//   create_meta_table_cai(), set_meta_cai(), get_meta_cai()
// =====================================================================================

#include <optional>
#include <string>
#include <string_view>

namespace mx::db
{

class database;

inline constexpr int k_xp_schema_version = 4;   // 2: rw_land_max_m, rw_hard_max_m (DB2); 3: xp_packs + pack_id, airports_vu (M1a-2); 4: xp_countries   // raise when an xp_ table changes: forces a rebuild

// Tables (and virtual tables) of the xp_ group, in drop order.
inline constexpr const char* k_xp_tables[] = { "xp_airports_rtree", "xp_navaids_rtree", "xp_airports", "xp_runways", "xp_helipads",
                                               "xp_ramps",          "xp_ap_meta",       "xp_ap_freq",  "xp_navaids", "xp_packs", "xp_countries" };
inline constexpr const char* k_xp_views[]  = { "ramps_vu", "airports_vu" };

bool create_xp_tables_cai(database& db);
bool create_xp_indexes_cai(database& db);
bool drop_xp_tables_cai(database& db);

bool                       create_meta_table_cai(database& db);
bool                       set_meta_cai(database& db, std::string_view key, std::string_view value);
std::optional<std::string> get_meta_cai(database& db, std::string_view key);

} // namespace mx::db
