// =====================================================================================
// src/core/util/http.cpp
// Developer: Snagar.Dev
//
// Role:
//   Build 69: see http.hpp.
// =====================================================================================

#include "core/util/http.hpp"
#include "core/util/status_board.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <mutex>
#include <vector>
#include <thread>

#include <curl/curl.h>
#include <fmt/format.h>

#include "core/info.hpp"
#include "core/log/log.hpp"

namespace mx::util
{

namespace
{

std::once_flag    g_curl_init;
std::atomic<bool> g_stopping{ false };   // build 75

// build 75: curl asks this while a request runs: non-zero ends it ("aborted by callback")
// build 83: also the request's own cancel
int progress_cb_cai(void* user, curl_off_t /*dl_total*/, curl_off_t /*dl_now*/, curl_off_t /*ul_total*/, curl_off_t /*ul_now*/)
{
  if (g_stopping.load())
    return 1;
  const auto* request = static_cast<const http_request*>(user);
  return request != nullptr && request->cancel && request->cancel() ? 1 : 0;
}

// build 83: where the answer goes, and how much of it may come
struct body_sink
{
  std::string* body{ nullptr };
  std::size_t  max_body{ k_http_max_body };
};
std::mutex     g_ca_mutex;
std::string    g_ca_file;   // build 69 fix1: UTF-8; empty = the system's certificates

std::size_t write_cb_cai(char* data, std::size_t size, std::size_t count, void* user)
{
  auto*             sink  = static_cast<body_sink*>(user);
  const std::size_t bytes = size * count;
  if (sink->body->size() + bytes > sink->max_body)
    return 0;   // too large: curl stops with CURLE_WRITE_ERROR
  sink->body->append(data, bytes);
  return bytes;
}

#if !defined(_WIN32) && !defined(__APPLE__)   // 102 fix9: Linux only (an unused function elsewhere)
// Linux: the static curl's OpenSSL may not know where this system keeps its certificates
const char* linux_ca_file_cai()
{
  static const std::array<const char*, 4> k_files = { "/etc/ssl/certs/ca-certificates.crt", "/etc/pki/tls/certs/ca-bundle.crt",
                                                      "/etc/ssl/ca-bundle.pem", "/etc/ssl/cert.pem" };
  std::error_code ec;
  for (const char* ca_file : k_files)
    if (std::filesystem::exists(ca_file, ec))
      return ca_file;
  return nullptr;
}
#endif

// build 69 fix5: one place to take certificates from ("" file = the system's store / default)
struct cert_source
{
  std::string name;   // for the log
  std::string file;
};

// One GET with one certificate source; the body and status in "out", curl's words in "detail".
CURLcode perform_once_cai(const http_request& request, const std::string& ca_file, http_result& out, std::string& detail)
{
  CURL* curl = curl_easy_init();
  if (curl == nullptr)
  {
    detail = "could not start the internet request";
    return CURLE_FAILED_INIT;
  }
  const std::string agent = std::string("Mission-X/") + mx::info::k_version;
  std::array<char, CURL_ERROR_SIZE> error_text{};   // build 69 fix1: curl's own words
  curl_easy_setopt(curl, CURLOPT_URL, request.url.c_str());
  curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, request.follow_location ? 1L : 0L);
  curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 3L);
  curl_easy_setopt(curl, CURLOPT_TIMEOUT, request.timeout_s);
  curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, std::min(request.timeout_s, request.connect_timeout_s));
  // build 70: POST when there is a body; headers; basic login
  if (request.post_body)
  {
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(request.post_body->size()));
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, request.post_body->c_str());
  }
  curl_slist* header_list = nullptr;
  for (const auto& header : request.headers)
    header_list = curl_slist_append(header_list, header.c_str());
  if (header_list != nullptr)
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, header_list);
  if (!request.login_pass.empty())
  {
    curl_easy_setopt(curl, CURLOPT_HTTPAUTH, static_cast<long>(CURLAUTH_BASIC));
    curl_easy_setopt(curl, CURLOPT_USERPWD, request.login_pass.c_str());
  }
  if (!request.verify_tls)
  {
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
  }
  curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);   // worker threads
  curl_easy_setopt(curl, CURLOPT_USERAGENT, agent.c_str());
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb_cai);
  body_sink sink{ &out.body, request.max_body };
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &sink);
  curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, error_text.data());
  curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, progress_cb_cai);   // build 75: ends at once when stopping
  curl_easy_setopt(curl, CURLOPT_XFERINFODATA, const_cast<http_request*>(&request));   // build 83: its cancel
  curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
