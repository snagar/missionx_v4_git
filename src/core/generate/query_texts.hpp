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
inline constexpr const char* k_text_overpass_roads    = "overpass_roads";      // {bbox}: south,west,north,east
inline constexpr const char* k_text_overpass_hospital = "overpass_hospitals";  // {bbox}

using text_values = std::vector<std::pair<std::string, std::string>>;

std::string              query_text_cai(std::string_view name);
std::vector<std::string> query_text_names_cai();
void                     set_query_text_override_cai(std::string_view name, std::string text);
void                     clear_query_text_overrides_cai();
std::string              fill_text_cai(std::string_view text, const text_values& values);
void                     log_sent_text_cai(std::string_view area, std::string_view name, std::string_view sent_to, std::string_view text);

} // namespace mx::generate
