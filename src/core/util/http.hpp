#pragma once
// =====================================================================================
// src/core/util/http.hpp
// Developer: Snagar.Dev
//
// Role:
//   Build 69: the one shared HTTP function (curl, already linked into mx_core). A blocking
//   GET with a time limit: call it from a worker thread, never from the main / UI thread.
//   HTTPS: build 69 fix5: the certificates are tried in order until one works: Windows / macOS
//   the system's store, then the CA bundle (assets/certs/cacert.pem, the Mozilla bundle from
//   https://curl.se/ca/cacert.pem, MPL 2.0); Linux the bundle, then the system's CA file.
//   (Schannel with a bundle trusts only the bundle.) On Windows
//   (Schannel) a certificate whose revocation list cannot be reached is still accepted
//   ("best effort"), a common cause of "SSL connect error" behind firewalls and proxies.
//   Errors carry curl's detailed message.
//
// Functions:
//   http_get_cai() - GET a URL; the body, the HTTP status, or an error in plain words.
// =====================================================================================

#include <cstddef>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace mx::util
{

inline constexpr long        k_http_timeout_s         = 10;   // the whole request
inline constexpr long        k_http_connect_timeout_s = 5;
inline constexpr std::size_t k_http_max_body          = 1024 * 1024;   // larger answers are cut (and reported)
inline constexpr std::size_t k_http_log_answer_chars  = 200;   // build 69 fix4: trace "network" shows this much of an answer
inline constexpr const char* k_http_ca_asset          = "certs/cacert.pem";   // build 69 fix1: under the plugin's assets

struct http_result
{
  bool        ok{ false };     // the request worked and the status is 2xx
  long        status{ 0 };     // HTTP status (0 = no answer)
  std::string body;
  std::string error;           // plain words when !ok
};

// build 69 fix4: how much a request writes to the log. "quiet" for anything secret (a Designer
// access code in the URL or the answer): only the host, the status, the size and the time;
// never the full URL, never the answer.
enum class http_log
{
  full,
  quiet,
};

inline constexpr int k_http_retry_pause_s = 2;   // build 70: the wait between retries (none before the first try)

// build 70: everything a request can set (as v3's curl_request_data). POST is only a
// condition: a post_body means POST with that body, none means GET.
struct http_request
{
  std::string                url;
  std::optional<std::string> post_body;           // set: POST (an empty string is an empty POST)
  std::vector<std::string>   headers;             // "Content-Type: application/x-www-form-urlencoded"
  std::string                login_pass;          // basic auth "user:password" (never logged)
  long                       timeout_s{ k_http_timeout_s };
  long                       connect_timeout_s{ k_http_connect_timeout_s };
  bool                       follow_location{ true };
  int                        tries{ 1 };          // more: retried after a network error or a 5xx answer
  http_log                   log_mode{ http_log::full };
  bool                       verify_tls{ true };  // off only on purpose: every such request logs a warning
  // build 83: the caller's Cancel (checked several times a second, like stopping); empty = none
  std::function<bool()>      cancel;
  std::size_t                max_body{ k_http_max_body };   // build 83: larger answers are cut (Overpass needs more)
};

http_result http_request_cai(const http_request& request);

// GET with the defaults (the METAR uses this)
http_result http_get_cai(const std::string& url, long timeout_s = k_http_timeout_s, http_log log_mode = http_log::full);

// build 70: true for answers worth another try: no answer / network errors, and 5xx
bool http_retry_worth_cai(const http_result& result, int curl_code);

// build 75: the plugin is stopping: requests in flight end at once (curl checks this several
// times a second), no new try starts. Set on disable / stop, cleared on enable.
void set_http_stopping_cai(bool stopping);
[[nodiscard]] bool http_stopping_cai();

// build 69 fix4: "https://host:port/path?query" -> "host:port" (for quiet log lines)
std::string http_host_cai(const std::string& url);

// build 69 fix1: the CA bundle to use (set once at start; a missing file is ignored and the
// system's certificates are used). Returns true when the file exists.
bool set_http_ca_file_cai(const std::filesystem::path& file);

} // namespace mx::util
