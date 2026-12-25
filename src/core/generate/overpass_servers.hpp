#pragma once
// =====================================================================================
// core/generate/overpass_servers.hpp
// Developer: Snagar.Dev
//
// Role (build 88):
//   The Overpass servers the pilot set in Settings > Generate:
//   - options_from_settings_cai: the ticked servers in order (only the first ticked one when
//     "Use only the first ticked server" is on), the tries, the wait after 429 and the
//     search's time limit, for overpass_source_cai::set_options_cai.
//   - read_v3_overpass_servers_cai: v3's list from Output/preferences/missionx_pref_v3.xml
//     (<overpass><url>...</url></overpass>; v3's own pick, <overpass_url>, comes first and its
//     "lock to my pick" becomes "Use only the first ticked server").
//   - overpass_server_tester_cai: the "Test" button: sends the tiny "overpass_test" query in
//     the background and keeps one line per server ("200 in 380 ms", "429 too many requests").
// =====================================================================================

#include <atomic>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "core/generate/overpass_source.hpp"
#include "core/settings/settings.hpp"

namespace mx::generate
{

inline constexpr const char* k_v3_preferences_file = "missionx_pref_v3.xml";   // in <XP>/Output/preferences
inline constexpr long        k_overpass_test_timeout_s = 8;

overpass_options options_from_settings_cai(const mx::settings::settings_data& settings);

// build 91: one address however it is written ("HTTP://LocalHost:8080/api/interpreter/" =
// "http://localhost:8080/api/interpreter"), and a list without repeats (the first one stays)
std::string same_server_key_cai(const std::string& url);
void        drop_repeated_servers_cai(std::vector<mx::settings::overpass_server>& servers);

struct v3_overpass_import
{
  bool                                       found{ false };   // the file was read and had servers
  std::vector<mx::settings::overpass_server> servers;
  bool                                       only_first{ false };
};
v3_overpass_import read_v3_overpass_servers_cai(const std::filesystem::path& file);

// One server's test, for the Settings row.
struct overpass_test_state
{
  bool        running{ false };
  bool        ok{ false };
  std::string text;   // "" = not tested
};

class overpass_server_tester_cai
{
public:
  explicit overpass_server_tester_cai(http_fetch_fn fetch);
  ~overpass_server_tester_cai();
  overpass_server_tester_cai(const overpass_server_tester_cai&)            = delete;
  overpass_server_tester_cai& operator=(const overpass_server_tester_cai&) = delete;

  void                              start_cai(const std::string& url);   // ignored while that server is being tested
  [[nodiscard]] overpass_test_state state_cai(const std::string& url) const;

private:
  http_fetch_fn                              m_fetch;
  mutable std::mutex                         m_mutex;
  std::map<std::string, overpass_test_state> m_states;
  std::vector<std::thread>                   m_threads;
  std::atomic<bool>                          m_stop{ false };
};

} // namespace mx::generate
