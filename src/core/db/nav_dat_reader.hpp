#pragma once
// =====================================================================================
// core/db/nav_dat_reader.hpp
// Developer: Snagar.Dev
//
// Role:
//   Reads X-Plane's earth_nav.dat (format 1150 / 1200) for the navaids v3 kept in its
//   xp_loc table (step DB1a): NDB (2), VOR (3), ILS localizer (4), LOC (5), DME (12, 13),
//   SBAS/GBAS approach path (14) and GLS (15). Glide slopes and markers are skipped.
//
//   Row layout (all of these rows):
//     code lat lon elev_ft freq range_or_class value ident terminal_or_airport region name... type
//   "value" is the VOR slaved variation, the localizer course, the DME bias or the final
//   approach course (with the glide path in front for GLS: "300270.12" = 3.00 deg, 270.12).
//
//   nav_dat_file_cai() picks "Custom Data/earth_nav.dat" when it exists, else
//   "Resources/default data/earth_nav.dat" (as v3).
// =====================================================================================

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>

#include "core/db/apt_dat_reader.hpp"   // k_apt_read_block

namespace mx::db
{

struct nav_record
{
  int         code{ 0 };
  std::string type;              // last word: NDB, VOR, VOR-DME, ILS-cat-I, LOC, DME, LPV, GLS ...
  double      lat{ 0.0 }, lon{ 0.0 };
  int         elev_ft{ 0 };
  int         freq{ 0 };         // as in the file: VOR/ILS in 10 kHz (11030 = 110.30 MHz), NDB in kHz, channel for 14/15
  int         range_nm{ 0 };     // range, or the class for NDB/VOR/DME
  double      bearing_deg{ 0.0 };   // localizer / approach course (true), VOR variation, DME bias
  double      glide_deg{ 0.0 };     // GLS only
  std::string ident;
  std::string icao;              // airport for 4/5/12/13/14/15 (when not "ENRT"), terminal region otherwise
  std::string region;
  std::string name;              // NDB/VOR/DME name; for 4/5/14/15 the runway
};

struct nav_read_stats
{
  std::uint64_t lines{ 0 };
  std::uint64_t records{ 0 };
  std::uint64_t bad_lines{ 0 };
  bool          stopped{ false };
};

using nav_sink = std::function<bool(nav_record&& rec)>;

bool read_nav_dat_text_cai(std::string_view text, const nav_sink& sink, nav_read_stats& stats, const std::atomic<bool>* stop = nullptr);
bool read_nav_dat_file_cai(const std::filesystem::path& file, const nav_sink& sink, nav_read_stats& stats, const std::atomic<bool>* stop = nullptr,
                           std::size_t block_size = k_apt_read_block);

// The earth_nav.dat X-Plane uses (Custom Data first).
std::filesystem::path nav_dat_file_cai(const std::filesystem::path& xplane_root);

} // namespace mx::db
