#pragma once
// =====================================================================================
// core/info.hpp
// Developer: Snagar.Dev
//
// Role:
//   The plugin's name, version and build number (CODING_STANDARD 14).
//   k_build goes up by 1 with every build zip, k_fix with every fix zip of it (back to 0 on a new build), so the running build is always visible:
//   the UI shows "v4.0.0 build 7 (abc1234, 2026-12-10 00:55)" and the log starts with it.
//
// Functions:
//   version_text_cai() - the full text above (with the git SHA and the build time).
//   short_version_text_cai() - "v4.0.0 build 84" (build 84: the end user screens)
//   stage_suffix_cai() - 102 fix21: " (alpha)" while k_stage is set, else "" (for titles)
//
//   102 fix21: k_stage ("alpha", later "beta") is in every version text, so no one takes a test
//   build for a release. It is "" only for a release: the CI refuses a release tag while it is set.
// =====================================================================================

#include <string>

namespace mx::info
{

inline constexpr const char* k_plugin_id   = "missionx_v4";
inline constexpr const char* k_plugin_name = "Mission-X v4";
inline constexpr const char* k_version     = "4.0.0";
inline constexpr const char* k_stage       = "alpha";   // 102 fix21: "" for a release only
inline constexpr int         k_build       = 102;
inline constexpr int         k_fix         = 23;   // 0 = the build itself; N = its fixN zip (shown as "fix N")

// "v4.0.0 build 49 fix 1 (abc1234, 2026-12-10 00:55)": version, build, git SHA, build time.
std::string version_text_cai();
// build 84: "v4.0.0 build 84" ("v4.0.0 build 84 fix 1"): the end user screens
std::string short_version_text_cai();
// build 100: " - INTERNAL BUILD" in the internal build (CMake MX_INTERNAL), else ""
const char* internal_mark_cai();
// 102 fix21: " (alpha)" while k_stage is set, else ""
std::string stage_suffix_cai();

} // namespace mx::info
