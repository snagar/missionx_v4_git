#pragma once
// =====================================================================================
// core/nav/nav_index.hpp
// Developer: Snagar.Dev
//
// Role:
//   The places of the fixes the CIFP names (build 49). Read once per data folder, on a
//   worker thread (earth_fix.dat is about 250 000 lines):
//     earth_fix.dat  - waypoints: "lat lon ident area region [type [name]]", area = "ENRT" or
//                      the airport of a terminal waypoint
//     earth_nav.dat  - navaids (VOR, NDB, DME, localizers), read with db::read_nav_dat_*
//     earth_msa.dat  - minimum sector altitudes, by airport:
//                      "type centre region airport M|T  from alt/100 radius ...  000 000  flag"
//   resolve_cai() finds a CIFP fix: by its section (en-route / terminal waypoint, VOR, NDB,
//   localizer), then by ident and region alone, then the nearest one with that ident.
//
// Classes:
//   nav_index_cai - the three files of one folder, in memory.
// =====================================================================================

#include <atomic>
#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/db/nav_dat_reader.hpp"
#include "core/nav/airways.hpp"
#include "core/nav/cifp_reader.hpp"

namespace mx::nav
{

enum class fix_kind
{
  waypoint,
  vor,         // VOR, VOR-DME, VORTAC, TACAN
  ndb,
  dme,
  localizer,   // ILS / LOC course
  runway,
  airport,
  unknown,
};

const char* fix_kind_text_cai(fix_kind k);

// A fix with its place (and, for a navaid, what to tune).
struct resolved_fix
{
  std::string ident;
  std::string region;
  fix_kind    kind{ fix_kind::unknown };
  bool        found{ false };
  double      lat{ 0.0 };
  double      lon{ 0.0 };
  double      freq_mhz{ 0.0 };   // VOR / LOC in MHz, NDB in kHz; 0 = none
  std::string type;              // earth_nav's type word ("VOR-DME", "ILS-cat-I", "NDB", ...)
  std::string name;
};

struct msa_sector
{
  double from_deg{ 0.0 };   // the sector starts at this bearing (to the centre) and runs to the next one
  int    alt_ft{ 0 };
  int    radius_nm{ 25 };
};

struct msa_record
{
  std::string             center;     // "SKA", "RW05", the airport
  std::string             region;
  std::string             airport;
  int                     center_type{ 0 };
  bool                    magnetic{ true };
  std::vector<msa_sector> sectors;
};

struct nav_index_stats
{
  std::size_t fixes{ 0 };
  std::size_t navaids{ 0 };
  std::size_t msa{ 0 };
  bool        stopped{ false };
};

class nav_index_cai
{
public:
  // Reads earth_fix / earth_nav / earth_msa from "folder" (missing files are skipped).
  bool load_cai(const std::filesystem::path& folder, const std::atomic<bool>* stop = nullptr);
  // Tests: the same from text.
  void load_text_cai(std::string_view fix_text, std::string_view nav_text, std::string_view msa_text, std::string_view awy_text = {},
                     std::string_view mora_text = {});

  // 116 fix1: the grid MORA (earth_mora.dat: 1 x 1 degree squares, feet); nullopt: no data there
  [[nodiscard]] std::optional<int> mora_ft_cai(double lat, double lon) const;
  // the highest grid MORA along the great circle (a look every k_mora_step_nm); nullopt: none known
  [[nodiscard]] std::optional<int> highest_mora_ft_cai(double lat1, double lon1, double lat2, double lon2) const;
  [[nodiscard]] std::size_t        mora_squares_cai() const { return m_mora.size(); }

  // build 115: the airways (earth_awy.dat), read with the rest; empty when the file is not there
  [[nodiscard]] const airway_network_cai& airways_cai() const { return m_airways; }
  // an airway end's place: a fix (type 11), an NDB (2) or a VHF navaid (3), by ident and region
  [[nodiscard]] std::optional<std::pair<double, double>> airway_end_cai(const std::string& ident, const std::string& region, int type) const;

  // A CIFP fix. "airport" is the procedure's airport; near_lat / near_lon pick between fixes
  // with the same name (the nearest wins). Runways ("P" "G") come from "cifp"; the airport
  // itself ("P" "A") is near_lat / near_lon.
  [[nodiscard]] resolved_fix resolve_cai(const fix_ref& ref, const std::string& airport, double near_lat, double near_lon,
                                         const cifp_airport* cifp = nullptr) const;

  [[nodiscard]] std::vector<msa_record> msa_of_cai(const std::string& airport) const;
  [[nodiscard]] const nav_index_stats&  stats_cai() const { return m_stats; }
  // 103: every fix and navaid named "ident" (en-route and terminal fixes, VOR / NDB / DME; not
  // localizers), for the flight plan's route text. Nearest to near_lat / near_lon first.
  [[nodiscard]] std::vector<resolved_fix> places_by_ident_cai(const std::string& ident, double near_lat, double near_lon) const;
  // The navaids near a point (for the plate's frequencies), nearest first.
  [[nodiscard]] std::vector<resolved_fix> navaids_near_cai(double lat, double lon, double radius_nm, std::size_t max_count) const;

private:
  struct fix_entry
  {
    double      lat{ 0.0 };
    double      lon{ 0.0 };
    std::string area;     // "ENRT" or an airport
    std::string region;
  };

  void add_fix_line_cai(std::string_view line);
  void add_msa_line_cai(std::string_view line);
  void add_navaid_cai(mx::db::nav_record&& r);

  [[nodiscard]] std::optional<resolved_fix> navaid_cai(const fix_ref& ref, const std::string& airport, double near_lat, double near_lon,
                                                       bool any_kind) const;

  std::unordered_map<std::string, std::vector<fix_entry>>          m_fixes;     // by ident
  std::vector<mx::db::nav_record>                                  m_navaids;
  std::unordered_map<std::string, std::vector<std::size_t>>        m_nav_by_ident;
  std::unordered_map<std::string, std::vector<msa_record>>         m_msa;       // by airport
  nav_index_stats                                                  m_stats;
  airway_network_cai                                               m_airways;   // build 115
  std::unordered_map<int, int>                                     m_mora;      // 116 fix1: (lat + 90) * 360 + (lon + 180) -> feet
  void add_mora_line_cai(std::string_view line);
};

// Great-circle distance in nm (small helper, shared with the tests).
double distance_nm_cai(double lat1, double lon1, double lat2, double lon2);

} // namespace mx::nav
