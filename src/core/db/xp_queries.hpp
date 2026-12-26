#pragma once
// =====================================================================================
// core/db/xp_queries.hpp
// Developer: Snagar.Dev
//
// Role:
//   Read-only questions to the xp_ tables (step DB2), for the template finders and the map.
//   Each thread opens its own reader (open_reader_cai) on the database file; the build
//   worker never blocks it (WAL journal).
//
//   Plane categories (Templates v4: v3's list + two airliner sizes). What an airport needs
//   for each (named constants below; lengths are landing lengths):
//     helos           anything: airports, heliports, helipads, oil rigs
//     props           a land runway >= k_need_props_rw_m (any surface)
//     prop_floats     a water runway
//     turboprops      a land runway >= k_need_turboprops_rw_m
//     jets            a hard runway >= k_need_jets_rw_m
//     airliner        a hard runway >= k_need_airliner_rw_m and a jet/heavy or airline ramp
//     heavy_airliner  a hard runway >= k_need_heavy_rw_m, >= k_need_heavy_width_m wide, and a
//                     ramp of ICAO code E/F (or, with no 1301 codes, a jet/heavy ramp)
//
// Functions:
//   plane_category_from_text_cai() / plane_category_text_cai()  (v3 "ga_floats", "heavy" read too)
//   category_condition_sql_cai()   - the WHERE part for a category (columns of xp_airports a)
//   xp_queries_cai::airports_near_cai()     - min..max nm from a point, nearest first
//   xp_queries_cai::random_airport_near_cai()
//   xp_queries_cai::airport_by_icao_cai()   - the nearest one when an ICAO is used twice
//   xp_queries_cai::airports_in_box_cai()   - the map: highest rank first
//   xp_queries_cai::runways_cai(), ramps_cai(), ils_cai()
// =====================================================================================

#include <cstdint>
#include <filesystem>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/db/sqlite_db.hpp"

