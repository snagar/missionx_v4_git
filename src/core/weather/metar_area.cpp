// =====================================================================================
// src/core/weather/metar_area.cpp
// Developer: Snagar.Dev
//
// Role:
//   Build 73: see metar_area.hpp.
// =====================================================================================

#include "core/weather/metar_area.hpp"

#include <algorithm>
#include <cmath>

#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include "core/log/log.hpp"

namespace mx::weather
{

std::string metar_area_url_cai(const area_box& box)
{
  // aviationweather.gov: bbox = min lat, min lon, max lat, max lon
  return fmt::format("{}{:.3f},{:.3f},{:.3f},{:.3f}", k_metar_area_url_base, box.min_lat, box.min_lon, box.max_lat, box.max_lon);
}

namespace
{

std::optional<int> int_field_cai(const nlohmann::json& item, const char* key)
{
  const auto found = item.find(key);
  if (found == item.end() || !found->is_number())
    return std::nullopt;
  return static_cast<int>(std::lround(found->get<double>()));
}

std::string text_field_cai(const nlohmann::json& item, const char* key)
{
  const auto found = item.find(key);
  return found != item.end() && found->is_string() ? found->get<std::string>() : std::string{};
}

} // namespace

std::vector<station_metar> parse_metar_area_cai(const std::string& json_text, std::string& error)
{
  std::vector<station_metar> out;
  error.clear();
  if (json_text.empty())
    return out;   // no station in the box
  const auto root = nlohmann::json::parse(json_text, nullptr, false);
  if (root.is_discarded() || !root.is_array())
  {
    error = "the answer is not a list of METARs";
    return out;
  }
  for (const auto& item : root)
  {
    if (!item.is_object())
      continue;
    const auto lat = item.find("lat");
    const auto lon = item.find("lon");
    if (lat == item.end() || lon == item.end() || !lat->is_number() || !lon->is_number())
      continue;
    station_metar station;
    station.icao            = text_field_cai(item, "icaoId");
    station.lat             = lat->get<double>();
    station.lon             = lon->get<double>();
    station.raw             = text_field_cai(item, "rawOb");
    station.flight_category = text_field_cai(item, "fltCat");
    station.wind_dir_deg    = int_field_cai(item, "wdir");   // "VRB" is a text: none
    station.wind_kt         = int_field_cai(item, "wspd").value_or(0);
    station.gust_kt         = int_field_cai(item, "wgst");
    station.wind_variable   = text_field_cai(item, "wdir") == "VRB";
    // build 74: visibility (a number or a text such as "10+") and the ceiling
    if (const auto visib = item.find("visib"); visib != item.end())
    {
      if (visib->is_string())
        station.visibility = visib->get<std::string>();
      else if (visib->is_number())
        station.visibility = fmt::format("{:g}", visib->get<double>());
    }
    if (const auto clouds = item.find("clouds"); clouds != item.end() && clouds->is_array())
      for (const auto& layer : *clouds)
      {
        const std::string cover = text_field_cai(layer, "cover");
        const auto        base  = int_field_cai(layer, "base");
        if ((cover == "BKN" || cover == "OVC" || cover == "VV") && base)
        {
          station.ceiling = fmt::format("{}{:03d}", cover, *base / 100);
          break;   // the lowest comes first
        }
      }
    if (station.icao.empty())
      continue;
    out.push_back(std::move(station));
  }
  return out;
}

metar_area_service_cai::~metar_area_service_cai()
{
  if (m_job.valid())
    m_job.wait();
}

void metar_area_service_cai::request_cai(const area_box& view, bool force)
{
  if (m_job.valid())
    return;
  if (view.max_lat - view.min_lat > k_metar_area_max_deg || view.max_lon - view.min_lon > k_metar_area_max_deg)
    return;   // zoomed out too far: too many stations
  const auto now   = std::chrono::steady_clock::now();
  const bool fresh = m_read_at && now - *m_read_at < std::chrono::seconds(k_metar_area_keep_s);
  if (!force && m_area && m_area->covers_cai(view) && (fresh || !m_read_at))
    return;
  const double pad_lat = (view.max_lat - view.min_lat) * k_metar_area_pad;
  const double pad_lon = (view.max_lon - view.min_lon) * k_metar_area_pad;
  area_box     padded{ std::max(-90.0, view.min_lat - pad_lat), std::min(90.0, view.max_lat + pad_lat), std::max(-180.0, view.min_lon - pad_lon),
                       std::min(180.0, view.max_lon + pad_lon) };
  m_area                = padded;
  const std::string url = metar_area_url_cai(padded);
  LOG_INFO("metar: reading the stations in {:.2f},{:.2f} .. {:.2f},{:.2f}{}", padded.min_lat, padded.min_lon, padded.max_lat, padded.max_lon,
           force ? " (refresh)" : "");
  m_job = std::async(std::launch::async, [url] { return util::http_get_cai(url); });
}

void metar_area_service_cai::poll_cai()
{
  if (!m_job.valid() || m_job.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
    return;
  const auto answer = m_job.get();
  m_read_at         = std::chrono::steady_clock::now();
  if (!answer.ok)
  {
    m_error = answer.error;
    LOG_WARN("metar: stations: {}", m_error);
    return;   // the last stations stay
  }
  std::string parse_error;
  auto        stations = parse_metar_area_cai(answer.body, parse_error);
  if (!parse_error.empty())
  {
    m_error = parse_error;
    LOG_WARN("metar: stations: {}", m_error);
    return;
  }
  m_error.clear();
  m_stations = std::move(stations);
  LOG_INFO("metar: {} stations read", m_stations.size());
}

} // namespace mx::weather
