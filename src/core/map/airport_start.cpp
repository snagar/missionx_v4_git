// core/map/airport_start.cpp
//
// Role:
//   Start positions at an airport (see airport_start.hpp).

#include "core/map/airport_start.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

#include <fmt/format.h>

#include "core/db/sqlite_db.hpp"

namespace mx::map
{
namespace
{

std::string lower_cai(std::string text)
{
  std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return text;
}

bool has_cai(const std::string& text, const char* word)
{
  return text.find(word) != std::string::npos;
}

} // namespace

// The same rules as xp_queries_cai::ramps_cai(category) (ramps_vu's flags), on one row.
bool ramp_fits_cai(const mx::db::ramp_row& ramp, std::optional<mx::db::plane_category> category)
{
  const std::string fp   = lower_cai(ramp.for_planes);
  const std::string name = lower_cai(ramp.name);
  if (!category)
    category = mx::db::plane_category::props;   // build 42: not known = props first (was: any ramp)
  using pc = mx::db::plane_category;
  switch (*category)
  {
    case pc::helos:          return ramp.is_helipad || has_cai(fp, "helos") || has_cai(name, "heli");
    // tests fix (build 46): a ramp with no "for planes" whose name says heli ("Old Heli Spot",
    // apt.dat row 15) is for helicopters only, not "any plane"
    case pc::props:
    case pc::prop_floats:    return !ramp.is_helipad && (has_cai(fp, "|props|") || has_cai(name, "general") || (fp.empty() && !has_cai(name, "heli")));
    case pc::turboprops:
      return !ramp.is_helipad && (has_cai(fp, "turboprops") || has_cai(fp, "|props|") || has_cai(name, "general") || (fp.empty() && !has_cai(name, "heli")));
    case pc::jets:           return !ramp.is_helipad && (has_cai(fp, "jet") || has_cai(fp, "heavy"));
    case pc::airliner:       return !ramp.is_helipad && (has_cai(fp, "jet") || has_cai(fp, "heavy") || has_cai(name, "term"));
    case pc::heavy_airliner: return !ramp.is_helipad && (has_cai(fp, "heavy") || ramp.width_code == "E" || ramp.width_code == "F");
  }
  return false;
}

namespace
{
// build 42 fix1: apt.dat can hold -7 or 370; shown and used as 0..360
double heading_360_cai(double h)
{
  h = std::fmod(h, 360.0);
  return h < 0.0 ? h + 360.0 : h;
}
} // namespace

std::vector<start_choice> start_choices_cai(const std::vector<mx::db::ramp_row>& ramps, const std::vector<mx::db::runway_row>& runways,
                                            std::optional<mx::db::plane_category> category)
{
  std::vector<start_choice> out;
  for (const auto& r : ramps)
  {
    start_choice c;
    c.what        = start_choice::kind::ramp;
    c.label       = r.name.empty() ? (r.is_helipad ? "Helipad" : "Ramp") : r.name;
    c.lat         = r.lat;
    c.lon         = r.lon;
    c.heading_deg = heading_360_cai(r.heading_deg);
    c.fits        = ramp_fits_cai(r, category);
    out.push_back(std::move(c));
  }
  // fitting ramps first, then by name (stable: the file's order inside each group)
  std::stable_sort(out.begin(), out.end(), [](const start_choice& a, const start_choice& b) { return a.fits && !b.fits; });

  // every runway end (longest runway first: runways_cai() orders by landing length)
  std::vector<start_choice> ends;
  for (const auto& w : runways)
  {
    start_choice a;
    a.what        = start_choice::kind::runway;
    a.label       = "Runway " + (w.end1.empty() ? std::string("?") : w.end1);
    a.lat         = w.lat1;
    a.lon         = w.lon1;
    a.heading_deg = mx::db::sql_bearing_cai(w.lat1, w.lon1, w.lat2, w.lon2);
    start_choice b;
    b.what        = start_choice::kind::runway;
    b.label       = "Runway " + (w.end2.empty() ? std::string("?") : w.end2);
    b.lat         = w.lat2;
    b.lon         = w.lon2;
    b.heading_deg = mx::db::sql_bearing_cai(w.lat2, w.lon2, w.lat1, w.lon1);
    ends.push_back(std::move(a));
    ends.push_back(std::move(b));
  }

  // the suggestion: the first fitting ramp, else the longest runway's first end
  if (!out.empty() && out.front().fits)
    out.front().suggested = true;
  else if (!ends.empty())
  {
    ends.front().suggested = true;
    out.insert(out.begin(), ends.front());
    ends.erase(ends.begin());
  }
  out.insert(out.end(), ends.begin(), ends.end());
  return out;
}

plane_type_choice effective_plane_type_cai(const std::string& mission_type, const std::string& forced_type, const std::string& guessed_type)
{
  if (auto c = mx::db::plane_category_from_text_cai(mission_type))
    return { *c, "Mission info" };
  if (auto c = mx::db::plane_category_from_text_cai(forced_type))
    return { *c, "Settings > Force plane type" };
  if (auto c = mx::db::plane_category_from_text_cai(guessed_type))
    return { *c, "the plane in X-Plane" };
  return { mx::db::plane_category::props, "not known: props first" };
}

// ---- build 41: a random ramp, the land area ------------------------------------------

std::vector<mx::db::plane_category> ramp_search_order_cai(mx::db::plane_category category)
{
  using pc = mx::db::plane_category;
  switch (category)
  {
    case pc::props:
    case pc::prop_floats:    return { pc::props, pc::turboprops, pc::jets };   // build 92: GA never above jets
    case pc::turboprops:     return { pc::turboprops, pc::jets };
    case pc::jets:           return { pc::jets, pc::airliner, pc::heavy_airliner };
    case pc::airliner:       return { pc::airliner, pc::heavy_airliner, pc::jets };
    case pc::heavy_airliner: return { pc::heavy_airliner, pc::airliner, pc::jets };
    case pc::helos:          return {};
  }
  return {};
}

namespace
{

std::optional<std::size_t> random_of_cai(const std::vector<std::size_t>& list, std::mt19937& rng)
{
  if (list.empty())
    return std::nullopt;
  std::uniform_int_distribution<std::size_t> pick(0, list.size() - 1);
  return list[pick(rng)];
}

// meters between two points (haversine; enough for ramp distances)
double meters_cai(double lat1, double lon1, double lat2, double lon2)
{
  constexpr double k_r   = 6371000.0;
  constexpr double k_rad = 3.14159265358979323846 / 180.0;
  const double     dlat  = (lat2 - lat1) * k_rad;
  const double     dlon  = (lon2 - lon1) * k_rad;
  const double     a     = std::sin(dlat / 2) * std::sin(dlat / 2) + std::cos(lat1 * k_rad) * std::cos(lat2 * k_rad) * std::sin(dlon / 2) * std::sin(dlon / 2);
  return 2.0 * k_r * std::asin(std::min(1.0, std::sqrt(a)));
}

} // namespace

const char* ramp_use_text_cai(ramp_use use)
{
  switch (use)
  {
    case ramp_use::any:     return "any";
    case ramp_use::cargo:   return "cargo";
    case ramp_use::airline: return "airline";
  }
  return "any";
}

ramp_use default_ramp_use_cai(std::optional<mx::db::plane_category> category)
{
  using pc = mx::db::plane_category;
  return category && (*category == pc::airliner || *category == pc::heavy_airliner) ? ramp_use::airline : ramp_use::any;
}

namespace
{
// build 92: GA never above jets: a ramp only for heavies (or ICAO code E / F) is too big
bool too_big_for_ga_cai(const mx::db::ramp_row& ramp)
{
  const std::string planes = lower_cai(ramp.for_planes);
  if (has_cai(planes, "jet") || has_cai(planes, "prop"))
    return false;   // the ramp also takes jets or props
  return has_cai(planes, "heavy") || ramp.width_code == "E" || ramp.width_code == "F";
}
} // namespace

bool ramp_is_for_use_cai(const mx::db::ramp_row& ramp, ramp_use use, const std::string& airline)
{
  if (ramp.is_helipad)
    return use == ramp_use::any;
  const std::string operation = lower_cai(ramp.operation_type);
  switch (use)
  {
    case ramp_use::any:   return true;
    case ramp_use::cargo: return operation == "cargo";
    case ramp_use::airline:
    {
      const bool gate = lower_cai(ramp.location_type) == "gate" || operation == "airline" || has_cai(lower_cai(ramp.name), "term");
      if (!gate || operation == "cargo" || operation == "military")
        return false;
      // the airline's own gates (when the airline is known and the gate lists airlines)
      if (!airline.empty() && !ramp.airlines.empty())
        return has_cai(" " + lower_cai(ramp.airlines) + " ", (" " + lower_cai(airline) + " ").c_str());
      return true;
    }
  }
  return false;
}

ramp_pick pick_ramp_for_cai(const std::vector<mx::db::ramp_row>& ramps, const ramp_wish& wish, std::mt19937& rng)
{
  using pc = mx::db::plane_category;
  ramp_pick                pick;
  std::vector<std::size_t> list;
  const pc                 category = wish.category.value_or(pc::props);   // build 42: not known = props first, then bigger
  if (category == pc::helos)
  {
    // helipads first
    for (std::size_t index = 0; index < ramps.size(); ++index)
      if (ramps[index].is_helipad || ramp_fits_cai(ramps[index], pc::helos))
        list.push_back(index);
    if (!list.empty())
    {
      pick.index = random_of_cai(list, rng);
      pick.why   = ramps[*pick.index].is_helipad ? "a helipad" : "a ramp for helicopters";
      return pick;
    }
    // then prop and turboprop ramps (never bigger) that are not near a jet's gate
    std::vector<std::size_t> gates;
    for (std::size_t index = 0; index < ramps.size(); ++index)
      if (!ramps[index].is_helipad && (ramp_fits_cai(ramps[index], pc::jets) || ramp_fits_cai(ramps[index], pc::airliner) || ramp_fits_cai(ramps[index], pc::heavy_airliner)))
        gates.push_back(index);
    for (std::size_t index = 0; index < ramps.size(); ++index)
    {
      if (ramps[index].is_helipad || !(ramp_fits_cai(ramps[index], pc::props) || ramp_fits_cai(ramps[index], pc::turboprops)))
        continue;
      const bool near_gate = std::any_of(gates.begin(), gates.end(), [&](std::size_t gate) {
        return gate != index && meters_cai(ramps[index].lat, ramps[index].lon, ramps[gate].lat, ramps[gate].lon) < k_helo_gate_clearance_m;
      });
      if (!near_gate)
        list.push_back(index);
    }
    pick.index = random_of_cai(list, rng);
    pick.why   = pick.index ? "no helipad: a prop / turboprop ramp away from the gates" : "no helipad and no small ramp";
    return pick;
  }
  // the sizes in order; with a use: that use first (in every size), then any ramp
  std::vector<ramp_use> uses;
  if (wish.use != ramp_use::any)
    uses.push_back(wish.use);
  uses.push_back(ramp_use::any);
  const bool small_plane = category == pc::props || category == pc::prop_floats || category == pc::turboprops;
  for (const ramp_use use : uses)
    for (const auto size : ramp_search_order_cai(category))
    {
      list.clear();
      for (std::size_t index = 0; index < ramps.size(); ++index)
        if (!ramps[index].is_helipad && ramp_fits_cai(ramps[index], size) && ramp_is_for_use_cai(ramps[index], use, wish.airline) &&
            !(small_plane && too_big_for_ga_cai(ramps[index])))
          list.push_back(index);
      if (list.empty())
        continue;
      pick.index = random_of_cai(list, rng);
      pick.why   = fmt::format("{} ramp{}", mx::db::plane_category_text_cai(size),
                               use == ramp_use::cargo     ? ", a cargo ramp"
                               : use == ramp_use::airline ? (wish.airline.empty() ? ", an airline gate" : ", the airline's gate")
                               : wish.use != ramp_use::any ? fmt::format(" (no {} ramp)", ramp_use_text_cai(wish.use))
                                                           : std::string{});
      return pick;
    }
  pick.why = fmt::format("no ramp for {}", mx::db::plane_category_text_cai(category));
  return pick;
}

std::optional<std::size_t> pick_ramp_cai(const std::vector<mx::db::ramp_row>& ramps, std::optional<mx::db::plane_category> category,
                                         std::mt19937& rng)
{
  ramp_wish wish;
  wish.category = category;
  return pick_ramp_for_cai(ramps, wish, rng).index;
}

std::vector<lat_lon> parse_boundary_cai(const std::string& text)
{
  std::vector<lat_lon> out;
  std::size_t          pos = 0;
  while (pos < text.size())
  {
    const std::size_t bar   = text.find('|', pos);
    const std::string part  = text.substr(pos, bar == std::string::npos ? std::string::npos : bar - pos);
    const std::size_t comma = part.find(',');
    if (comma != std::string::npos)
      out.emplace_back(std::strtod(part.c_str(), nullptr), std::strtod(part.c_str() + comma + 1, nullptr));
    if (bar == std::string::npos)
      break;
    pos = bar + 1;
  }
  if (out.size() < 3)
    out.clear();
  return out;
}

std::vector<lat_lon> land_area_cai(const std::string& boundary, const std::vector<mx::db::runway_row>& runways, double grace_m)
{
  if (auto b = parse_boundary_cai(boundary); !b.empty())
    return b;
  if (runways.empty())
    return {};

  // work in local meters around the first runway (flat; fine for an airport)
  constexpr double k_rad   = 3.14159265358979323846 / 180.0;
  constexpr double k_m_deg = 111320.0;
  const double     lat0    = runways.front().lat1;
  const double     lon0    = runways.front().lon1;
  const double     kx      = k_m_deg * std::cos(lat0 * k_rad);
  struct xy
  {
    double x, y;
  };
  std::vector<xy> pts;
  for (const auto& w : runways)
  {
    const xy    a{ (w.lon1 - lon0) * kx, (w.lat1 - lat0) * k_m_deg };
    const xy    b{ (w.lon2 - lon0) * kx, (w.lat2 - lat0) * k_m_deg };
    const double len = std::hypot(b.x - a.x, b.y - a.y);
    if (len < 1.0)
      continue;
    const double ux = (b.x - a.x) / len;
    const double uy = (b.y - a.y) / len;
    const double h  = std::max(w.width_m, 1.0) * 0.5 + grace_m;
    const xy     a2{ a.x - ux * grace_m, a.y - uy * grace_m };
    const xy     b2{ b.x + ux * grace_m, b.y + uy * grace_m };
    pts.push_back({ a2.x - uy * h, a2.y + ux * h });
    pts.push_back({ a2.x + uy * h, a2.y - ux * h });
    pts.push_back({ b2.x - uy * h, b2.y + ux * h });
    pts.push_back({ b2.x + uy * h, b2.y - ux * h });
  }
  if (pts.size() < 3)
    return {};

  // convex hull (monotone chain), counter-clockwise
  std::sort(pts.begin(), pts.end(), [](const xy& p, const xy& q) { return p.x < q.x || (p.x == q.x && p.y < q.y); });
  auto            cross = [](const xy& o, const xy& p, const xy& q) { return (p.x - o.x) * (q.y - o.y) - (p.y - o.y) * (q.x - o.x); };
  std::vector<xy> hull(pts.size() * 2);
  std::size_t     k = 0;
  for (const auto& p : pts)
  {
    while (k >= 2 && cross(hull[k - 2], hull[k - 1], p) <= 0.0)
      --k;
    hull[k++] = p;
  }
  for (std::size_t i = pts.size() - 1, t = k + 1; i > 0; --i)
  {
    const auto& p = pts[i - 1];
    while (k >= t && cross(hull[k - 2], hull[k - 1], p) <= 0.0)
      --k;
    hull[k++] = p;
  }
  hull.resize(k > 0 ? k - 1 : 0);

  std::vector<lat_lon> out;
  out.reserve(hull.size());
  for (const auto& p : hull)
    out.emplace_back(lat0 + p.y / k_m_deg, lon0 + p.x / kx);
  return out;
}

bool plane_at_airport_cai(double plane_lat, double plane_lon, double airport_lat, double airport_lon, const std::vector<mx::db::runway_row>& runways,
                          const std::vector<mx::db::ramp_row>& ramps)
{
  for (const auto& ramp : ramps)
    if (meters_cai(plane_lat, plane_lon, ramp.lat, ramp.lon) <= k_at_airport_ramp_m)
      return true;
  if (const auto area = land_area_cai("", runways, k_at_airport_grace_m); area.size() >= 3)
  {
    // ray casting on lat / lon (an airport is small)
    bool inside = false;
    for (std::size_t index = 0, before = area.size() - 1; index < area.size(); before = index++)
    {
      const auto& [lat_a, lon_a] = area[index];
      const auto& [lat_b, lon_b] = area[before];
      if ((lat_a > plane_lat) != (lat_b > plane_lat) && plane_lon < (lon_b - lon_a) * (plane_lat - lat_a) / (lat_b - lat_a) + lon_a)
        inside = !inside;
    }
    if (inside)
      return true;
  }
  return runways.empty() && ramps.empty() && meters_cai(plane_lat, plane_lon, airport_lat, airport_lon) <= k_at_airport_datum_m;
}

} // namespace mx::map
