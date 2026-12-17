#pragma once
// =====================================================================================
// core/db/xp_sources.hpp
// Developer: Snagar.Dev
//
// Role:
//   Which X-Plane files the database is built from, in priority order (step DB1b), and a
//   fingerprint of them, so a rebuild happens only when something changed.
//
//   apt.dat files (as v3's OptimizeAptDat):
//     * every enabled "SCENERY_PACK" line of Custom Scenery/scenery_packs.ini, top first,
//       that has "<pack>/Earth nav data/apt.dat" (paths in the file may be relative to
//       the X-Plane folder or absolute);
//     * XP12: the "*GLOBAL_AIRPORTS*" line stands for
//       Global Scenery/Global Airports/Earth nav data/apt.dat (added last when the line is
//       missing);
//     * XP11: Resources/default scenery/default apt dat/Earth nav data/apt.dat, last.
//   earth_nav.dat: Custom Data first, else Resources/default data (nav_dat_file_cai).
//
//   Fingerprint: the schema version, the X-Plane version, and the path, size and date of
//   each file above (stat only: milliseconds, no reading).
//
// Functions:
//   apt_sources_cai()       - the apt.dat files in priority order
//   sources_fingerprint_cai()
// =====================================================================================

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "core/db/xp_data_writer.hpp"   // apt_source

namespace mx::db
{

inline constexpr std::string_view k_global_airports_tag = "*GLOBAL_AIRPORTS*";

std::filesystem::path xp12_global_apt_dat_cai(const std::filesystem::path& xplane_root);
std::filesystem::path xp11_default_apt_dat_cai(const std::filesystem::path& xplane_root);

// xp_major: 11 or 12 (from XPLMGetVersions: 12xxx -> 12).
std::vector<apt_source> apt_sources_cai(const std::filesystem::path& xplane_root, int xp_major);

// Reads scenery_packs.ini text (tests): the pack paths in file order, "" for the global
// airports line.
std::vector<std::string> scenery_pack_lines_cai(std::string_view ini_text);

std::string sources_fingerprint_cai(const std::vector<apt_source>& apt, const std::filesystem::path& nav_file, int xp_major);

} // namespace mx::db
