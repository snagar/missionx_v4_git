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
};

struct place_finder
{
  // every place with this ident (airports, navaids, fixes), any order
  std::function<std::vector<place_candidate>(const std::string& ident)> places;
  // a SID (departure = true) or STAR of this airport, when it has one with this name
  std::function<std::optional<procedure_info>(const std::string& airport, const std::string& name, bool departure)> procedure;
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

struct route_word
{
  std::string text;      // upper case
  std::size_t start{ 0 };   // in the route text (bytes)
  std::size_t length{ 0 };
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
std::optional<int>        cruise_from_level_cai(std::string_view word);
double                    route_distance_nm_cai(double lat1, double lon1, double lat2, double lon2);

} // namespace mx::flightplan
