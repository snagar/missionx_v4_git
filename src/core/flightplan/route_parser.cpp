// =====================================================================================
// src/core/flightplan/route_parser.cpp
// Developer: Snagar.Dev
//
// Role: see route_parser.hpp (build 103).
// =====================================================================================

#include "core/flightplan/route_parser.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <regex>

#include <fmt/format.h>

#include "core/util/number_parse.hpp"

namespace mx::flightplan
{

namespace
{

constexpr double k_pi              = 3.14159265358979323846;
constexpr double k_earth_radius_nm = 3440.065;
constexpr int    k_coordinate_decimals = 3;
constexpr double k_minutes_per_degree  = 60.0;
constexpr int    k_feet_per_flight_level = 100;
constexpr int    k_feet_per_altitude_unit = 100;   // "A045" = 4 500 ft

std::string upper_cai(std::string_view text)
{
  std::string out(text);
  std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
  return out;
}

bool parse_number_cai(const std::string& text, double& value)
{
  const char* p = text.data();
  return mx::util::parse_double_cai(p, text.data() + text.size(), value) && p == text.data() + text.size();
}

// 108 fix3: "MINNE5.EASON" (a SID and its transition) and "MLBEC.BDEGA4" (a STAR's transition and
// the STAR) are two words; a coordinate ("45.5N/122.6W") stays one. "KPDX/10L" keeps the airport.
void add_word_cai(std::vector<route_word>& words, std::string_view text, std::size_t start, std::size_t length)
{
  const std::string word = upper_cai(text.substr(start, length));
  const auto        dot  = word.find('.');
  if (dot != std::string::npos && dot > 0 && dot + 1 < word.size() && word.find('.', dot + 1) == std::string::npos && !read_coordinate_cai(word)
      && std::all_of(word.begin(), word.end(), [](unsigned char ch) { return std::isalnum(ch) != 0 || ch == '.'; }))
  {
    words.push_back({ word.substr(0, dot), start, dot, word_reading::unread, {} });
    words.push_back({ word.substr(dot + 1), start + dot + 1, length - dot - 1, word_reading::unread, {} });
    return;
  }
  const auto slash = word.find('/');
  if (slash == 4 && word.size() <= 8 && !read_coordinate_cai(word))   // "KPDX/10L": the airport (the runway is the plan's)
  {
    words.push_back({ word.substr(0, slash), start, slash, word_reading::unread, {} });
    return;
  }
  words.push_back({ word, start, length, word_reading::unread, {} });
}

std::vector<route_word> split_words_cai(std::string_view text)
{
  std::vector<route_word> words;
  std::size_t             at = 0;
  while (at < text.size())
  {
    while (at < text.size() && std::isspace(static_cast<unsigned char>(text[at])) != 0)
      ++at;
    const std::size_t start = at;
    while (at < text.size() && std::isspace(static_cast<unsigned char>(text[at])) == 0)
      ++at;
    if (at > start)
      add_word_cai(words, text, start, at - start);
  }
  return words;
}

const place_candidate* nearest_cai(const std::vector<place_candidate>& places, const std::optional<std::pair<double, double>>& near)
{
  if (places.empty())
    return nullptr;
  if (!near)
    return &places.front();
  const place_candidate* best = nullptr;
  double                 best_nm = 0.0;
  for (const auto& place : places)
  {
    const double nm = route_distance_nm_cai(near->first, near->second, place.lat, place.lon);
    if (best == nullptr || nm < best_nm)
    {
      best    = &place;
      best_nm = nm;
    }
  }
  return best;
}

bool is_speed_level_cai(const std::string& word)
{
  static const std::regex k_speed_level(R"(^[NKM]\d{3,4}[FASM]\d{3,4}$)");
  return std::regex_match(word, k_speed_level);
}

} // namespace

const char* point_kind_text_cai(point_kind kind)
{
  switch (kind)
  {
    case point_kind::airport: return "airport";
    case point_kind::vor: return "VOR";
    case point_kind::ndb: return "NDB";
    case point_kind::dme: return "DME";
    case point_kind::fix: return "fix";
    case point_kind::map_point: return "map point";
  }
  return "fix";
}

double route_distance_nm_cai(double lat1, double lon1, double lat2, double lon2)
{
  const double p1 = lat1 * k_pi / 180.0, p2 = lat2 * k_pi / 180.0;
  const double dp = p2 - p1, dl = (lon2 - lon1) * k_pi / 180.0;
  const double a  = std::sin(dp / 2) * std::sin(dp / 2) + std::cos(p1) * std::cos(p2) * std::sin(dl / 2) * std::sin(dl / 2);
  return 2.0 * k_earth_radius_nm * std::asin(std::min(1.0, std::sqrt(a)));
}

std::string coordinate_word_cai(double lat, double lon)
{
  return fmt::format("{:.{}f}{}/{:.{}f}{}", std::fabs(lat), k_coordinate_decimals, lat < 0 ? 'S' : 'N', std::fabs(lon), k_coordinate_decimals,
                     lon < 0 ? 'W' : 'E');
}

std::optional<std::pair<double, double>> read_coordinate_cai(std::string_view word_in)
{
  const std::string word = upper_cai(word_in);
  std::smatch       m;
  // the plugin's own form: 45.532N/122.613W
  static const std::regex k_decimal(R"(^(\d{1,2}(?:\.\d+)?)([NS])/(\d{1,3}(?:\.\d+)?)([EW])$)");
  // ICAO: 45N122W, 4532N12236W
  static const std::regex k_icao(R"(^(\d{2})(\d{2})?([NS])(\d{3})(\d{2})?([EW])$)");
  double lat = 0.0, lon = 0.0;
  if (std::regex_match(word, m, k_decimal))
  {
    if (!parse_number_cai(m[1].str(), lat) || !parse_number_cai(m[3].str(), lon))
      return std::nullopt;
    lat = m[2].str() == "S" ? -lat : lat;
    lon = m[4].str() == "W" ? -lon : lon;
  }
  else if (std::regex_match(word, m, k_icao))
  {
    lat = std::stoi(m[1].str()) + (m[2].matched ? std::stoi(m[2].str()) / k_minutes_per_degree : 0.0);
    lon = std::stoi(m[4].str()) + (m[5].matched ? std::stoi(m[5].str()) / k_minutes_per_degree : 0.0);
    lat = m[3].str() == "S" ? -lat : lat;
    lon = m[6].str() == "W" ? -lon : lon;
  }
  else
    return std::nullopt;
  if (std::fabs(lat) > 90.0 || std::fabs(lon) > 180.0)
    return std::nullopt;
  return std::make_pair(lat, lon);
}

std::vector<read_part> read_as_parts_cai(const parsed_route& route, const std::string& from_icao, const std::string& to_icao)
{
  std::vector<read_part> parts;
  if (!from_icao.empty())
    parts.push_back({ from_icao, false, false });
  for (const auto& w : route.words)
    switch (w.reading)
    {
      case word_reading::vectors: parts.push_back({ "radar vectors (ATC)", false, false }); break;   // 116 fix1
      case word_reading::airport_end:
      case word_reading::direct:
      case word_reading::left_out:
      case word_reading::speed_level:
      case word_reading::unread: break;
      case word_reading::sid: parts.push_back({ "SID " + w.text, true, false }); break;
      case word_reading::star: parts.push_back({ "STAR " + w.text, true, false }); break;
      case word_reading::sid_by_name:
        parts.push_back({ "SID " + w.text, true, false });
        parts.push_back({ fmt::format("(by its name, ends at {})", w.detail), false, false });
        break;
      case word_reading::star_by_name:
        parts.push_back({ "STAR " + w.text, true, false });
        parts.push_back({ fmt::format("(by its name, begins at {})", w.detail), false, false });
        break;
      case word_reading::sid_transition:
      case word_reading::star_transition: parts.push_back({ w.text + " (transition)", false, false }); break;
      case word_reading::airway:   // build 115: "(airway, 3 fixes)", or why it was not followed
        parts.push_back({ fmt::format("{} (airway{})", w.text, w.detail.empty() ? std::string{} : ", " + w.detail), false, w.detail.rfind("not", 0) == 0 && w.detail != "not followed yet" });
        break;
      case word_reading::coordinate: parts.push_back({ w.text + " (a point)", false, false }); break;
      case word_reading::place: parts.push_back({ w.text, false, false }); break;
      case word_reading::not_found: parts.push_back({ w.text + " (not found)", false, true }); break;
    }
  if (!to_icao.empty())
    parts.push_back({ to_icao, false, false });
  return parts;
}

std::string replace_word_cai(const std::string& text, const route_word& word, const std::string& with)
{
  if (word.start + word.length > text.size())
    return text;
  return text.substr(0, word.start) + with + text.substr(word.start + word.length);
}

std::string procedure_basic_indicator_cai(std::string_view word)
{
  static const std::regex k_designator(R"(^([A-Z]{2,5})([1-9])([A-HJ-NP-Z]?)$)");
  const std::string       text(word);
  std::smatch             m;
  if (text.size() > 7 || !std::regex_match(text, m, k_designator))
    return {};
  return m[1].str();
}

bool is_airway_word_cai(std::string_view word_in)
{
  // one or two letters (an optional U / K / S first) and 1 to 4 digits, an optional letter last:
  // Q1, V25, J501, UL9, UM985, B590, G869, T123, A1, UN866, M750D
  static const std::regex k_airway(R"(^[A-Z]{1,3}\d{1,4}[A-Z]?$)");
  const std::string       word = upper_cai(word_in);
  return word.size() <= 7 && std::regex_match(word, k_airway);
}

std::optional<int> cruise_from_level_cai(std::string_view word_in)
{
  const std::string word = upper_cai(word_in);
  static const std::regex k_level(R"(^(?:[NKM]\d{3,4})?([FA])(\d{3})$)");
  std::smatch m;
  if (!std::regex_match(word, m, k_level))
    return std::nullopt;
  const int value = std::stoi(m[2].str());
  return m[1].str() == "F" ? value * k_feet_per_flight_level : value * k_feet_per_altitude_unit;
}

bool parsed_route::has_problems_cai() const
{
  return std::any_of(notes.begin(), notes.end(), [](const route_note& n) { return n.problem; });
}

double parsed_route::length_nm_cai() const
{
  double nm = 0.0;
  for (std::size_t i = 1; i < points.size(); ++i)
    nm += route_distance_nm_cai(points[i - 1].lat, points[i - 1].lon, points[i].lat, points[i].lon);
  return nm;
}

int parsed_route::enroute_count_cai() const
{
  return static_cast<int>(std::count_if(points.begin(), points.end(), [](const route_point& p) {
    return !p.in_procedure && p.via != k_via_departure && p.via != k_via_arrival;
  }));
}

parsed_route parse_route_cai(std::string_view text, const std::optional<place_candidate>& from, const std::optional<place_candidate>& to,
                             const place_finder& finder)
{
  parsed_route out;
  out.words = split_words_cai(text);
  const auto& words = out.words;

  std::optional<std::pair<double, double>> last;   // the place before (nearest wins)
  if (from)
  {
    out.points.push_back({ from->ident, point_kind::airport, from->lat, from->lon, k_via_departure, false, -1 });
    last = std::make_pair(from->lat, from->lon);
  }
  auto lmbda_note = [&out](int word, bool problem, std::string note) { out.notes.push_back({ word, problem, std::move(note) }); };

  // the range of words that are the route (From's / To's ICAO at the ends are skipped)
  int first = 0;
  int end   = static_cast<int>(words.size());
  auto& marks = out.words;   // 108 fix4: how each word is read
  if (from && first < end && words[static_cast<std::size_t>(first)].text == from->ident)
    marks[static_cast<std::size_t>(first++)].reading = word_reading::airport_end;
  if (to && end > first && words[static_cast<std::size_t>(end - 1)].text == to->ident)
    marks[static_cast<std::size_t>(--end)].reading = word_reading::airport_end;
  // speed / level words, anywhere
  std::vector<bool> used(words.size(), false);
  for (int i = first; i < end; ++i)
    if (is_speed_level_cai(words[static_cast<std::size_t>(i)].text))
    {
      used[static_cast<std::size_t>(i)]          = true;
      marks[static_cast<std::size_t>(i)].reading = word_reading::speed_level;
      if (const auto ft = cruise_from_level_cai(words[static_cast<std::size_t>(i)].text))
        out.cruise_ft = ft;
      else
        lmbda_note(i, false, fmt::format("{}: only feet (A) and flight levels (F) are read", words[static_cast<std::size_t>(i)].text));
    }
  auto lmbda_next = [&](int i) {   // the next word that is not a speed / level
    for (++i; i < end && used[static_cast<std::size_t>(i)]; ++i) {}
    return i;
  };
  int start = first;
  while (start < end && used[static_cast<std::size_t>(start)])
    ++start;
  int last_word = end - 1;
  while (last_word >= start && used[static_cast<std::size_t>(last_word)])
    --last_word;

  // SID: the first word; its transition: the word after it when it is one
  std::string sid_name;
  if (from && finder.procedure && start < end)
    if (const auto sid = finder.procedure(from->ident, words[static_cast<std::size_t>(start)].text, true))
    {
      out.sid  = sid->name;
      sid_name = sid->name;
      used[static_cast<std::size_t>(start)]          = true;
      marks[static_cast<std::size_t>(start)].reading = word_reading::sid;
      const int next = lmbda_next(start);
      if (next < end && std::find(sid->transitions.begin(), sid->transitions.end(), words[static_cast<std::size_t>(next)].text) != sid->transitions.end())
      {
        out.sid_transition                            = words[static_cast<std::size_t>(next)].text;
        marks[static_cast<std::size_t>(next)].reading = word_reading::sid_transition;
      }
    }
  // 108 fix3: "SID" / "STAR" written as words (no procedure named): left out
  for (int i = start; i < end; ++i)
    if (words[static_cast<std::size_t>(i)].text == "SID" || words[static_cast<std::size_t>(i)].text == "STAR")
    {
      used[static_cast<std::size_t>(i)]          = true;
      marks[static_cast<std::size_t>(i)].reading = word_reading::left_out;
    }
  while (start < end && used[static_cast<std::size_t>(start)])
    ++start;
  while (last_word >= start && used[static_cast<std::size_t>(last_word)])
    --last_word;
  // 108 fix3: not in the data, but shaped as a SID (the first word): read by its name
  std::string sid_by_name_point;   // its basic indicator: the point where it ends (a waypoint)
  if (out.sid.empty() && start < end && start < last_word)
  {
    const std::string& word = words[static_cast<std::size_t>(start)].text;
    const bool         known = finder.places && !finder.places(word).empty();   // a place ("AK5", an airport) stays a place
    if (const std::string point = procedure_basic_indicator_cai(word); !point.empty() && !known)
    {
      out.sid           = word;
      sid_by_name_point = point;
      used[static_cast<std::size_t>(start)]          = true;
      marks[static_cast<std::size_t>(start)].reading = word_reading::sid_by_name;
      marks[static_cast<std::size_t>(start)].detail  = point;
      if (from && finder.procedures_named)   // the data's procedure at the same point
        for (const auto& name : finder.procedures_named(from->ident, point, true))
          if (name != word)
          {
            out.sid_in_data = name;
            break;
          }
      lmbda_note(start, false, fmt::format("{}: a SID by its name (not in the navigation data): its path is not drawn; {} is a waypoint", word, point));
    }
  }
  if (to && finder.procedure && last_word >= start && !used[static_cast<std::size_t>(last_word)])
    if (const auto star = finder.procedure(to->ident, words[static_cast<std::size_t>(last_word)].text, false))
    {
      out.star = star->name;
      marks[static_cast<std::size_t>(last_word)].reading = word_reading::star;
      used[static_cast<std::size_t>(last_word)] = true;
      for (int prev = last_word - 1; prev >= start; --prev)
        if (!used[static_cast<std::size_t>(prev)])
        {
          if (std::find(star->transitions.begin(), star->transitions.end(), words[static_cast<std::size_t>(prev)].text) != star->transitions.end())
          {
            out.star_transition                           = words[static_cast<std::size_t>(prev)].text;
            marks[static_cast<std::size_t>(prev)].reading = word_reading::star_transition;
          }
          break;
        }
    }

  if (!sid_name.empty())
    out.sid_checked = true;
  // 108 fix3: not in the data, but shaped as a STAR (the last word): read by its name
  std::string star_by_name_point;   // its basic indicator: the point where it begins (a waypoint)
  if (out.star.empty() && last_word > start && !used[static_cast<std::size_t>(last_word)])
  {
    const std::string& word = words[static_cast<std::size_t>(last_word)].text;
    const bool         known = finder.places && !finder.places(word).empty();   // a place ("AK5", an airport) stays a place
    if (const std::string point = procedure_basic_indicator_cai(word); !point.empty() && !known)
    {
      out.star           = word;
      star_by_name_point = point;
      used[static_cast<std::size_t>(last_word)]          = true;
      marks[static_cast<std::size_t>(last_word)].reading = word_reading::star_by_name;
      marks[static_cast<std::size_t>(last_word)].detail  = point;
      if (to && finder.procedures_named)
        for (const auto& name : finder.procedures_named(to->ident, point, false))
          if (name != word)
          {
            out.star_in_data = name;
            break;
          }
      lmbda_note(last_word, false, fmt::format("{}: a STAR by its name (not in the navigation data): its path is not drawn; {} is a waypoint", word, point));
    }
  }
  else if (!out.star.empty())
    out.star_checked = true;
  // the point a SID / STAR read by its name ends / begins at (the nearest, when the data has it)
  auto lmbda_named_point = [&](const std::string& ident, int word_index) {
    const auto places = finder.places ? finder.places(ident) : std::vector<place_candidate>{};
    if (const place_candidate* place = nearest_cai(places, last))
    {
      out.points.push_back({ place->ident, place->kind, place->lat, place->lon, k_via_direct, false, word_index });
      last = std::make_pair(place->lat, place->lon);
    }
  };
  if (!sid_by_name_point.empty())
    lmbda_named_point(sid_by_name_point, start);

  std::string via = sid_name.empty() ? std::string(k_via_direct) : sid_name;
  int         airway_word = -1;   // build 115: the airway word waiting for its exit fix
  for (int i = start; i < end; ++i)
  {
    if (used[static_cast<std::size_t>(i)])
      continue;
    const std::string& word = words[static_cast<std::size_t>(i)].text;
    if (word == k_word_vectors || word == "RV")   // 116 fix1: ATC's vectors: direct on the map and in the FMS file
    {
      via                                        = k_via_direct;
      airway_word                                = -1;
      marks[static_cast<std::size_t>(i)].reading = word_reading::vectors;
      continue;
    }
    if (word == k_via_direct)
    {
      via                                        = k_via_direct;
      airway_word                                = -1;
      marks[static_cast<std::size_t>(i)].reading = word_reading::direct;
      continue;
    }
    if (const auto at = read_coordinate_cai(word))
    {
      marks[static_cast<std::size_t>(i)].reading = word_reading::coordinate;
      airway_word                                = -1;
      out.points.push_back({ coordinate_word_cai(at->first, at->second), point_kind::map_point, at->first, at->second, via, false, i });
      last = *at;
      via  = k_via_direct;
      continue;
    }
    // an airway: a word like "Q1" between two other words of the route (build 115: followed from
    // the point before it to the fix after it)
    if (i > start && i < last_word && is_airway_word_cai(word))
    {
      via                                        = word;
      airway_word                                = i;
      marks[static_cast<std::size_t>(i)].reading = word_reading::airway;
      continue;
    }
    const std::vector<place_candidate> places = finder.places ? finder.places(word) : std::vector<place_candidate>{};
    const place_candidate*             place  = nearest_cai(places, last);
    // build 115: the airway before this fix: its fixes in between, then this one where the airway has it
    std::optional<place_candidate> airway_exit;
    if (airway_word >= 0 && place != nullptr)
    {
      auto& airway_mark = marks[static_cast<std::size_t>(airway_word)];
      const auto result = finder.airway && !out.points.empty()
                              ? finder.airway(via, place_candidate{ out.points.back().ident, out.points.back().kind, out.points.back().lat, out.points.back().lon, "", "" }, word)
                              : airway_follow_result{};
      const std::string entry = out.points.empty() ? std::string("?") : out.points.back().ident;
      switch (result.status)
      {
        case airway_follow::ok:
          for (std::size_t each = 0; each + 1 < result.fixes.size(); ++each)
          {
            const auto& fix = result.fixes[each];
            out.points.push_back({ fix.ident, fix.kind, fix.lat, fix.lon, via, false, airway_word });
          }
          if (!result.fixes.empty())
            airway_exit = result.fixes.back();
          airway_mark.detail = result.fixes.size() <= 1 ? std::string("no fix between") : fmt::format("{} fix{} between", result.fixes.size() - 1, result.fixes.size() == 2 ? "" : "es");
          break;
        case airway_follow::no_data:
          airway_mark.detail = "not followed yet";
          lmbda_note(airway_word, false, fmt::format("{}: the airways are not read (yet): the line goes direct to {}", via, word));
          break;
        case airway_follow::unknown_airway:
          airway_mark.detail = "not in the data";
          lmbda_note(airway_word, true, fmt::format("{}: no airway of that name in the navigation data", via));
          break;
        case airway_follow::entry_not_on:
          airway_mark.detail = "not joined";
          lmbda_note(airway_word, true, fmt::format("{}: {} is not on it", via, entry));
          break;
        case airway_follow::exit_not_on:
          airway_mark.detail = "not joined";
          lmbda_note(airway_word, true, fmt::format("{}: does not join {} and {}", via, entry, word));
          break;
        case airway_follow::wrong_way:
          airway_mark.detail = "not this way";
          lmbda_note(airway_word, true, fmt::format("{}: one way only: not from {} to {}", via, entry, word));
          break;
      }
      airway_word = -1;
      if (airway_exit)
        place = &*airway_exit;
    }
    if (place == nullptr)
    {
      lmbda_note(i, true, fmt::format("{}: not found", word));
      marks[static_cast<std::size_t>(i)].reading = word_reading::not_found;
      airway_word                                = -1;
      continue;
    }
    if (marks[static_cast<std::size_t>(i)].reading == word_reading::unread)
    {
      marks[static_cast<std::size_t>(i)].reading = word_reading::place;
      marks[static_cast<std::size_t>(i)].detail  = point_kind_text_cai(place->kind);
    }
    route_point point{ place->ident, place->kind, place->lat, place->lon, via, false, i };
    // the SID's and the STAR's transitions are written by their procedure (.fms SIDTRANS / STARTRANS)
    point.in_procedure = (!out.sid_transition.empty() && word == out.sid_transition && via == sid_name)
                         || (!out.star_transition.empty() && word == out.star_transition);
    out.points.push_back(std::move(point));
    last = std::make_pair(place->lat, place->lon);
    via  = k_via_direct;
  }
  if (!star_by_name_point.empty())
    lmbda_named_point(star_by_name_point, last_word);
  if (to)
    out.points.push_back({ to->ident, point_kind::airport, to->lat, to->lon, k_via_arrival, false, -1 });
  return out;
}

bool procedure_serves_runway_cai(const procedure_info& procedure, const std::string& runway)
{
  if (runway.empty() || procedure.runways.empty())
    return true;
  const std::string wanted = "RW" + runway;
  return std::find(procedure.runways.begin(), procedure.runways.end(), wanted) != procedure.runways.end();
}

} // namespace mx::flightplan