#if defined(_WIN32)
  // Schannel: revocation "best effort" (an unreachable revocation list does not fail the request)
  curl_easy_setopt(curl, CURLOPT_SSL_OPTIONS, static_cast<long>(CURLSSLOPT_REVOKE_BEST_EFFORT | (ca_file.empty() ? CURLSSLOPT_NATIVE_CA : 0)));
#elif defined(__APPLE__)
  if (ca_file.empty())
    curl_easy_setopt(curl, CURLOPT_SSL_OPTIONS, static_cast<long>(CURLSSLOPT_NATIVE_CA));
#endif
  if (!ca_file.empty())
    curl_easy_setopt(curl, CURLOPT_CAINFO, ca_file.c_str());
  const CURLcode code = curl_easy_perform(curl);
  curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &out.status);
  curl_easy_cleanup(curl);
  curl_slist_free_all(header_list);
  detail = error_text.data();
  return code;
}

} // namespace

bool set_http_ca_file_cai(const std::filesystem::path& file)
{
  std::error_code ec;
  const bool      found = !file.empty() && std::filesystem::is_regular_file(file, ec);
  const auto      u8    = file.u8string();
  std::lock_guard lock(g_ca_mutex);
  g_ca_file = found ? std::string(u8.begin(), u8.end()) : std::string{};
  if (found)
    LOG_INFO("http: certificates from the bundle {}", g_ca_file);
  else
    LOG_INFO("http: certificates from the system (no bundle at {})", std::string(u8.begin(), u8.end()));
  return found;
}

