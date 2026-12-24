#pragma once
// =====================================================================================
// src/core/weather/metar_area.hpp
// Developer: Snagar.Dev
//
// Role:
//   Build 73: the METARs of every station in a map area (aviationweather.gov, JSON), for the
//   map's weather part: flight category, wind, the raw METAR. External data: X-Plane's own
//   weather may differ (the UI says so). One read at a time on a worker thread; an area is
//   kept k_metar_area_keep_s and read again only when the view leaves it or it gets old.
//
// Classes / functions:
//   metar_area_url_cai()     - the request URL for a box
//   parse_metar_area_cai()   - the stations from the JSON answer
//   metar_area_service_cai   - requests, the last area, its stations
// =====================================================================================

#include <chrono>
#include <future>
#include <optional>
#include <string>
#include <vector>

#include "core/util/http.hpp"

namespace mx::weather
{

inline constexpr const char* k_metar_area_url_base = "https://aviationweather.gov/api/data/metar?format=json&bbox=";
inline constexpr int         k_metar_area_keep_s   = 600;    // an area is read again after 10 minutes
inline constexpr double      k_metar_area_max_deg  = 20.0;   // a larger view is not read (too many stations)
inline constexpr double      k_metar_area_pad      = 0.25;   // the read box: this much larger on each side

struct station_metar
{
  std::string         icao;
  double              lat{ 0.0 };
  double              lon{ 0.0 };
  std::string         raw;                // the METAR as sent
  std::string         flight_category;    // "VFR", "MVFR", "IFR", "LIFR", "" = unknown
  std::optional<int>  wind_dir_deg;       // true; none = variable or calm
  int                 wind_kt{ 0 };
  std::optional<int>  gust_kt;
  bool                wind_variable{ false };   // build 74: "VRB"
  std::string         ceiling;                  // build 74: the lowest BKN / OVC / VV layer: "BKN025" ("" = none)
  std::string         visibility;               // build 74: as sent, "10+" (statute miles in the US)
};

struct area_box
{
  double min_lat{ 0.0 }, max_lat{ 0.0 }, min_lon{ 0.0 }, max_lon{ 0.0 };
  [[nodiscard]] bool covers_cai(const area_box& inner) const
  {
    return inner.min_lat >= min_lat && inner.max_lat <= max_lat && inner.min_lon >= min_lon && inner.max_lon <= max_lon;
  }
};

std::string                metar_area_url_cai(const area_box& box);
std::vector<station_metar> parse_metar_area_cai(const std::string& json_text, std::string& error);

class metar_area_service_cai
{
public:
  metar_area_service_cai() = default;
  ~metar_area_service_cai();
  metar_area_service_cai(const metar_area_service_cai&)            = delete;
  metar_area_service_cai& operator=(const metar_area_service_cai&) = delete;

  // the view's box: read it (padded) unless the last area covers it and is fresh, or a read runs
  void request_cai(const area_box& view, bool force = false);
  // collects a finished read; call every frame
  void poll_cai();
  [[nodiscard]] const std::vector<station_metar>& stations_cai() const { return m_stations; }
  [[nodiscard]] bool                              busy_cai() const { return m_job.valid(); }
  [[nodiscard]] const std::string&                error_cai() const { return m_error; }
  [[nodiscard]] std::optional<std::chrono::steady_clock::time_point> read_at_cai() const { return m_read_at; }

private:
  std::future<util::http_result>                       m_job;
  std::optional<area_box>                              m_area;   // asked or read
  std::optional<std::chrono::steady_clock::time_point> m_read_at;
  std::vector<station_metar>                           m_stations;
  std::string                                          m_error;
};

} // namespace mx::weather
