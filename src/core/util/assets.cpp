// =====================================================================================
// core/util/assets.cpp
// Developer: Snagar.Dev
//
// Role:
//   The plugin's asset paths (see assets.hpp).
// =====================================================================================

#include "core/util/assets.hpp"

#include <system_error>

#include "core/log/log.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::util
{

std::filesystem::path asset_path_cai(const std::filesystem::path& plugin_dir, std::string_view rel)
{
  const auto      sub     = from_utf8_cai(std::string(rel));
  const auto      current = plugin_dir / k_assets_folder / sub;
  std::error_code ec;
  if (std::filesystem::exists(current, ec))
    return current;
  const auto old = plugin_dir / sub;
  if (std::filesystem::exists(old, ec))
  {
    LOG_WARN("assets: {} is in the old place; move it to {}", to_utf8_cai(old), to_utf8_cai(current));
    return old;
  }
  return current;   // missing in both: the caller reports it with the new path
}

} // namespace mx::util
