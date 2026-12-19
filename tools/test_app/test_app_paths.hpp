#pragma once
// tools/test_app/test_app_paths.hpp
//
// Role:
//   The test app's folders (build 39), kept in missionx_test_paths.json next to the
//   executable:
//     xplane_root - X-Plane's folder (the database is built from it, objects, previews)
//     plugin_dir  - a folder laid out like the plugin's: assets/, db/xp_airports.db.
//                   Default: the executable's folder (tools/) is the plugin root (fix1).
//   CMake fills <executable folder>/assets from the repository after each build, so the
//   default works at once.
//
// Notes:
//   - MX_XPLANE_ROOT, when set, wins over the file's xplane_root (the CLion setup keeps working).
//   - The test app's own settings (windows, units) stay in missionx_test_app.json in the
//     working folder, as before.

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

#include <nlohmann/json.hpp>

#include "core/util/utf8_path.hpp"

namespace mx::test_app
{

inline constexpr const char* k_paths_file_name   = "missionx_test_paths.json";

struct test_app_paths
{
  std::filesystem::path exe_dir;       // where the file lives
  std::string           xplane_root;   // UTF-8, "" = not set
  std::string           plugin_dir;    // UTF-8, "" = exe_dir (tools/ is the plugin root)
  bool                  root_from_env{ false };

  [[nodiscard]] std::filesystem::path file_cai() const { return exe_dir / k_paths_file_name; }

  [[nodiscard]] std::filesystem::path plugin_dir_cai() const
  {
    return plugin_dir.empty() ? exe_dir : mx::util::from_utf8_cai(plugin_dir);
  }
  [[nodiscard]] std::filesystem::path xplane_root_cai() const { return mx::util::from_utf8_cai(xplane_root); }

  // exe_dir from argv[0]; then the file; then MX_XPLANE_ROOT.
  void load_cai(const char* argv0)
  {
    std::error_code ec;
    exe_dir = std::filesystem::weakly_canonical(std::filesystem::absolute(mx::util::from_utf8_cai(argv0 != nullptr ? argv0 : ""), ec), ec).parent_path();
    if (exe_dir.empty())
      exe_dir = std::filesystem::current_path(ec);
    std::ifstream in(file_cai());
    if (in)
    {
      const auto j = nlohmann::json::parse(in, nullptr, false);
      if (j.is_object())
      {
        xplane_root = j.value("xplane_root", std::string{});
        plugin_dir  = j.value("plugin_dir", std::string{});
      }
    }
    if (const char* root = std::getenv("MX_XPLANE_ROOT"); root != nullptr && *root != '\0')
    {
      xplane_root   = root;
      root_from_env = true;
    }
  }

  // False when the file cannot be written.
  bool save_cai() const
  {
    nlohmann::json j;
    j["xplane_root"] = xplane_root;
    j["plugin_dir"]  = plugin_dir;
    std::ofstream out(file_cai(), std::ios::trunc);
    if (!out)
      return false;
    out << j.dump(2) << '\n';
    return static_cast<bool>(out);
  }
};

} // namespace mx::test_app
