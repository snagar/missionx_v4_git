#pragma once
// =====================================================================================
// core/db/apt_dat_reader.hpp
// Developer: Snagar.Dev
//
// Role:
//   Reads X-Plane's apt.dat (XP11 and XP12 formats) one airport at a time (step DB1a).
//   The file is read in blocks (k_apt_read_block bytes), never whole: the XP12 global
//   apt.dat is several hundred MB. Numbers are read locale-free (core/util/number_parse).
//
//   Rows used (as v3's OptimizeAptDat):
//     1 / 16 / 17   land airport / seaplane base / heliport header
//     100 / 101     land runway / water runway
//     102           helipad
//     1300 + 1301   ramp start and its metadata line; 15 = old-format ramp start
//     1302          airport metadata (datum_lat, datum_lon, icao_code, city, country, ...)
//     1050..1056    8.33 kHz frequencies
//     130 + 111..114 the airport boundary (first one only)
//   Everything else is skipped.
//
//   The reader only collects; fixes (datum position, icao_code, duplicates) are done by
//   the writer (xp_data_writer).
//
// Functions:
//   read_apt_dat_text_cai()  - from text in memory (tests)
//   read_apt_dat_file_cai()  - from a file, block by block
// =====================================================================================

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mx::db
{

inline constexpr std::size_t k_apt_read_block = 4u * 1024u * 1024u;   // bytes read at a time

enum class airport_type : int
{
  land     = 1,
  seaplane = 16,
  heliport = 17,
};

struct apt_runway
{
  int         code{ 100 };          // 100 land, 101 water
  double      width_m{ 0.0 };
  int         surface{ 0 };         // apt.dat surface code; water runways get 13
  int         shoulder{ 0 };
  double      smoothness{ 0.0 };
  std::string end1, end2;           // "09L", "27R"
  double      lat1{ 0.0 }, lon1{ 0.0 }, lat2{ 0.0 }, lon2{ 0.0 };
  double      disp1_m{ 0.0 }, disp2_m{ 0.0 };   // displaced thresholds
  double      length_m{ 0.0 };      // end to end
  double      landing_m{ 0.0 };     // length minus both displaced thresholds (v3 rw_length_mt)
};

struct apt_helipad
{
  std::string name;
  double      lat{ 0.0 }, lon{ 0.0 };
  double      heading_deg{ 0.0 };
  double      length_m{ 0.0 }, width_m{ 0.0 };
  int         surface{ 0 };
};

struct apt_ramp
{
  double      lat{ 0.0 }, lon{ 0.0 };
  double      heading_deg{ 0.0 };
  std::string location_type;     // gate, hangar, tie_down, misc (empty for old row 15)
  std::string for_planes;        // "heavy|jets|turboprops|props|helos|fighters" as in the file
  std::string name;
  std::string width_code;        // 1301: ICAO width code A..F
  std::string operation_type;    // 1301: none, general_aviation, airline, cargo, military
  std::string airlines;          // 1301: airline codes
};

struct apt_freq
{
  int         code{ 0 };       // 1050..1056 (ATIS, unicom, clearance, ground, tower, approach, departure)
  int         freq_khz{ 0 };
  std::string name;
};

struct apt_airport
{
  airport_type type{ airport_type::land };
  std::string  ident;            // the header's identifier
  std::string  name;
  int          elev_ft{ 0 };
  double       lat{ 0.0 }, lon{ 0.0 };
  bool         has_position{ false };   // set by finish_airport_cai(): datum, runway, helipad or ramp

  std::vector<apt_runway>                          runways;
  std::vector<apt_helipad>                         helipads;
  std::vector<apt_ramp>                            ramps;
  std::vector<apt_freq>                            freqs;
  std::vector<std::pair<std::string, std::string>> meta;       // 1302 key, value
  std::string                                      boundary;   // "lat,lon|lat,lon|..." (v3 format)

  // The 1302 value for "key", or empty.
  [[nodiscard]] std::string_view meta_value_cai(std::string_view key) const;
};

struct apt_read_stats
{
  std::uint64_t lines{ 0 };
  std::uint64_t airports{ 0 };      // airports handed to the sink
  std::uint64_t bad_lines{ 0 };     // known rows that could not be read
  bool          stopped{ false };   // the stop flag was set, or the sink asked to stop
};

// Called for every airport. Return false to stop reading.
using apt_sink = std::function<bool(apt_airport&& airport)>;

bool read_apt_dat_text_cai(std::string_view text, const apt_sink& sink, apt_read_stats& stats, const std::atomic<bool>* stop = nullptr);
bool read_apt_dat_file_cai(const std::filesystem::path& file, const apt_sink& sink, apt_read_stats& stats, const std::atomic<bool>* stop = nullptr,
                           std::size_t block_size = k_apt_read_block);

// Sets lat/lon/has_position: datum_lat/datum_lon metadata, else the middle of the first
// runway, else the first helipad, else the first ramp (v3 order, with the runway middle
// instead of its first end).
void finish_airport_cai(apt_airport& airport);

} // namespace mx::db
