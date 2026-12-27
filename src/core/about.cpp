// =====================================================================================
// core/about.cpp
// Developer: Snagar.Dev
// build 80: see about.hpp.
// =====================================================================================

#include "core/about.hpp"

#include <curl/curl.h>
#include <fmt/format.h>
#include <loguru.hpp>
#include <nlohmann/json.hpp>
#include <sqlite3.h>

namespace mx::about
{
namespace
{
constexpr const char* k_unknown_version = "—";
}

std::string internet_text_cai()
{
  const curl_version_info_data* version = curl_version_info(CURLVERSION_NOW);
  if (version == nullptr)
    return "curl";
  return fmt::format("curl {}, {}", version->version, version->ssl_version != nullptr ? version->ssl_version : "no TLS");
}

std::vector<library_info> core_libraries_cai()
{
  std::vector<library_info>     list;
  const curl_version_info_data* curl = curl_version_info(CURLVERSION_NOW);
  list.push_back({ "libcurl", curl != nullptr ? curl->version : k_unknown_version, "curl (MIT style)", "internet requests" });
  if (curl != nullptr && curl->ssl_version != nullptr)
  {
    // "OpenSSL/3.0.15" -> OpenSSL, 3.0.15 (fix1: name and version apart)
    const std::string tls   = curl->ssl_version;
    const auto        slash = tls.find('/');
    const std::string name  = tls.substr(0, slash);
    const std::string licence = name.find("OpenSSL") != std::string::npos ? "Apache 2.0" : name.find("Schannel") != std::string::npos ? "part of Windows" : k_unknown_version;
    list.push_back({ name, slash == std::string::npos ? std::string(k_unknown_version) : tls.substr(slash + 1), licence, "HTTPS (TLS)" });
  }
  if (curl != nullptr && curl->libz_version != nullptr)
    list.push_back({ "zlib", curl->libz_version, "zlib licence", "compressed answers" });
  list.push_back({ "SQLite", sqlite3_libversion(), "public domain", "airport and navaid database" });
  list.push_back({ "nlohmann json", fmt::format("{}.{}.{}", NLOHMANN_JSON_VERSION_MAJOR, NLOHMANN_JSON_VERSION_MINOR, NLOHMANN_JSON_VERSION_PATCH), "MIT", "mission and settings files" });
  list.push_back({ "json-schema-validator", k_unknown_version, "MIT", "mission checks" });
  list.push_back({ "Ed25519 (Snagar.Dev)", "1", "public domain", "Designer access codes" });   // build 100
  list.push_back({ "fmt", fmt::format("{}.{}.{}", FMT_VERSION / 10000, FMT_VERSION / 100 % 100, FMT_VERSION % 100), "MIT", "text" });
  list.push_back({ "loguru", fmt::format("{}.{}.{}", LOGURU_VERSION_MAJOR, LOGURU_VERSION_MINOR, LOGURU_VERSION_PATCH), "public domain", "log" });
  return list;
}

} // namespace mx::about
