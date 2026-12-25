#pragma once
// =====================================================================================
// core/generate/overpass_source.hpp
// Developer: Snagar.Dev
//
// Role:
//   build 83: places from OpenStreetMap on the web (Overpass API, v3's
//   osm_get_navaid_from_overpass). Serves:
//     hospital  - amenity=hospital (nodes, ways and relations; a way's centre)
//     osm_spot  - a point on a road (v3's road classes), seeded per road
//   The servers and the queries come from query_texts (overpass_*), so they can be changed
//   later without a new build. The query is POSTed (form encoded, as v3); every query is
//   logged in full, with the server, the answer's size and the time.
//   One server at a time, k_overpass_timeout_s each; build 88: the servers, tries per server,
//   the wait after "429 too many requests" and the search's time limit come from Settings >
//   Generate (set_options_cai); the next try / server after a time-out, an error answer or an
//   answer that is not Overpass JSON. The error lists what each server said.
//   Cache: answers are kept k_overpass_cache_hours in the cache folder, one file per query
//   (the box is grown to a k_overpass_grid_deg grid, so near searches share it).
//
// Functions:
//   overpass_source_cai(cache folder, fetch), find_cai()
//   parse_overpass_places_cai()   - an answer -> places (tests use it with saved answers)
//   url_encode_cai(), text_hash_cai()
// =====================================================================================

#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "core/generate/place_source.hpp"
#include "core/util/http.hpp"

namespace mx::generate
{

inline constexpr long        k_overpass_timeout_s    = 10;                  // per server
inline constexpr int         k_overpass_max_servers  = 3;
inline constexpr double      k_overpass_cache_hours  = 24.0;
inline constexpr double      k_overpass_grid_deg     = 0.1;
inline constexpr double      k_overpass_box_margin   = 1.05;
inline constexpr int         k_overpass_limit        = 300;                 // elements one query returns at most
inline constexpr std::size_t k_overpass_max_body     = 16u * 1024u * 1024u;
inline constexpr const char* k_overpass_post_header  = "Content-Type: application/x-www-form-urlencoded";   // v3: with every call
inline constexpr const char* k_overpass_cache_folder = "overpass";          // under the plugin's cache folder

inline constexpr std::size_t k_short_reason_max = 40;   // build 91: a reason longer than this is cut
std::string short_reason_cai(const std::string& error);   // build 91: "no connection", "time-out", ...

// build 88: the pilot's Overpass settings (Settings > Generate)
struct overpass_options
{
  std::vector<std::string> servers;            // in order; empty + !from_settings: the query texts' list
  int                      tries{ 1 };         // per server
  double                   retry_wait_sec{ 0.0 };   // after "429 too many requests"
  double                   search_limit_sec{ 30.0 };
  bool                     from_settings{ false };  // set by the host (an empty list then means "none ticked")
};

// How a request is sent: http_request_cai in the plugin, a fake in the tests.
using http_fetch_fn = std::function<util::http_result(const util::http_request&)>;

class overpass_source_cai final : public place_source_cai
{
public:
  // cache_folder "" = no cache; fetch empty = util::http_request_cai
  explicit overpass_source_cai(std::filesystem::path cache_folder, http_fetch_fn fetch = {});

  [[nodiscard]] std::string name_cai() const override { return "Overpass (OpenStreetMap)"; }
  [[nodiscard]] bool        serves_cai(place_kind kind) const override;
  source_result             find_cai(const place_query& query, const cancel_check& cancel) override;
  // build 88: the servers and tries (the host sets them from Settings before each Generate)
  void                       set_options_cai(overpass_options options);
  [[nodiscard]] overpass_options options_cai() const;

private:
  mutable std::mutex    m_options_mutex;
  overpass_options      m_options;
  std::filesystem::path m_cache_folder;
  http_fetch_fn         m_fetch;
  std::mutex            m_mutex;
};

// An Overpass JSON answer -> places of "kind" (roads: one seeded point per road inside the
// query's ring). "error" says why nothing could be read ("" when the answer was fine).
std::vector<place> parse_overpass_places_cai(std::string_view body, const place_query& query, std::string& error);

std::string   url_encode_cai(std::string_view text);
std::uint64_t text_hash_cai(std::string_view text);   // FNV-1a 64: the same text gives the same name on every run

} // namespace mx::generate