std::string http_host_cai(const std::string& url)
{
  const std::size_t scheme = url.find("://");
  const std::size_t start  = scheme == std::string::npos ? 0 : scheme + 3;
  const std::size_t end    = url.find_first_of("/?#", start);
  return url.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

void set_http_stopping_cai(bool stopping)
{
  g_stopping.store(stopping);
  if (stopping)
    LOG_INFO("http: stopping: requests in flight end now");
}

bool http_stopping_cai()
{
  return g_stopping.load();
}

bool http_retry_worth_cai(const http_result& result, int curl_code)
{
  if (g_stopping.load())
    return false;   // build 75: no new try while stopping
  if (curl_code == CURLE_OK)
    return result.status >= 500;
  return curl_code == CURLE_COULDNT_CONNECT || curl_code == CURLE_OPERATION_TIMEDOUT || curl_code == CURLE_COULDNT_RESOLVE_HOST
         || curl_code == CURLE_RECV_ERROR || curl_code == CURLE_SEND_ERROR || curl_code == CURLE_GOT_NOTHING;
}

http_result http_get_cai(const std::string& url, long timeout_s, http_log log_mode)
{
  http_request request;
  request.url       = url;
  request.timeout_s = timeout_s;
  request.log_mode  = log_mode;
  return http_request_cai(request);
}

http_result http_request_cai(const http_request& request)
{
  // build 69 fix4: what the log may show of this request
  const std::string& url       = request.url;
  const long         timeout_s = request.timeout_s;
  const bool         quiet     = request.log_mode == http_log::quiet;
  const std::string  target    = quiet ? http_host_cai(url) + " (quiet)" : url;
  const char*        method    = request.post_body ? "POST" : "GET";
  const std::string  host      = http_host_cai(url);   // build 80: the status bar names only the host
  std::call_once(g_curl_init, [] {
    curl_global_init(CURL_GLOBAL_DEFAULT);
    const curl_version_info_data* version = curl_version_info(CURLVERSION_NOW);
    // build 75: started once, on the first request's worker thread: fine when curl says it is thread-safe
    LOG_INFO_AS("http_get_cai", "http: curl {}, TLS {}, thread-safe start: {}", version != nullptr ? version->version : "?",
                version != nullptr && version->ssl_version != nullptr ? version->ssl_version : "none",
                version != nullptr && (version->features & CURL_VERSION_THREADSAFE) != 0 ? "yes" : "NO");
  });
  if (g_stopping.load())   // build 75
  {
    http_result stopped;
    stopped.error = "Mission-X is stopping";
    return stopped;
  }
  LOG_INFO("http: {} {} (time limit {} s{}{})", method, target, timeout_s, request.post_body ? fmt::format(", body {} bytes", request.post_body->size()) : std::string{},
           request.tries > 1 ? fmt::format(", up to {} tries", request.tries) : std::string{});
  if (!request.verify_tls)
    LOG_WARN("http: {} {}: certificate checks are OFF for this request", method, target);
  if (!quiet && request.post_body)
    LOG_TRACE(network, "http: body starts: {}", request.post_body->substr(0, k_http_log_answer_chars));
  std::string bundle;
  {
    std::lock_guard lock(g_ca_mutex);
    bundle = g_ca_file;
  }
  // build 69 fix5: the certificates to try, in order. Windows / macOS: the system's store first
  // (Schannel with a bundle trusts ONLY the bundle, and Mozilla's bundle may lack a root that
  // Windows still trusts), then the bundle. Linux: the bundle first, then the system's file.
  std::vector<cert_source> sources;
#if defined(_WIN32) || defined(__APPLE__)
  sources.push_back(cert_source{ "the system's store", std::string{} });
  if (!bundle.empty())
    sources.push_back(cert_source{ "the bundle " + bundle, bundle });
#else
  if (!bundle.empty())
    sources.push_back(cert_source{ "the bundle " + bundle, bundle });
  if (const char* system_ca = linux_ca_file_cai())
    sources.push_back(cert_source{ std::string("the system's file ") + system_ca, std::string(system_ca) });
  if (sources.empty())
    sources.push_back(cert_source{ "curl's default", std::string{} });
#endif

  http_result out;
  const int   tries = std::max(1, request.tries);
  for (int try_number = 1; try_number <= tries; ++try_number)
  {
    if (try_number > 1)
    {
      LOG_INFO("http: {} {}: try {} of {} in {} s", method, target, try_number, tries, k_http_retry_pause_s);
      std::this_thread::sleep_for(std::chrono::seconds(k_http_retry_pause_s));
    }
    int last_code = CURLE_OK;
    bool done     = false;
    for (std::size_t attempt = 0; attempt < sources.size() && !done; ++attempt)
    {
      const auto&    source  = sources[attempt];
      const auto     started = std::chrono::steady_clock::now();
      std::string    detail;
      out                    = http_result{};
      const CURLcode code    = perform_once_cai(request, source.file, out, detail);
      last_code              = static_cast<int>(code);
      const long long elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count();
      if (code == CURLE_OK)
      {
        out.ok = out.status >= 200 && out.status < 300;
        if (!out.ok)
        {
          out.error = "the server answered " + std::to_string(out.status);
          status_board_instance_cai().warn_cai(fmt::format("{}: the server answered {} (try {} of {})", host, out.status, try_number, tries));   // build 80
          LOG_WARN("http: {} {} answered {} after {} ms ({} bytes), certificates: {}", method, target, out.status, elapsed_ms, out.body.size(), source.name);
        }
        else
        {
          LOG_INFO("http: {} {} answered {} after {} ms ({} bytes), certificates: {}", method, target, out.status, elapsed_ms, out.body.size(), source.name);
          status_board_instance_cai().info_cai(fmt::format("{}: {} in {} ms", host, out.status, elapsed_ms));   // build 80
        }
        if (!quiet)
          LOG_TRACE(network, "http: answer starts: {}", out.body.substr(0, k_http_log_answer_chars));
        done = true;
        continue;
      }
      if (code == CURLE_ABORTED_BY_CALLBACK)   // build 83: Cancel or stopping: no warning, no other try
      {
        out.error = g_stopping.load() ? "Mission-X is stopping" : "cancelled";
        LOG_INFO("http: {} {} {} after {} ms", method, target, out.error, elapsed_ms);
        return out;
      }
      out.error = code == CURLE_WRITE_ERROR ? std::string("the answer was too large") : std::string(curl_easy_strerror(code));
      if (code != CURLE_WRITE_ERROR && !detail.empty())
        out.error += " (" + detail + ")";
      const bool cert_problem = code == CURLE_SSL_CONNECT_ERROR || code == CURLE_PEER_FAILED_VERIFICATION || code == CURLE_SSL_CACERT_BADFILE;
      const bool try_next     = cert_problem && attempt + 1 < sources.size();
      LOG_WARN("http: {} {} failed after {} ms: curl error {}: {}; certificates: {}{}", method, target, elapsed_ms, static_cast<int>(code), out.error,
               source.name, try_next ? "; trying " + sources[attempt + 1].name : std::string{});
      if (!try_next)
      {
        status_board_instance_cai().warn_cai(fmt::format("{}: {} (try {} of {})", host, curl_easy_strerror(code), try_number, tries));   // build 80
        if (cert_problem && bundle.empty())
          out.error += ". Try a CA bundle: put cacert.pem in the plugin's assets/certs folder";
        done = true;
      }
    }
    // build 70: another try only for a network error or a 5xx answer
    if (out.ok || !http_retry_worth_cai(out, last_code))
      return out;
  }
  return out;
}

} // namespace mx::util
