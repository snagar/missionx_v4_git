#pragma once
// =====================================================================================
// core/db/xp_data_writer.hpp
// Developer: Snagar.Dev
//
// Role:
//   Fills the xp_ tables from apt.dat and earth_nav.dat (step DB1a). Each airport is
//   corrected in memory before its one insert (v3 did these as later SQL passes):
//     * position: datum_lat/datum_lon, else runway middle, helipad, ramp (no position:
//       the airport is skipped and counted)
//     * icao: 1302 icao_code when given, else the header ident
//     * duplicates (v3 rule): an airport with the same ICAO as one already written,
//       less than k_duplicate_airport_nm away or in the same whole degree, is skipped.
//       Files are added in scenery priority order, so the higher pack wins.
//     * the summary columns (runways by surface, ramps by kind, helipads, oil rig)
//       and the rank used by the map.
//
//   Use: begin_cai(), then add_apt_dat_*_cai() per file in priority order,
//   add_nav_dat_*_cai(), finish_cai(). Each file is one transaction.
//
// Pure helpers (tested): is_hard_surface_cai(), summarize_airport_cai(), rank_airport_cai().
// =====================================================================================

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "core/db/apt_dat_reader.hpp"
#include "core/db/nav_dat_reader.hpp"
#include "core/db/sqlite_db.hpp"

namespace mx::db
{

inline constexpr double k_duplicate_airport_nm = 2.4;   // v3: same ICAO closer than this is the same airport

// Rank (0..5): which airports the map shows at which zoom. Landing lengths in meters.
inline constexpr int k_rank_major_rw_m      = 3000;
inline constexpr int k_rank_major_terminal  = 20;    // terminal/airline ramps
inline constexpr int k_rank_large_rw_m      = 2400;
inline constexpr int k_rank_large_terminal  = 5;
inline constexpr int k_rank_large_jet_ramps = 10;
inline constexpr int k_rank_medium_rw_m     = 1800;
inline constexpr int k_rank_small_rw_m      = 1000;
inline constexpr int k_rank_small_ramps     = 10;

struct apt_source
{
  std::filesystem::path file;
  std::string           pack;              // scenery pack folder name (for the log and the pack column)
  bool                  is_custom{ false };
};

struct airport_summary
{
  int         rw_count{ 0 };
  int         rw_min_m{ 0 };
  int         rw_max_m{ 0 };
  double      rw_max_width_m{ 0.0 };
  int         rw_land_max_m{ 0 };
  int         rw_hard_max_m{ 0 };
  int         rw_hard{ 0 }, rw_dirt_gravel{ 0 }, rw_grass{ 0 }, rw_water{ 0 }, rw_other{ 0 };
  int         helipads{ 0 };
  bool        is_oilrig{ false };
  int         ramp_count{ 0 };
  int         ramp_helos{ 0 }, ramp_planes{ 0 }, ramp_props{ 0 }, ramp_turboprops{ 0 }, ramp_jet_heavy{ 0 }, ramp_fighters{ 0 };
  int         ramp_terminal{ 0 }, ramp_cargo{ 0 }, ramp_military{ 0 };
  std::string ramp_max_width_code;
  int         rank{ 0 };
};

// Counters another thread may read while a build runs (the Settings page, DB1b).
struct xp_live_counters
{
  std::atomic<std::uint64_t> airports{ 0 };
  std::atomic<std::uint64_t> duplicates{ 0 };
  std::atomic<std::uint64_t> ils{ 0 };       // navaid rows 4 (ILS) and 5 (LOC)
  std::atomic<std::uint64_t> navaids{ 0 };   // all navaids, ILS included
};

struct xp_build_stats
{
  std::uint64_t files{ 0 };
  std::uint64_t lines{ 0 };
  std::uint64_t airports_read{ 0 };
  std::uint64_t airports_written{ 0 };
  std::uint64_t duplicates{ 0 };
  std::uint64_t no_position{ 0 };
  std::uint64_t bad_lines{ 0 };
  std::uint64_t navaids{ 0 };
  std::uint64_t ils{ 0 };
  std::uint64_t failed_files{ 0 };
  double        read_ms{ 0.0 };    // apt.dat reading (total time minus writing)
  double        write_ms{ 0.0 };   // apt.dat inserts
  double        nav_ms{ 0.0 };     // earth_nav.dat, read + write
  double        index_ms{ 0.0 };
};

// Asphalt / concrete, including the XP12 variants (20..38 asphalt, 50..57 concrete).
bool            is_hard_surface_cai(int surface);
airport_summary summarize_airport_cai(const apt_airport& airport);
int             rank_airport_cai(airport_type type, const airport_summary& s);

class xp_data_writer
{
public:
  explicit xp_data_writer(database& db, xp_live_counters* live = nullptr) : m_db(db), m_live(live) {}

  // Creates the xp_ tables (dropping old ones). fast_build: write pragmas for a database
  // that is only being built (no fsync; a crash loses the build, not user data).
  bool begin_cai(bool fast_build);

  bool add_apt_dat_file_cai(const apt_source& src, const std::atomic<bool>* stop = nullptr);
  bool add_apt_dat_text_cai(std::string_view text, const apt_source& src);
  bool add_nav_dat_file_cai(const std::filesystem::path& file, const std::atomic<bool>* stop = nullptr);
  bool add_nav_dat_text_cai(std::string_view text);

  // Indexes and the mx_meta rows (xp_schema, xp_built_utc, xp_airports, xp_ils, xp_navaids).
  bool finish_cai();

  [[nodiscard]] const xp_build_stats& stats_cai() const { return m_stats; }

private:
  bool prepare_cai();
  bool write_airport_cai(apt_airport&& airport, const apt_source& src);
  bool write_navaid_cai(nav_record&& rec);
  bool is_duplicate_cai(const std::string& icao, double lat, double lon) const;
  void undo_file_cai(const xp_build_stats& before);   // a file that rolled back: forget its airports

  database&         m_db;
  xp_live_counters* m_live{ nullptr };
  xp_build_stats    m_stats;
  std::int64_t   m_next_icao_id{ 1 };
  std::int64_t   m_next_nav_id{ 1 };
  bool           m_ready{ false };

  // ICAO -> positions already written (duplicate check).
  std::unordered_map<std::string, std::vector<std::pair<double, double>>> m_written;
  std::vector<std::string> m_file_icaos;   // written from the current file (undo_file_cai)
  std::unordered_map<std::string, std::int64_t> m_pack_ids;   // pack name -> xp_packs.pack_id
  std::int64_t pack_id_cai(const apt_source& src);
  std::unordered_map<std::string, std::int64_t> m_country_ids;     // country name -> xp_countries.country_id
  std::vector<std::string>                      m_file_countries;  // added by the current file (undo_file_cai)
  std::optional<std::int64_t> country_id_cai(std::string_view name);

  statement m_ins_airport, m_ins_airport_rtree, m_ins_runway, m_ins_helipad, m_ins_ramp, m_ins_meta, m_ins_freq, m_ins_navaid, m_ins_navaid_rtree, m_ins_pack, m_ins_country;
};

} // namespace mx::db