namespace mx::db
{

inline constexpr int    k_need_props_rw_m       = 300;
inline constexpr int    k_need_turboprops_rw_m  = 800;
inline constexpr int    k_need_jets_rw_m        = 1200;
inline constexpr int    k_need_airliner_rw_m    = 1800;
inline constexpr int    k_need_heavy_rw_m       = 2500;
inline constexpr double k_need_heavy_width_m    = 45.0;
inline constexpr int    k_query_default_limit   = 500;    // rows a query returns at most
inline constexpr int    k_box_default_limit     = 2000;   // the map's dots at most
inline constexpr double k_default_airport_find_margin_deg = 0.1;     // build 37: airports whose centre is this near (the R-tree holds centres)
inline constexpr double k_default_airport_find_radius_m   = 300.0;   // a heliport / seaplane base without boundary or runway: this close

enum class plane_category
{
  helos,
  props,
  prop_floats,
  turboprops,
  jets,
  airliner,
  heavy_airliner,
};

std::optional<plane_category> plane_category_from_text_cai(std::string_view text);
const char*                   plane_category_text_cai(plane_category category);
std::string                   category_condition_sql_cai(plane_category category);

struct airport_row
{
  std::int64_t id{ 0 };
  std::string  icao;
  std::string  name;
  int          ap_type{ 1 };     // 1 land, 16 seaplane base, 17 heliport
  double       lat{ 0.0 }, lon{ 0.0 };
  int          elev_ft{ 0 };
  int          rw_max_m{ 0 };
  int          helipads{ 0 };
  bool         is_oilrig{ false };
  bool         is_custom{ false };
  int          rank{ 0 };
  bool         has_ils{ false };      // build 38: an ILS or LOC lists this airport
  std::string  country;               // "" = unknown
  int          rw_hard_max_m{ 0 };    // longest hard runway (0 = none)
  int          airliner_ramps{ 0 };   // build 94: jet / heavy and terminal ramps
  double       distance_nm{ 0.0 };   // from the query's point (0 for box/ICAO without a point)
  double       bearing_deg{ 0.0 };
};

struct runway_row
{
  std::int64_t airport_id{ 0 };   // build 40: filled by runways_in_box_cai()
  int         code{ 100 };
  std::string end1, end2;
  double      lat1{ 0.0 }, lon1{ 0.0 }, lat2{ 0.0 }, lon2{ 0.0 };
  int         length_m{ 0 }, landing_m{ 0 };
  double      width_m{ 0.0 };
  int         surface{ 0 };
};

struct ramp_row
{
  std::int64_t airport_id{ 0 };   // build 41: filled by ramps_in_box_cai()
  std::string name;
  double      lat{ 0.0 }, lon{ 0.0 }, heading_deg{ 0.0 };
  std::string for_planes;
  std::string width_code;
  bool        is_helipad{ false };
  double      size_m{ 0.0 };   // build 89: a helipad's length or width, the larger (0 = not known)
  // build 92: apt.dat 1300 / 1301 (empty when the file has none; helipads: "", "general_aviation", "")
  std::string location_type;    // gate, hangar, tie_down, misc
  std::string operation_type;   // none, general_aviation, airline, cargo, military
  std::string airlines;         // airline codes, as in the file ("baw aal")
};

// build 40: an airport frequency (apt.dat 1050..1056)
struct freq_row
{
  int         code{ 0 };       // 1050 ATIS/AWOS, 1051 unicom, 1052 clearance, 1053 ground, 1054 tower, 1055 approach, 1056 departure
  int         freq_khz{ 0 };   // 118100 = 118.100 MHz
  std::string name;
};

struct ils_row
{
  std::string ident;
  std::string runway;
  std::string type;          // ILS-cat-I, LOC, ...
  double      lat{ 0.0 }, lon{ 0.0 };
  int         freq{ 0 };     // 10 kHz units: 10990 = 109.90 MHz
  double      course_deg{ 0.0 };
};

// build 72: a radio navaid for the map (VOR, NDB, DME; no ILS / LOC / GLS)
struct navaid_row
{
  std::int64_t id{ 0 };
  int          code{ 0 };     // 2 NDB, 3 VOR (VOR-DME, VORTAC), 12 DME of a VOR, 13 DME / TACAN alone
  std::string  ident;
  std::string  name;
  std::string  type;          // "VOR-DME", "NDB", "VORTAC", "TACAN", "DME" (the data's last word)
  std::string  region;
  double       lat{ 0.0 }, lon{ 0.0 };
  int          freq{ 0 };     // VOR / DME: 10 kHz units (11330 = 113.30 MHz); NDB: kHz
  int          range_nm{ 0 };
  double       bearing_deg{ 0.0 };   // build 73: ILS / LOC: the front course (true)
  std::string  icao;                 // build 73: ILS / LOC: the airport (name = the runway)
  // MHz for VOR / DME, kHz for an NDB (as the fix note shows them)
  [[nodiscard]] double freq_value_cai() const { return code == 2 ? static_cast<double>(freq) : freq / 100.0; }
};
inline constexpr int k_navaid_box_limit = 1500;   // build 72: navaids read for one map view

struct airport_filter
{
  std::optional<plane_category> category;    // none: every airport
  int                           min_rank{ 0 };
  bool                          custom_only{ false };
  std::string                   exclude_icao;   // e.g. the previous target
};

class xp_queries_cai
{
public:
  // Opens a read-only connection. False when the file or the xp_ tables are missing.
  bool open_reader_cai(const std::filesystem::path& db_file);
  // Uses an open connection (tests).
  explicit xp_queries_cai(database* db = nullptr) : m_db(db) {}

  [[nodiscard]] bool ready_cai() const { return m_db != nullptr && m_db->is_open_cai(); }
  // The connection's last SQLite error ("" = none).
  [[nodiscard]] std::string last_error_cai() const { return m_db != nullptr ? m_db->last_error_cai() : std::string{}; }
  // build 38: drop the reader (the map does this while the database is rebuilt)
  void close_cai()
  {
    m_db = nullptr;
    m_own.close_cai();
  }

