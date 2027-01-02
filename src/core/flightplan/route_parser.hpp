#pragma once
// =====================================================================================
// src/core/flightplan/route_parser.hpp
// Developer: Snagar.Dev
//
// Role:
//   Build 103: the route text of a flight plan into points (docs/FLIGHT_PLAN_DESIGN.md, part 3).
//   Words, separated by spaces (any case):
//     KPDX               an airport            EASON, OAK   a fix or a navaid
//     Q1, V25            an airway (between the words before and after it)
//     DCT                direct (optional)     MINNE5 ...   a SID (first word) / STAR (last word)
//     45.532N/122.613W   a map point (the plugin writes this form)
//     4532N12236W, 45N122W  a map point, ICAO forms (read only)
//     N0470F370          speed and level (sets the cruise altitude)
//   The same name in many places: the one nearest the point before wins. The words do not look
//   anything up themselves: place_finder (the plugin's nav data and airports, or a test's list)
//   does. Airways are not walked yet (phase 4): the fix after an airway is joined directly, with
//   a note.
//
// Functions:
//   parse_route_cai()      - the text into points and notes.
//   coordinate_word_cai()  - "45.532N/122.613W" for a point (and read_coordinate_cai()).
//   is_airway_word_cai()   - "Q1", "UL9", "V25", "J501" ...
//   cruise_from_level_cai() - "F370" -> 37000 ft.
// =====================================================================================

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mx::flightplan
{

enum class point_kind
{
  airport,
  vor,
  ndb,
  dme,
  fix,
  map_point,
};
const char* point_kind_text_cai(point_kind kind);

struct place_candidate
{
  std::string ident;
  point_kind  kind{ point_kind::fix };
  double      lat{ 0.0 };
  double      lon{ 0.0 };
  std::string region;
  std::string name;
};

struct procedure_info
{
  std::string              name;
  std::vector<std::string> transitions;   // the transition names (enroute ends)
  std::vector<std::string> runways;       // 116 fix1: the runways it serves ("RW28R"); empty = every one
};

inline constexpr const char* k_word_vectors = "VECTORS";   // 116 fix1: radar vectors (ATC) on / off the airways

// 116 fix1: a SID / STAR serves the runway ("28R"; an empty list or runway: yes)
bool procedure_serves_runway_cai(const procedure_info& procedure, const std::string& runway);

// build 115: following an airway of the route text (the caller's airway data)
enum class airway_follow
{
  ok,
  no_data,          // the airways are not read (yet), or there is no airway file
  unknown_airway,
  entry_not_on,     // the fix before it is not on the airway
  exit_not_on,      // the fix after it is not on the airway
  wrong_way,        // only against a one-way segment
};

struct airway_follow_result
{
  airway_follow                status{ airway_follow::no_data };
  std::vector<place_candidate> fixes;   // after the entry, up to and including the exit
};

struct place_finder
{
  // every place with this ident (airports, navaids, fixes), any order
  std::function<std::vector<place_candidate>(const std::string& ident)> places;
  // a SID (departure = true) or STAR of this airport, when it has one with this name
  std::function<std::optional<procedure_info>(const std::string& airport, const std::string& name, bool departure)> procedure;
  // 108 fix4: the airport's SIDs / STARs whose name starts with this basic indicator ("MINNE":
  // MINNE6, MINNE6A); optional
  std::function<std::vector<std::string>(const std::string& airport, const std::string& basic, bool departure)> procedures_named;
  // build 115: follow "airway" from "entry" (the route's point before it) to the fix "exit_ident";
  // optional (missing: airways are drawn direct, with a remark)
  std::function<airway_follow_result(const std::string& airway, const place_candidate& entry, const std::string& exit_ident)> airway;
};

inline constexpr const char* k_via_departure = "ADEP";
inline constexpr const char* k_via_arrival   = "ADES";
inline constexpr const char* k_via_direct    = "DCT";

struct route_point
{
  std::string ident;
  point_kind  kind{ point_kind::fix };
  double      lat{ 0.0 };
  double      lon{ 0.0 };
  std::string via;                   // k_via_*, an airway, or the SID / STAR it belongs to
  bool        in_procedure{ false };  // a SID / STAR point (not written as an enroute point)
  int         word{ -1 };            // the word of the text it came from (-1: From / To)
};

// 108 fix4: how a word was read ("Read as" under the route)
enum class word_reading
{
  unread,          // not looked at (yet)
  airport_end,     // From's / To's ICAO at the ends
  sid,             // a SID of the data
  sid_by_name,     // a SID read by its name
  sid_transition,
  star,
  star_by_name,
  star_transition,
  airway,
  direct,          // DCT
  vectors,         // 116 fix1: VECTORS: ATC's radar vectors (no SID / STAR): the line goes direct
  speed_level,     // N0450F350
  coordinate,
  place,           // a fix, navaid or airport found
  not_found,
  left_out,        // "SID" / "STAR" written as words
};

struct route_word
{
  std::string  text;      // upper case
  std::size_t  start{ 0 };   // in the route text (bytes)
  std::size_t  length{ 0 };
  word_reading reading{ word_reading::unread };   // 108 fix4
  std::string  detail;     // 108 fix4: the place's kind / the basic indicator ("MINNE")
};

// 108 fix4: one piece of the "Read as" line (bold: a SID / STAR name; problem: not found)
struct read_part
{
  std::string text;
  bool        bold{ false };
  bool        problem{ false };
};

struct route_note
{
  int         word{ -1 };   // -1: the whole route
  bool        problem{ true };   // false: a remark only (an airway not walked yet)
  std::string text;
};

struct parsed_route
{
  std::vector<route_word>  words;
  std::vector<route_point> points;   // From first (when known), To last (when known)
  std::string              sid, sid_transition, star, star_transition;
  // 108 fix3: found in the navigation data (its path known; the .fms gets SID / STAR lines).
  // false: read by its name only (ICAO: basic indicator + validity digit + route letter): its
  // named point is a waypoint, nothing is written as SID / STAR
  bool                     sid_checked{ false };
  bool                     star_checked{ false };
  // 108 fix4: a SID / STAR read by its name: the data's procedure at the same point (another
  // revision: "MINNE6"), when there is one ("" = none)
  std::string              sid_in_data, star_in_data;
  std::optional<int>       cruise_ft;   // from a speed / level word
  std::vector<route_note>  notes;

  [[nodiscard]] bool   has_problems_cai() const;
  [[nodiscard]] double length_nm_cai() const;
  [[nodiscard]] int    enroute_count_cai() const;   // points that are not From, To or in a procedure
};

// from / to: the plan's airports, resolved by the caller (nullopt: not known). The words may also
// start with From's ICAO and end with To's: they are skipped.
parsed_route parse_route_cai(std::string_view text, const std::optional<place_candidate>& from, const std::optional<place_candidate>& to,
                             const place_finder& finder);

std::string               coordinate_word_cai(double lat, double lon);
std::optional<std::pair<double, double>> read_coordinate_cai(std::string_view word);
bool                      is_airway_word_cai(std::string_view word);
// 108 fix3: a SID / STAR coded designator (ICAO Annex 11, Appendix 3): the basic indicator (the
// name-code of the point where the SID ends / the STAR begins: 2 to 5 letters), the validity
// indicator (a digit 1-9), and a route indicator when needed (one letter, never I or O):
// MINNE5, BDEGA4, LUGEN1N. Returns the basic indicator ("MINNE"), or "" when it is not one.
std::string               procedure_basic_indicator_cai(std::string_view word);
// 108 fix4: the "Read as" line: From, each word as it was read, To
std::vector<read_part>    read_as_parts_cai(const parsed_route& route, const std::string& from_icao, const std::string& to_icao);
// the route text with one word replaced (the word's place in the text): "use MINNE6"
std::string               replace_word_cai(const std::string& text, const route_word& word, const std::string& with);
std::optional<int>        cruise_from_level_cai(std::string_view word);
double                    route_distance_nm_cai(double lat1, double lon1, double lat2, double lon2);

} // namespace mx::flightplan
