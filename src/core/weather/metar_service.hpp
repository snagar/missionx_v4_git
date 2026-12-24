#pragma once
// =====================================================================================
// src/core/weather/metar_service.hpp
// Developer: Snagar.Dev
//
// Role:
//   Build 69: the METAR from the internet (aviationweather.gov, the US NWS Aviation Weather
//   Center's data API: plain text, no key). Each request runs on its own worker thread; the
//   UI asks every frame and gets "reading", the METAR, or an error. Answers are kept for
//   k_metar_keep_s per ICAO (a refresh can force a new one).
//
// Classes / functions:
//   metar_url_cai()         - the request URL for an ICAO
//   metar_from_reply_cai()  - the METAR line from the answer ("" = none for that airport)
//   metar_service_cai       - requests, cache, results
// =====================================================================================

#include <chrono>
#include <future>
#include <map>
#include <optional>
#include <string>

#include "core/util/http.hpp"

namespace mx::weather
{

inline constexpr const char* k_metar_url_base   = "https://aviationweather.gov/api/data/metar?format=raw&ids=";
inline constexpr const char* k_metar_source_net = "aviationweather.gov";
inline constexpr int         k_metar_keep_s     = 600;   // a METAR is kept 10 minutes

std::string metar_url_cai(const std::string& icao);
std::string metar_from_reply_cai(const std::string& body);

class metar_service_cai
{
public:
  struct result
  {
    bool        busy{ false };   // still reading
    std::string text;            // the METAR ("" with no error: the airport has none)
    std::string error;           // plain words
    std::chrono::steady_clock::time_point at{};   // when it was read
  };

  metar_service_cai() = default;
  ~metar_service_cai();
  metar_service_cai(const metar_service_cai&)            = delete;
  metar_service_cai& operator=(const metar_service_cai&) = delete;

  // Starts a request unless a fresh answer (or one being read) is there; force: always.
  void request_cai(const std::string& icao, bool force = false);
  // The state for an ICAO (none = never asked). Call every frame: it collects finished work.
  [[nodiscard]] std::optional<result> get_cai(const std::string& icao);

private:
  struct cache_entry
  {
    result                         r;
    std::future<util::http_result> job;
  };
  std::map<std::string, cache_entry> m_entries;
};

} // namespace mx::weather