  std::vector<airport_row>   airports_near_cai(double lat, double lon, double min_nm, double max_nm, const airport_filter& filter,
                                               int limit = k_query_default_limit);
  std::optional<airport_row> random_airport_near_cai(double lat, double lon, double min_nm, double max_nm, const airport_filter& filter,
                                                     std::mt19937& rng);
  std::optional<airport_row> airport_by_icao_cai(std::string_view icao, std::optional<double> near_lat = std::nullopt,
                                                 std::optional<double> near_lon = std::nullopt);
  // build 63 fix1: max_rank (5 = all) reads one band, e.g. only rank 0 (heliports, oil rigs)
  // build 72: VOR, NDB and stand-alone DME / TACAN in a box (the R-tree), longest range first.
  // A DME paired with a VOR (code 12, same ident close by) is left out: the VOR shows it.
  std::vector<navaid_row>    navaids_in_box_cai(double min_lat, double max_lat, double min_lon, double max_lon, int limit = k_navaid_box_limit);
  // build 73: ILS and LOC (codes 4, 5) in a box, for their course lines
  std::vector<navaid_row>    ils_in_box_cai(double min_lat, double max_lat, double min_lon, double max_lon, int limit = k_navaid_box_limit);
  std::vector<airport_row>   airports_in_box_cai(double min_lat, double max_lat, double min_lon, double max_lon, int min_rank,
                                                 int limit = k_box_default_limit, int max_rank = 5);

  // build 37: the airport the point is at: inside its boundary, else on one of its runways,
  // else near a heliport / seaplane base. The closest wins among equal matches.
  // "how" in the result: 1 boundary, 2 runway, 3 near.
  struct airport_at_result
  {
    airport_row row;
    int         how{ 0 };
  };
  std::optional<airport_at_result> airport_at_cai(double lat, double lon);

  // build 38: ICAO or name search for the map ("llbg", "ben gur"). Exact ICAO first.
  std::vector<airport_row> airports_search_cai(std::string_view text, int limit = 8);

  std::vector<runway_row> runways_cai(std::int64_t airport_id);
  // build 40: the map's runways in a box (airports whose centre is inside it), longest first
  std::vector<runway_row> runways_in_box_cai(double min_lat, double max_lat, double min_lon, double max_lon, int limit = 4000);
  std::vector<freq_row>   freqs_cai(std::int64_t airport_id);
  // build 41: the map's ramps and helipads in a box (airports whose centre is inside it)
  std::vector<ramp_row>   ramps_in_box_cai(double min_lat, double max_lat, double min_lon, double max_lon, int limit = 3000);
  // build 41: "lat,lon|lat,lon|..." ("" = no boundary)
  std::string             boundary_cai(std::int64_t airport_id);
  // build 41: the map's boundary outlines in a box: (airport id, "lat,lon|...")
  std::vector<std::pair<std::int64_t, std::string>> boundaries_in_box_cai(double min_lat, double max_lat, double min_lon, double max_lon, int limit = 500);
  std::vector<ramp_row>   ramps_cai(std::int64_t airport_id, std::optional<plane_category> category = std::nullopt);
  std::vector<ils_row>    ils_cai(std::string_view icao);

private:
  std::vector<airport_row> box_query_cai(double min_lat, double max_lat, double min_lon, double max_lon, const std::string& where,
                                         const std::string& order, int limit, double lat, double lon, bool with_distance);

  database    m_own;
  database*   m_db{ nullptr };
  double      m_bind_min_nm{ 0.0 };   // ?7 ?8 ?9 of box_query_cai
  double      m_bind_max_nm{ 0.0 };
  std::string m_bind_exclude;
};

} // namespace mx::db
