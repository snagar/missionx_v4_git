#pragma once
// =====================================================================================
// core/util/assets.hpp
// Developer: Snagar.Dev
//
// Role:
//   Where the plugin's own files are (M1a-2): <plugin folder>/assets/<what>. Fonts and the
//   mission schema moved there from the plugin folder's top; for one release the old
//   place is still used when the new one is missing (asset_path_cai logs which).
//
//   assets/fonts/  assets/schema/  assets/world/world.bin  assets/random_pack.zip
//   (later: assets/images/, assets/textures/, assets/sounds/)
// =====================================================================================

#include <filesystem>
#include <string_view>

namespace mx::util
{

inline constexpr const char* k_assets_folder = "assets";

// <plugin>/assets/<rel>; when it does not exist and <plugin>/<rel> does (the layout before
// M1a-2), that one (with a log line asking to move it).
std::filesystem::path asset_path_cai(const std::filesystem::path& plugin_dir, std::string_view rel);

} // namespace mx::util
