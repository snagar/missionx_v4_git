#pragma once
// =====================================================================================
// core/generate/query_texts.hpp
// Developer: Snagar.Dev
//
// Role:
//   build 82: every text Generate sends out (Overpass queries, the AI prompts) comes from
//   one place, by name, so it can be studied in the log and later changed in a config file
//   without a new build. Now: the built-in texts (from v3 where there was one) plus overrides
//   set in code (the config file will call set_query_text_override_cai()).
//   Values in a text are written {key} and filled with fill_text_cai().
//   log_sent_text_cai() writes a filled text in full (info level): what was sent, to whom,
//   and how it was answered. Never pass a key or a password in a text.
//
// Functions:
//   query_text_cai(name)              - the text ("" and a warning when the name is unknown)
//   query_text_names_cai()            - the names known
//   set_query_text_override_cai(), clear_query_text_overrides_cai()
//   fill_text_cai(text, values)       - {key} -> value (unknown keys stay as they are)
//   log_sent_text_cai(area, name, to, text)
// =====================================================================================

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mx::generate
{

// names of the built-in texts
inline constexpr const char* k_text_overpass_servers  = "overpass_servers";    // one URL per line, tried in order
inline constexpr const char* k_text_overpass_roads    = "overpass_roads";      // {bbox}: south,west,north,east; {limit}; {classes}: "primary|path" (build 84)
inline constexpr const char* k_text_overpass_pistes   = "overpass_pistes";     // 102 fix7: ski pistes: {bbox}, {limit}, {classes}: "downhill|nordic"
inline constexpr const char* k_text_overpass_hospital = "overpass_hospitals";  // {bbox}, {limit}
inline constexpr const char* k_text_overpass_test     = "overpass_test";       // build 88: Settings > Generate "Test" (a tiny query)
// build 83: the local OSM database (v3's "OSM v2" files in {plugin}/db/osm, sql.xml's db2_ queries).
// Binds: ?1 ?2 the point, ?3..?6 the box in degrees (south, north, west, east), ?7 ?8 min / max nm
// (?7 < 0: no distance test), ?9 the seed (roads, trails) or the kinds "hospital,..." (places),
// ?10 how many rows. {designer_filter}: build 84: the scenario's classes, "and c.name in ('primary', ...)"
// (v3's db_tag filters), or "".
// Columns are read by their names: keep the aliases when changing a query.
inline constexpr const char* k_text_osmdb_structure = "osmdb_structure";
inline constexpr const char* k_text_osmdb_bounds    = "osmdb_bounds";
inline constexpr const char* k_text_osmdb_roads     = "osmdb_roads";
inline constexpr const char* k_text_osmdb_trails    = "osmdb_trails";
inline constexpr const char* k_text_osmdb_places    = "osmdb_places";

// build 84: the OSM classes when a search names none (v3's road query; v3's trail filter)
inline constexpr const char* k_default_road_classes  = "primary|secondary|tertiary|residential|living_street|track|unclassified";
inline constexpr const char* k_default_trail_classes = "path|footway|bridleway";
inline constexpr const char* k_default_piste_classes = "downhill|nordic";   // 102 fix7: piste:type

// build 84: the leg messages: "leg_<role>_<when>" (role: pickup, hospital, landing, return_home;
// when: start, near, done). Values: {name}, {detail}, {icao}, {story}, {scenario}.
inline constexpr const char* k_text_leg_prefix = "leg_";

using text_values = std::vector<std::pair<std::string, std::string>>;

std::string              query_text_cai(std::string_view name);
std::vector<std::string> query_text_names_cai();
void                     set_query_text_override_cai(std::string_view name, std::string text);
void                     clear_query_text_overrides_cai();
std::string              fill_text_cai(std::string_view text, const text_values& values);
void                     log_sent_text_cai(std::string_view area, std::string_view name, std::string_view sent_to, std::string_view text);

} // namespace mx::generate
