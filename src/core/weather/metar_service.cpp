// =====================================================================================
// src/core/weather/metar_service.cpp
// Developer: Snagar.Dev
//
// Role:
//   Build 69: see metar_service.hpp.
// =====================================================================================

#include "core/weather/metar_service.hpp"

#include <cctype>

#include "core/log/log.hpp"

namespace mx::weather
{

std::string metar_url_cai(const std::string& icao)
{
  std::string id;
  for (const char letter : icao)
    if (std::isalnum(static_cast<unsigned char>(letter)) != 0)
      id += static_cast<char>(std::toupper(static_cast<unsigned char>(letter)));
  return std::string(k_metar_url_base) + id;
}

std::string metar_from_reply_cai(const std::string& body)
{
  // the first non-empty line, trimmed ("METAR KPDX 241053Z ..." or "KPDX 241053Z ...")
  std::size_t at = 0;
  while (at < body.size())
  {
    std::size_t end = body.find('\n', at);
    if (end == std::string::npos)
      end = body.size();
    std::string line = body.substr(at, end - at);
    while (!line.empty() && std::isspace(static_cast<unsigned char>(line.back())) != 0)
      line.pop_back();
    std::size_t first = 0;
    while (first < line.size() && std::isspace(static_cast<unsigned char>(line[first])) != 0)
      ++first;
    line.erase(0, first);
    if (!line.empty() && line.front() != '<')   // not an HTML error page
      return line;
    at = end + 1;
  }
  return {};
}

metar_service_cai::~metar_service_cai()
{
  // finish the requests in flight (each ends within k_http_timeout_s)
  for (auto& [icao, entry] : m_entries)
    if (entry.job.valid())
      entry.job.wait();
}

void metar_service_cai::request_cai(const std::string& icao, bool force)
{
  if (icao.empty())
    return;
  auto& entry = m_entries[icao];
  if (entry.r.busy)
    return;
  const auto now = std::chrono::steady_clock::now();
  if (!force && entry.r.at != std::chrono::steady_clock::time_point{} && now - entry.r.at < std::chrono::seconds(k_metar_keep_s))
  {
    LOG_TRACE(weather, "metar: {} kept (read {} s ago)", icao, std::chrono::duration_cast<std::chrono::seconds>(now - entry.r.at).count());
    return;
  }
  LOG_INFO("metar: reading {} from {}{}", icao, k_metar_source_net, force ? " (refresh)" : "");
  entry.r.busy  = true;
  entry.r.error.clear();
  const std::string url = metar_url_cai(icao);
  entry.job = std::async(std::launch::async, [url] { return util::http_get_cai(url); });
}

std::optional<metar_service_cai::result> metar_service_cai::get_cai(const std::string& icao)
{
  const auto found = m_entries.find(icao);
  if (found == m_entries.end())
    return std::nullopt;
  auto& entry = found->second;
  if (entry.r.busy && entry.job.valid() && entry.job.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
  {
    const auto answer = entry.job.get();
    entry.r.busy     = false;
    entry.r.at       = std::chrono::steady_clock::now();
    if (answer.ok)
    {
      entry.r.text = metar_from_reply_cai(answer.body);
      entry.r.error.clear();
      if (entry.r.text.empty())
        LOG_INFO("metar: {}: none on {}", icao, k_metar_source_net);
      else
        LOG_INFO("metar: {}: {}", icao, entry.r.text);
    }
    else
    {
      entry.r.error = answer.error;   // the last good METAR stays
      LOG_WARN("metar: {}: {}", icao, answer.error);
    }
  }
  return entry.r;
}

} // namespace mx::weather
