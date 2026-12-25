// =====================================================================================
// core/generate/overpass_servers.cpp
// Developer: Snagar.Dev
// build 88: see overpass_servers.hpp.
// =====================================================================================

#include "core/generate/overpass_servers.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <fstream>
#include <regex>
#include <sstream>

#include <fmt/format.h>

#include "core/generate/query_texts.hpp"
#include "core/log/log.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::generate
{

namespace
{

std::string trim_cai(const std::string& text)
{
  const auto first = text.find_first_not_of(" \t\r\n");
  if (first == std::string::npos)
    return {};
  const auto last = text.find_last_not_of(" \t\r\n");
  return text.substr(first, last - first + 1);
}

std::string status_words_cai(long status)
{
  switch (status)
  {
    case 429: return "too many requests";
    case 502: return "bad gateway";
    case 503: return "busy";
    case 504: return "gateway time-out";
    default: return {};
  }
}

} // namespace

std::string same_server_key_cai(const std::string& url)
{
  std::string key = trim_cai(url);
  // the scheme and the host are not case-sensitive; the path is kept as written
  const auto host_end = key.find('/', key.find("://") == std::string::npos ? 0 : key.find("://") + 3);
  std::transform(key.begin(), host_end == std::string::npos ? key.end() : key.begin() + static_cast<std::ptrdiff_t>(host_end), key.begin(),
                 [](unsigned char letter) { return static_cast<char>(std::tolower(letter)); });
  while (key.size() > 1 && key.back() == '/')
    key.pop_back();
  return key;
}

void drop_repeated_servers_cai(std::vector<mx::settings::overpass_server>& servers)
{
  std::vector<std::string>                   seen;
  std::vector<mx::settings::overpass_server> kept;
  for (const auto& server : servers)
  {
    const std::string key = same_server_key_cai(server.url);
    if (key.empty() || std::find(seen.begin(), seen.end(), key) != seen.end())
    {
      LOG_INFO("generate: overpass: {} is in the list already: dropped", server.url);
      continue;
    }
    seen.push_back(key);
    kept.push_back(server);
  }
  servers = std::move(kept);
}

overpass_options options_from_settings_cai(const mx::settings::settings_data& settings)
{
  overpass_options options;
  options.from_settings = true;
  std::vector<std::string> seen;   // build 91: a server written twice is asked once
  for (const auto& server : settings.overpass_servers)
  {
    if (!server.use || trim_cai(server.url).empty())
      continue;
    const std::string key = same_server_key_cai(server.url);
    if (std::find(seen.begin(), seen.end(), key) != seen.end())
      continue;
    seen.push_back(key);
    options.servers.push_back(trim_cai(server.url));
    if (settings.overpass_only_first)
      break;
  }
  options.tries            = settings.overpass_tries;
  options.retry_wait_sec   = static_cast<double>(settings.overpass_retry_wait_sec);
  options.search_limit_sec = static_cast<double>(settings.overpass_search_limit_sec);
  return options;
}

v3_overpass_import read_v3_overpass_servers_cai(const std::filesystem::path& file)
{
  v3_overpass_import result;
  std::error_code    error;
  if (file.empty() || !std::filesystem::is_regular_file(file, error))
    return result;
  std::ifstream input(file, std::ios::binary);
  if (!input)
    return result;
  std::ostringstream buffer;
  buffer << input.rdbuf();
  const std::string text = buffer.str();

  std::vector<std::string> urls;
  const auto               block_start = text.find("<overpass>");
  const auto               block_end   = text.find("</overpass>");
  if (block_start != std::string::npos && block_end != std::string::npos && block_end > block_start)
  {
    const std::string block = text.substr(block_start, block_end - block_start);
    const std::regex  url_tag(R"(<url>\s*([^<]+?)\s*</url>)");
    for (auto it = std::sregex_iterator(block.begin(), block.end(), url_tag); it != std::sregex_iterator(); ++it)
      urls.push_back(trim_cai((*it)[1].str()));
  }
  // v3's own pick first
  std::smatch match;
  if (std::regex_search(text, match, std::regex(R"(<overpass_url[^>]*>\s*([^<]+?)\s*</overpass_url>)")))
  {
    const std::string pick = trim_cai(match[1].str());
    if (!pick.empty())
    {
      urls.erase(std::remove(urls.begin(), urls.end(), pick), urls.end());
      urls.insert(urls.begin(), pick);
    }
  }
  if (std::regex_search(text, match, std::regex(R"(<setup_lock_overpass_url_to_user_pick[^>]*>\s*(true|1)\s*<)")))
    result.only_first = true;

  for (const auto& url : urls)
    if (!url.empty())
      result.servers.push_back({ url, true });
  drop_repeated_servers_cai(result.servers);   // build 91
  result.found = !result.servers.empty();
  LOG_INFO("generate: overpass: {} has {} server(s){}", util::to_utf8_cai(file.filename()), result.servers.size(),
           result.only_first ? " (locked to its first)" : "");
  return result;
}

overpass_server_tester_cai::overpass_server_tester_cai(http_fetch_fn fetch) : m_fetch(std::move(fetch)) {}

overpass_server_tester_cai::~overpass_server_tester_cai()
{
  m_stop = true;
  for (auto& worker : m_threads)
    if (worker.joinable())
      worker.join();
}

void overpass_server_tester_cai::start_cai(const std::string& url)
{
  {
    const std::lock_guard<std::mutex> lock(m_mutex);
    auto&                             state = m_states[url];
    if (state.running)
      return;
    state = { true, false, "testing..." };
  }
  if (!m_fetch)
  {
    const std::lock_guard<std::mutex> lock(m_mutex);
    m_states[url] = { false, false, "no network in this build" };
    return;
  }
  m_threads.emplace_back([this, url]() {
    const std::string  text = query_text_cai(k_text_overpass_test);
    util::http_request request;
    request.url       = url;
    request.post_body = "data=" + url_encode_cai(text);
    request.headers   = { k_overpass_post_header };
    request.timeout_s = k_overpass_test_timeout_s;
    request.max_body  = 64u * 1024u;
    request.cancel    = [this]() { return m_stop.load(); };
    log_sent_text_cai("generate: overpass test", k_text_overpass_test, url, text);
    const auto              started = std::chrono::steady_clock::now();
    const util::http_result answer  = m_fetch(request);
    const double took_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    overpass_test_state state;
    state.ok = answer.ok && answer.body.find("\"elements\"") != std::string::npos;
    if (state.ok)
      state.text = fmt::format("{} in {:.0f} ms", answer.status, took_ms);
    else if (answer.status != 0)
      state.text = fmt::format("{} {} ({:.0f} ms)", answer.status, status_words_cai(answer.status), took_ms);
    else
      state.text = answer.error.empty() ? std::string("no answer") : answer.error;
    LOG_INFO("generate: overpass test: {} -> {}", url, state.text);
    const std::lock_guard<std::mutex> lock(m_mutex);
    m_states[url] = state;
  });
}

overpass_test_state overpass_server_tester_cai::state_cai(const std::string& url) const
{
  const std::lock_guard<std::mutex> lock(m_mutex);
  auto                              it = m_states.find(url);
  return it == m_states.end() ? overpass_test_state{} : it->second;
}

} // namespace mx::generate
