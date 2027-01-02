#pragma once
// =====================================================================================
// core/nav/cifp_reader.hpp
// Developer: Snagar.Dev
//
// Role:
//   Reads one airport's CIFP file ("CIFP/<ICAO>.dat", X-Plane's ARINC 424 subset, the same
//   format in "Custom Data" and in "Resources/default data") into procedures: approaches
//   (APPCH), departures (SID) and arrivals (STAR), plus the runway records (RWY). Build 49.
//
//   Each procedure line is one leg:
//     APPCH:020,I,I05, ,PAIGE,K1,P,C,E  F, ,   ,CF, ,IFRC,K1,P,I,      ,2308,0071,0510,0086,H,04000,04000, ...
//   fields (0-based, after "APPCH:"):
//     0 sequence   1 route type   2 procedure   3 transition   4 fix   5 fix region
//     6 fix section   7 fix subsection   8 waypoint description (4 chars)   9 turn
//     10 RNP   11 path and terminator (IF, TF, CF, ...)   12 turn valid
//     13..16 recommended navaid (ident, region, section, subsection)
//     17 arc radius   18 theta   19 rho   20 course   21 distance or time
//     22 altitude rule   23 altitude 1   24 altitude 2   25 transition altitude
//     26 speed rule   27 speed   28 vertical angle   29 unused
//     30..33 centre fix (ident, region, section, subsection)
//   Numbers: course "2308" = 230.8 deg (magnetic; "T" at the end = true), distance "0157"
//   = 15.7 nm ("T010" = 1.0 minute, for holds), angle "-300" = -3.00 deg, altitude "05000"
//   = 5000 ft or "FL180" = flight level 180.
//   PRDAT lines follow a final approach leg and list the RNAV levels flown ("LPV",
//   "LNAV/VNAV", "LNAV"); they are kept on the procedure.
//
//   The fixes are only names here (ident, region, section): nav_index_cai gives their places.
//
// Functions:
//   read_cifp_text_cai() / read_cifp_file_cai() - one airport file.
//   approach_type_text_cai() - "ILS", "RNAV", "VOR/DME", ... from the approach ident.
//   runway_of_approach_cai() - "RW05" from "I05", "RW16C" from "R16CY", "" for a circling one.
// =====================================================================================

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mx::nav
{

enum class proc_kind
{
  approach,
  sid,
  star,
};

// How the altitude limit reads (ARINC "altitude description").
enum class alt_rule
{
  none,
  at,            // " " / "@"   at alt1
  at_or_above,   // "+"         at or above alt1
  at_or_below,   // "-"         at or below alt1
  between,       // "B"         at or below alt1 and at or above alt2
  glide_slope,   // "G" "H" "I" "J" "V" "X" "Y": a glide slope / step-down form; alt1 (and alt2) as given
};

struct altitude
{
  int  feet{ 0 };          // flight levels too: FL180 = 18000
  bool flight_level{ false };
};

// A fix as the CIFP names it. Section / subsection (ARINC): "E" "A" en-route waypoint,
// "P" "C" terminal waypoint, "D" " " VHF navaid, "D" "B" NDB, "P" "N" terminal NDB,
// "P" "I" localizer, "P" "G" runway, "P" "A" airport.
struct fix_ref
{
  std::string ident;
  std::string region;
  char        section{ ' ' };
  char        subsection{ ' ' };

  [[nodiscard]] bool empty() const { return ident.empty(); }
  bool operator==(const fix_ref& o) const = default;
};

struct proc_leg
{
  int         sequence{ 0 };
  char        route_type{ ' ' };
  fix_ref     fix;
  std::string description;        // 4 chars: [3] 'F' final approach fix, 'M' missed approach point, ...
  char        turn{ ' ' };        // 'L', 'R' or ' '
  std::string path_term;          // "IF", "TF", "CF", "DF", "RF", "AF", "VA", "HM", ...
  fix_ref     navaid;             // the recommended navaid
  std::optional<double> arc_radius_nm;
  std::optional<double> theta_deg;
  std::optional<double> rho_nm;
  std::optional<double> course_deg;
  bool                  course_true{ false };
  std::optional<double> distance_nm;
  std::optional<double> hold_minutes;   // "T010" in the distance field
  alt_rule              alt{ alt_rule::none };
  char                  alt_code{ ' ' };   // the raw description character
  std::optional<altitude> alt1;
  std::optional<altitude> alt2;
  std::optional<int>      transition_alt_ft;
  char                    speed_rule{ ' ' };   // ' ' / '@' at, '+' at or above, '-' at or below
  std::optional<int>      speed_kt;
  std::optional<double>   vertical_angle_deg;  // negative on approaches (-3.00)
  fix_ref                 center;              // RF / AF centre

  [[nodiscard]] bool is_faf() const { return description.size() >= 4 && description[3] == 'F'; }
  [[nodiscard]] bool is_map() const { return description.size() >= 4 && description[3] == 'M'; }
};

// One transition of a procedure (its legs in order). For an approach the final part has
// an empty name; "A" route type legs are the approach transitions (named by their first fix).
struct proc_transition
{
  std::string           name;          // "KNOCK", "RW04L", "ALL", "" (an approach's final part)
  char                  route_type{ ' ' };
  std::vector<proc_leg> legs;
};

struct procedure
{
  proc_kind                    kind{ proc_kind::approach };
  std::string                  ident;          // "I05", "DEEZZ6", "HILIE3"
  std::vector<proc_transition> transitions;    // in file order
  std::vector<std::string>     rnav_levels;    // PRDAT: "LPV", "LNAV/VNAV", "LNAV" (authorized ones)

  [[nodiscard]] const proc_transition* find_cai(const std::string& name) const;
  // approaches: the final part ("" transition); the missed approach starts after the MAP leg
  [[nodiscard]] const proc_transition* final_cai() const;
  // the runways it serves: approach "RW05"; SID / STAR: the "RWxx" transitions ("ALL" = every one)
  [[nodiscard]] std::vector<std::string> runways_cai() const;
};

struct cifp_runway
{
  std::string ident;              // "RW05"
  double      lat{ 0.0 };
  double      lon{ 0.0 };
  int         threshold_elev_ft{ 0 };
  std::string localizer;          // "IFRC" or ""
  int         ils_category{ 0 };
  int         displaced_ft{ 0 };
};

struct cifp_airport
{
  std::string              icao;
  std::vector<procedure>   procedures;
  std::vector<cifp_runway> runways;
  int                      lines{ 0 };
  int                      bad_lines{ 0 };

  [[nodiscard]] const procedure*   find_cai(proc_kind kind, const std::string& ident) const;
  [[nodiscard]] const cifp_runway* runway_cai(const std::string& ident) const;
};

cifp_airport read_cifp_text_cai(const std::string& icao, std::string_view text);
// std::nullopt when the file cannot be read.
std::optional<cifp_airport> read_cifp_file_cai(const std::filesystem::path& file, const std::string& icao);

// "ILS", "LOC", "RNAV", "RNP", "VOR", "VOR/DME", "NDB", "GLS", ... from the ident's first letter.
std::string approach_type_text_cai(const std::string& ident);
// "RW05" from "I05", "RW16C" from "R16CY"; "" for a circling approach ("VOR-A").
std::string runway_of_approach_cai(const std::string& ident);
// build 51: a leg's limits as a chart writes them: "3000", "3000+" (at or above), "5000-"
// (at or below), "FL120/8000" (between: at or below the first, at or above the second), "" (none); speed: "250-" (at or below 250 kt).
std::string altitude_text_cai(const proc_leg& leg);
std::string speed_text_cai(const proc_leg& leg);
// build 52: one leg in plain words for the plate: "Course 090 to DELTA", "Climb on heading
// 090 to 1500+ ft", "Hold at TSV: inbound 270, right turns, 1.0 min". Courses magnetic.
std::string leg_text_cai(const proc_leg& leg);
// build 66: an approach's missed approach in words, from its legs after the MAP ("Climb on
// course 090 to 1500+ ft, then direct to TSV (4000+ ft), then hold at TSV: inbound 270, right
// turns, 1.0 min."). "" = not an approach, or no missed approach legs. Built from the data, not
// the published wording.
std::string missed_approach_text_cai(const procedure& p);
// build 68: a fix's role in an approach, from the waypoint description (ARINC 5.17, 4th
// character): "IAF", "IF", "FAF", "MAP" or "" (none)
std::string fix_role_text_cai(const proc_leg& leg);
// build 68: a fly-over fix (2nd character "Y" or "B")
bool is_fly_over_cai(const proc_leg& leg);
// build 68: the transition altitude a SID / STAR gives (the first leg with one), else none
std::optional<int> transition_altitude_cai(const procedure& p);
// build 117: an approach's first fixes: each approach transition's first fix (an IAF), else the
// final part's first fix
std::vector<fix_ref> approach_first_fixes_cai(const procedure& p);
// build 117: which approach kinds a pilot would ask for first: ILS / GLS, RNAV / RNP / GPS, LOC,
// VOR, NDB (lower first)
int approach_rank_cai(const std::string& ident);


// "N47362709" -> 47.6075...; std::nullopt when it is not that form.
std::optional<double> arinc_lat_lon_cai(std::string_view text);

} // namespace mx::nav
