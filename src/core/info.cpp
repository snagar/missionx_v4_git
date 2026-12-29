// =====================================================================================
// core/info.cpp
// Developer: Snagar.Dev
//
// Role:
//   The version text (see info.hpp). The build time comes from core/build_time.hpp,
//   which CMake writes on every build, so this file is compiled again every time.
// =====================================================================================

#include "core/info.hpp"

#include <string_view>

#include <fmt/format.h>

#include "core/build_time.hpp"
#include "core/sha.hpp"

namespace mx::info
{

// The full version text.
// build 100: " - INTERNAL BUILD" in the developer's internal build (CMake MX_INTERNAL), else ""
const char* internal_mark_cai()
{
#if defined(MX_INTERNAL) && MX_INTERNAL
  return " - INTERNAL BUILD";
#else
  return "";
#endif
}

namespace
{
// "v4.0.0 alpha build 102 fix 21" (102 fix21: the stage after the version)
std::string version_core_cai()
{
  const std::string stage = std::string_view(k_stage).empty() ? std::string{} : fmt::format(" {}", k_stage);
  const std::string fix   = k_fix > 0 ? fmt::format(" fix {}", k_fix) : std::string{};
  return fmt::format("v{}{} build {}{}{}", k_version, stage, k_build, fix, internal_mark_cai());
}
} // namespace

std::string version_text_cai()
{
  return fmt::format("{} ({}, {})", version_core_cai(), MX_GIT_SHA, MX_BUILD_TIME);
}

std::string short_version_text_cai()
{
  return version_core_cai();   // build 100
}

std::string stage_suffix_cai()
{
  return std::string_view(k_stage).empty() ? std::string{} : fmt::format(" ({})", k_stage);
}

} // namespace mx::info
