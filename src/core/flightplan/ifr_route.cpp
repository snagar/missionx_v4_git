// =====================================================================================
// src/core/flightplan/ifr_route.cpp
// Developer: Snagar.Dev
//
// Role: build 116: see ifr_route.hpp.
// =====================================================================================

#include "core/flightplan/ifr_route.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <queue>
#include <set>
#include <unordered_map>
#include <unordered_set>

#include <fmt/format.h>

#include "core/flightplan/route_parser.hpp"   // route_distance_nm_cai

namespace mx::flightplan
{

namespace
{
constexpr double        k_gate_near_nm   = 2.0;                          // a SID exit is "this" airway fix
constexpr std::uint32_t k_no_airway      = 0xFFFFFFFFu;                  // the state before the first segment
constexpr int           k_stop_check     = 4096;                         // look at the stop flag every N steps
constexpr double        k_infinity       = std::numeric_limits<double>::infinity();

using mx::nav::airway_edge;
using mx::nav::airway_network_cai;

struct start_point
{
  std::uint32_t node{ 0 };
  double        cost{ 0.0 };     // the nm to it from the departure
  std::string   sid;             // "" = direct
};

struct end_point
{
  double      extra{ 0.0 };   // the nm from it to the arrival
  std::string star;
  const ifr_gate* approach{ nullptr };   // build 117: on to this approach's first fix, then the approach
};

double nm_cai(double lat1, double lon1, double lat2, double lon2)
{
  return route_distance_nm_cai(lat1, lon1, lat2, lon2);
}

bool usable_cai(const airway_edge& edge, const ifr_request& request)
{
  const int wanted = request.level == ifr_level::low ? 1 : 2;
  return edge.allowed && edge.level == wanted && edge.base_fl <= request.cruise_fl && request.cruise_fl <= edge.top_fl;
}

// "arriving": a usable segment into the node (the arrival's side), else one out of it
bool has_usable_cai(const airway_network_cai& network, std::uint32_t node, const ifr_request& request, bool arriving)
{
  const auto& edges = network.edges_cai()[node];
  if (!arriving)
    return std::any_of(edges.begin(), edges.end(), [&](const airway_edge& e) { return usable_cai(e, request); });
  for (const auto& out : edges)
  {
    const auto& back = network.edges_cai()[out.to];
    if (std::any_of(back.begin(), back.end(), [&](const airway_edge& e) { return e.to == node && e.airway == out.airway && usable_cai(e, request); }))
      return true;
  }
  return false;
}

// the network's nodes near a place that have a usable segment (a coarse box first)
std::vector<std::uint32_t> nodes_near_cai(const airway_network_cai& network, double lat, double lon, double radius_nm, const ifr_request& request, bool arriving)
{
  std::vector<std::uint32_t> out;
  const double               box_lat = radius_nm / 60.0;
  const double               box_lon = radius_nm / (60.0 * std::max(0.05, std::cos(lat * 3.14159265358979323846 / 180.0)));
  const auto&                nodes   = network.nodes_cai();
  for (std::uint32_t each = 0; each < nodes.size(); ++each)
  {
    const auto& n = nodes[each];
    if (std::abs(n.lat - lat) > box_lat || std::abs(n.lon - lon) > box_lon)
      continue;
    if (nm_cai(lat, lon, n.lat, n.lon) <= radius_nm && has_usable_cai(network, each, request, arriving))
      out.push_back(each);
  }
  return out;
}

// the node of a gate's fix (its name, within k_gate_near_nm) with a usable segment
std::optional<std::uint32_t> gate_node_cai(const airway_network_cai& network, const ifr_gate& gate, const ifr_request& request, bool arriving)
{
  for (const auto node : nodes_near_cai(network, gate.lat, gate.lon, k_gate_near_nm, request, arriving))
    if (network.nodes_cai()[node].ident == gate.fix)
      return node;
  return std::nullopt;
}

struct search_state
{
  double        estimate{ 0.0 };   // cost + the straight line to the arrival
  double        cost{ 0.0 };
  std::uint32_t node{ 0 };
  std::uint32_t airway{ k_no_airway };
  bool operator>(const search_state& other) const { return estimate > other.estimate; }
};

struct found_path
{
  std::vector<std::pair<std::uint32_t, std::uint32_t>> steps;   // node, the airway flown to it (k_no_airway: the first)
  std::string                                          sid;
  std::string                                          star;
  const ifr_gate*                                      approach{ nullptr };   // build 117
  double                                               length_nm{ 0.0 };
};

// one A* search; "extra": per (node, airway) segment key, the cost factor from earlier options
std::optional<found_path> search_cai(const airway_network_cai& network, const ifr_request& request, const std::vector<start_point>& starts,
                                     const std::unordered_map<std::uint32_t, end_point>& ends,
                                     const std::unordered_map<std::uint64_t, double>& penalty, const std::atomic<bool>* stop, bool& stopped)
{
  const auto& nodes = network.nodes_cai();
  const auto& edges = network.edges_cai();
  auto lmbda_key    = [](std::uint32_t node, std::uint32_t airway) { return (static_cast<std::uint64_t>(node) << 32) | airway; };
  auto lmbda_h      = [&](std::uint32_t node) { return nm_cai(nodes[node].lat, nodes[node].lon, request.to_lat, request.to_lon); };

  std::unordered_map<std::uint64_t, double>        best;
  std::unordered_map<std::uint64_t, std::uint64_t> came_from;   // state -> state before it
  std::unordered_map<std::uint64_t, std::size_t>   start_of;    // a start state -> its start point
  std::priority_queue<search_state, std::vector<search_state>, std::greater<>> open;
  for (std::size_t each = 0; each < starts.size(); ++each)
  {
    const auto key = lmbda_key(starts[each].node, k_no_airway);
    if (best.count(key) != 0 && best[key] <= starts[each].cost)
      continue;
    best[key]     = starts[each].cost;
    start_of[key] = each;
    open.push({ starts[each].cost + lmbda_h(starts[each].node), starts[each].cost, starts[each].node, k_no_airway });
  }
  double        best_total = k_infinity;
  std::uint64_t best_end   = 0;
  int           steps      = 0;
  while (!open.empty())
  {
    if (++steps % k_stop_check == 0 && stop != nullptr && stop->load())
    {
      stopped = true;
      return std::nullopt;
    }
    const auto now = open.top();
    open.pop();
    if (now.estimate >= best_total)
      break;
    const auto key = lmbda_key(now.node, now.airway);
    if (now.cost > best[key])
      continue;   // an older, worse entry
    if (const auto end = ends.find(now.node); end != ends.end() && now.airway != k_no_airway)
      if (now.cost + end->second.extra < best_total)
      {
        best_total = now.cost + end->second.extra;
        best_end   = key;
      }
    for (const auto& edge : edges[now.node])
    {
      if (!usable_cai(edge, request))
        continue;
      double step = nm_cai(nodes[now.node].lat, nodes[now.node].lon, nodes[edge.to].lat, nodes[edge.to].lon);
      if (const auto p = penalty.find(lmbda_key(edge.to, edge.airway)); p != penalty.end())
        step *= p->second;
      if (now.airway != k_no_airway && now.airway != edge.airway)
        step += k_ifr_change_nm;
      // 116 fix2: flying away from the arrival costs extra (routes that keep closing in win)
      const double away = lmbda_h(edge.to) - lmbda_h(now.node);
      if (away > 0.0)
        step += away * k_ifr_away_factor;
      const double cost = now.cost + step;
      const auto   next = lmbda_key(edge.to, edge.airway);
      if (const auto it = best.find(next); it != best.end() && it->second <= cost)
        continue;
      best[next]      = cost;
      came_from[next] = key;
      open.push({ cost + lmbda_h(edge.to), cost, edge.to, edge.airway });
    }
  }
  if (best_total == k_infinity)
    return std::nullopt;
  found_path path;
  auto       at = best_end;
  path.star     = ends.at(static_cast<std::uint32_t>(best_end >> 32)).star;
  path.approach = ends.at(static_cast<std::uint32_t>(best_end >> 32)).approach;
  while (true)
  {
    path.steps.emplace_back(static_cast<std::uint32_t>(at >> 32), static_cast<std::uint32_t>(at & 0xFFFFFFFFu));
    const auto before = came_from.find(at);
    if (before == came_from.end())
    {
      path.sid = starts[start_of.at(at)].sid;
      break;
    }
    at = before->second;
  }
  std::reverse(path.steps.begin(), path.steps.end());
  return path;
}

// the route text: [SID] first fix, then "AIRWAY FIX" for each airway flown, [STAR]
ifr_option option_of_cai(const airway_network_cai& network, const ifr_request& request, const found_path& path)
{
  ifr_option  option;
  const auto& nodes = network.nodes_cai();
  option.style      = request.level == ifr_level::low ? k_ifr_style_low : k_ifr_style_high;
  option.sid        = path.sid;
  option.star       = path.star;
  std::vector<std::string> words;
  // 116 fix1: no SID / STAR: ATC's radar vectors on / off the airways (an IFR flight has ATC)
  if (!path.sid.empty())
    words.push_back(path.sid);
  else if (!path.steps.empty())
  {
    const auto& first = nodes[path.steps.front().first];
    words.push_back(nm_cai(request.from_lat, request.from_lon, first.lat, first.lon) > k_ifr_join_nm * 2.0 ? std::string(k_via_direct) : std::string(k_word_vectors));
  }
  std::uint32_t airway_now = k_no_airway;
  double        length     = 0.0;
  double        last_lat   = request.from_lat;
  double        last_lon   = request.from_lon;
  for (std::size_t each = 0; each < path.steps.size(); ++each)
  {
    const auto [node, airway] = path.steps[each];
    const auto& n             = nodes[node];
    option.fixes.push_back({ n.ident, airway == k_no_airway ? std::string{} : network.airway_name_cai(airway), n.lat, n.lon });
    length += nm_cai(last_lat, last_lon, n.lat, n.lon);
    last_lat = n.lat;
    last_lon = n.lon;
    if (each == 0)
    {
      words.push_back(n.ident);
      continue;
    }
    const bool last_of_airway = each + 1 == path.steps.size() || path.steps[each + 1].second != airway;
    if (airway != airway_now)
    {
      words.push_back(network.airway_name_cai(airway));
      airway_now = airway;
      ++option.airways;
    }
    if (last_of_airway)
      words.push_back(n.ident);
  }
  // build 117: on to the approach's first fix (no STAR): "... GALLI DCT IAF" (the approach starts there)
  if (path.approach != nullptr && path.star.empty())
  {
    const auto& fix = *path.approach;
    if (nm_cai(last_lat, last_lon, fix.lat, fix.lon) > k_ifr_join_nm * 2.0)
      words.push_back(k_via_direct);
    if (path.steps.empty() || nodes[path.steps.back().first].ident != fix.fix)
    {
      words.push_back(fix.fix);
      length += nm_cai(last_lat, last_lon, fix.lat, fix.lon);
      last_lat = fix.lat;
      last_lon = fix.lon;
    }
    option.approach     = fix.procedure;
    option.approach_fix = fix.fix;
  }
  length += nm_cai(last_lat, last_lon, request.to_lat, request.to_lon);
  // 116 fix2: a long direct leg off the airways is "DCT" (SimBrief's way); a short one, ATC's vectors
  if (!path.star.empty())
    words.push_back(path.star);
  else if (path.approach != nullptr)
    words.push_back(std::string{});   // the approach's first fix ends it (ATC clears the approach there)
  else
    words.push_back(nm_cai(last_lat, last_lon, request.to_lat, request.to_lon) > k_ifr_join_nm * 2.0 ? std::string(k_via_direct) : std::string(k_word_vectors));
  option.length_nm = length;
  for (const auto& word : words)
    if (!word.empty())
      option.route_text += (option.route_text.empty() ? "" : " ") + word;
  return option;
}

double share_new_cai(const ifr_option& candidate, const std::vector<ifr_option>& options)
{
  std::set<std::string> seen;
  for (const auto& o : options)
    for (const auto& f : o.fixes)
      seen.insert(f.ident);
  if (candidate.fixes.empty())
    return 0.0;
  std::size_t fresh = 0;
  for (const auto& f : candidate.fixes)
    fresh += seen.count(f.ident) == 0 ? 1u : 0u;
  return static_cast<double>(fresh) / static_cast<double>(candidate.fixes.size());
}
} // namespace

// ---------------------------------------------------------------- the shape (116 fix2)

namespace
{
// an x / y plane around the route (nm): good enough to see crossings and turns
struct flat_point
{
  double x{ 0.0 };
  double y{ 0.0 };
};

flat_point flat_cai(double lat, double lon, double mid_lat)
{
  return { lon * 60.0 * std::cos(mid_lat * 3.14159265358979323846 / 180.0), lat * 60.0 };
}

double cross_cai(const flat_point& o, const flat_point& a, const flat_point& b)
{
  return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
}

bool segments_cross_cai(const flat_point& a, const flat_point& b, const flat_point& c, const flat_point& d)
{
  const double d1 = cross_cai(c, d, a);
  const double d2 = cross_cai(c, d, b);
  const double d3 = cross_cai(a, b, c);
  const double d4 = cross_cai(a, b, d);
  return ((d1 > 0.0 && d2 < 0.0) || (d1 < 0.0 && d2 > 0.0)) && ((d3 > 0.0 && d4 < 0.0) || (d3 < 0.0 && d4 > 0.0));
}

double turn_deg_cai(const flat_point& a, const flat_point& b, const flat_point& c)
{
  const double in  = std::atan2(b.y - a.y, b.x - a.x);
  const double out = std::atan2(c.y - b.y, c.x - b.x);
  double       turn = std::abs(out - in) * 180.0 / 3.14159265358979323846;
  if (turn > 180.0)
    turn = 360.0 - turn;
  return turn;
}
} // namespace

bool ifr_shape_ok_cai(const std::vector<ifr_fix>& fixes, double to_lat, double to_lon, std::string* why)
{
  if (fixes.size() < 2)
    return true;
  double mid_lat = to_lat;
  for (const auto& f : fixes)
    mid_lat += f.lat;
  mid_lat /= static_cast<double>(fixes.size() + 1);
  std::vector<flat_point> line;
  for (const auto& f : fixes)
    line.push_back(flat_cai(f.lat, f.lon, mid_lat));
  line.push_back(flat_cai(to_lat, to_lon, mid_lat));
  // crossing itself (segments that do not touch)
  for (std::size_t a = 0; a + 1 < line.size(); ++a)
    for (std::size_t b = a + 2; b + 1 < line.size(); ++b)
      if (segments_cross_cai(line[a], line[a + 1], line[b], line[b + 1]))
      {
        if (why != nullptr)
          *why = fmt::format("crosses itself ({} - {})", fixes[a].ident, a + 1 < fixes.size() ? fixes[a + 1].ident : std::string("the arrival"));
        return false;
      }
  // a sharp turn in mid-route (not at the first fix, the SID's exit, nor the last)
  for (std::size_t at = 1; at + 2 < line.size(); ++at)
    if (turn_deg_cai(line[at - 1], line[at], line[at + 1]) > k_ifr_max_turn_deg)
    {
      if (why != nullptr)
        *why = fmt::format("turns back at {}", fixes[at].ident);
      return false;
    }
  // flying away from the arrival
  double away  = 0.0;
  double total = 0.0;
  for (std::size_t at = 0; at + 1 < fixes.size(); ++at)
  {
    const double before = nm_cai(fixes[at].lat, fixes[at].lon, to_lat, to_lon);
    const double after  = nm_cai(fixes[at + 1].lat, fixes[at + 1].lon, to_lat, to_lon);
    away += std::max(0.0, after - before);
    total += nm_cai(fixes[at].lat, fixes[at].lon, fixes[at + 1].lat, fixes[at + 1].lon);
  }
  total += nm_cai(fixes.back().lat, fixes.back().lon, to_lat, to_lon);
  if (total > 0.0 && away > total * k_ifr_max_away_part)
  {
    if (why != nullptr)
      *why = fmt::format("flies away from the arrival for {:.0f} nm", away);
    return false;
  }
  return true;
}

// ---------------------------------------------------------------- the routes

namespace
{
struct way_setup
{
  std::vector<start_point>                     starts;
  std::unordered_map<std::uint32_t, end_point> ends;
};

// on / off the airways for one way: SIDs and STARs first; else direct legs (Airways only: 30 nm,
// then 60; Airways + direct: up to 35% of the trip, those nm costing 15% more)
way_setup setup_way_cai(const airway_network_cai& network, const ifr_request& request, bool direct)
{
  way_setup    setup;
  const double straight = nm_cai(request.from_lat, request.from_lon, request.to_lat, request.to_lon);
  const double reach    = std::clamp(straight * k_ifr_direct_part, k_ifr_direct_min_nm, k_ifr_direct_max_nm);
  for (const auto& gate : request.sid_exits)
    if (const auto node = gate_node_cai(network, gate, request, false))
      setup.starts.push_back({ *node, nm_cai(request.from_lat, request.from_lon, gate.lat, gate.lon), gate.procedure });
  if (setup.starts.empty())
  {
    if (direct)
      for (const auto node : nodes_near_cai(network, request.from_lat, request.from_lon, reach, request, false))
        setup.starts.push_back({ node, nm_cai(request.from_lat, request.from_lon, network.nodes_cai()[node].lat, network.nodes_cai()[node].lon) * k_ifr_direct_factor, "" });
    else
      for (double radius = k_ifr_join_nm; setup.starts.empty() && radius <= k_ifr_join_nm * 2.0; radius *= 2.0)
        for (const auto node : nodes_near_cai(network, request.from_lat, request.from_lon, radius, request, false))
          setup.starts.push_back({ node, nm_cai(request.from_lat, request.from_lon, network.nodes_cai()[node].lat, network.nodes_cai()[node].lon), "" });
  }
  for (const auto& gate : request.star_entries)
    if (const auto node = gate_node_cai(network, gate, request, true))
    {
      const double extra = nm_cai(gate.lat, gate.lon, request.to_lat, request.to_lon);
      if (setup.ends.count(*node) == 0 || setup.ends[*node].extra > extra)
        setup.ends[*node] = { extra, gate.procedure, nullptr };
    }
  // build 117: no STAR onto these airways: on to an approach's first fix (the arrival runway's)
  if (setup.ends.empty() && !request.approach_entries.empty())
  {
    const double radius = direct ? reach : k_ifr_join_nm * 2.0;
    for (const auto& gate : request.approach_entries)
      for (const auto node : nodes_near_cai(network, gate.lat, gate.lon, radius, request, true))
      {
        const auto&  n     = network.nodes_cai()[node];
        const double extra = nm_cai(n.lat, n.lon, gate.lat, gate.lon) * (direct ? k_ifr_direct_factor : 1.0) + nm_cai(gate.lat, gate.lon, request.to_lat, request.to_lon);
        if (setup.ends.count(node) == 0 || setup.ends[node].extra > extra)
          setup.ends[node] = { extra, "", &gate };
      }
    if (!setup.ends.empty())
      return setup;
  }
  if (direct)   // a direct leg off the airways is always there (it may beat a STAR's long way round)
  {
    for (const auto node : nodes_near_cai(network, request.to_lat, request.to_lon, reach, request, true))
    {
      const double extra = nm_cai(network.nodes_cai()[node].lat, network.nodes_cai()[node].lon, request.to_lat, request.to_lon) * k_ifr_direct_factor;
      if (setup.ends.count(node) == 0 || setup.ends[node].extra > extra)
        setup.ends[node] = { extra, "", nullptr };
    }
  }
  else
    for (double radius = k_ifr_join_nm; setup.ends.empty() && radius <= k_ifr_join_nm * 2.0; radius *= 2.0)
      for (const auto node : nodes_near_cai(network, request.to_lat, request.to_lon, radius, request, true))
        setup.ends[node] = { nm_cai(network.nodes_cai()[node].lat, network.nodes_cai()[node].lon, request.to_lat, request.to_lon), "", nullptr };
  return setup;
}

// up to k_ifr_max_options routes of one way (shapes checked); "zigzags": how many were dropped
std::vector<ifr_option> routes_of_way_cai(const airway_network_cai& network, const ifr_request& request, const way_setup& setup, const char* way,
                                          const std::atomic<bool>* stop, bool& stopped, int& zigzags)
{
  std::vector<ifr_option>                   options;
  const double                              straight = nm_cai(request.from_lat, request.from_lon, request.to_lat, request.to_lon);
  std::unordered_map<std::uint64_t, double> penalty;
  for (int round = 0; round < k_ifr_max_options + 3 && static_cast<int>(options.size()) < k_ifr_max_options; ++round)
  {
    const auto path = search_cai(network, request, setup.starts, setup.ends, penalty, stop, stopped);
    if (!path)
      break;
    for (const auto& [node, airway] : path->steps)
      if (airway != k_no_airway)
      {
        auto& factor = penalty[(static_cast<std::uint64_t>(node) << 32) | airway];
        factor       = std::max(factor, 1.0) * k_ifr_repeat_factor;
      }
    auto option       = option_of_cai(network, request, *path);
    option.way        = way;
    option.long_route = straight > 0.0 && option.length_nm > straight * k_ifr_long_part;
    if (straight > 0.0 && option.length_nm > straight * k_ifr_max_detour)
      continue;
    if (!ifr_shape_ok_cai(option.fixes, request.to_lat, request.to_lon))
    {
      ++zigzags;
      continue;
    }
    if (!options.empty())
    {
      if (option.length_nm > options.front().length_nm * k_ifr_max_longer)
        break;   // the next ones only get longer
      if (share_new_cai(option, options) < k_ifr_min_difference)
        continue;
    }
    options.push_back(std::move(option));
  }
  return options;
}
} // namespace

ifr_result make_ifr_routes_cai(const airway_network_cai& network, const ifr_request& request, const std::atomic<bool>* stop)
{
  ifr_result result;
  result.departure_has_sids = request.departure_has_sids;
  result.arrival_has_stars  = request.arrival_has_stars;
  if (network.empty_cai())
    return result;   // no_airways
  const auto direct  = setup_way_cai(network, request, true);
  const auto airways = setup_way_cai(network, request, false);
  if (direct.starts.empty())
  {
    result.outcome = ifr_outcome::no_way_on;
    return result;
  }
  if (direct.ends.empty())
  {
    result.outcome = ifr_outcome::no_way_off;
    return result;
  }
  bool stopped = false;
  int  zigzags = 0;
  auto with_direct  = routes_of_way_cai(network, request, direct, k_ifr_way_direct, stop, stopped, zigzags);
  std::vector<ifr_option> only_airways;
  if (!airways.starts.empty() && !airways.ends.empty() && !stopped)
    only_airways = routes_of_way_cai(network, request, airways, k_ifr_way_airways, stop, stopped, zigzags);
  // the best of each way first, then the others by length; no near copies; the shortest first
  std::vector<ifr_option> pool;
  for (auto* list : { &with_direct, &only_airways })
    if (!list->empty())
    {
      if (pool.empty() || share_new_cai(list->front(), pool) >= k_ifr_min_difference)
        pool.push_back(list->front());
      list->erase(list->begin());
    }
  std::vector<ifr_option> rest;
  for (auto* list : { &with_direct, &only_airways })
    rest.insert(rest.end(), list->begin(), list->end());
  std::sort(rest.begin(), rest.end(), [](const ifr_option& l, const ifr_option& r) { return l.length_nm < r.length_nm; });
  for (auto& option : rest)
    if (static_cast<int>(pool.size()) < k_ifr_max_options && share_new_cai(option, pool) >= k_ifr_min_difference)
      pool.push_back(std::move(option));
  std::stable_sort(pool.begin(), pool.end(), [](const ifr_option& l, const ifr_option& r) { return l.length_nm < r.length_nm; });
  result.options = std::move(pool);
  if (!result.options.empty())
    result.outcome = ifr_outcome::found;
  else if (zigzags > 0)
    result.outcome = ifr_outcome::only_zigzag;
  else
    result.outcome = stopped ? ifr_outcome::stopped : ifr_outcome::no_route;
  return result;
}

namespace
{
double climb_nm_per_kft_cai(ifr_plane plane)
{
  switch (plane)
  {
    case ifr_plane::jet: return k_ifr_jet_climb_nm_per_kft;
    case ifr_plane::turboprop: return k_ifr_turboprop_climb_nm_per_kft;
    case ifr_plane::piston: break;
  }
  return k_ifr_piston_climb_nm_per_kft;
}

int own_level_ft_cai(ifr_plane plane)
{
  switch (plane)
  {
    case ifr_plane::jet: return k_ifr_jet_ft;
    case ifr_plane::turboprop: return k_ifr_turboprop_ft;
    case ifr_plane::piston: break;
  }
  return k_ifr_piston_ft;
}

int length_top_ft_cai(ifr_plane plane, double distance_nm)
{
  const double per_kft = climb_nm_per_kft_cai(plane) + k_ifr_descent_nm_per_kft;
  const double kft     = distance_nm * k_ifr_climb_descent_part / per_kft;
  return static_cast<int>(std::floor(kft)) * 1000;
}
} // namespace

bool ifr_direction_fits_cai(int feet, double magnetic_course)
{
  if (feet <= 0 || feet > k_ifr_rvsm_top_ft || feet % 1000 != 0)
    return true;
  const bool east = std::fmod(magnetic_course + 360.0, 360.0) < 180.0;
  const bool odd  = (feet / 1000) % 2 == 1;
  return east == odd;
}

ifr_level ifr_first_level_cai(ifr_plane plane, double distance_nm)
{
  if (plane == ifr_plane::jet)
    return ifr_level::high;
  if (plane == ifr_plane::turboprop && length_top_ft_cai(plane, distance_nm) >= k_ifr_high_floor_ft)
    return ifr_level::high;
  return ifr_level::low;
}

ifr_cruise ifr_cruise_cai(const ifr_cruise_input& input)
{
  ifr_cruise cruise;
  cruise.length_top_ft = length_top_ft_cai(input.plane, input.distance_nm);
  // 1. the plane type's level, 2. no higher than the route's length allows
  int feet = std::min(own_level_ft_cai(input.plane), cruise.length_top_ft);
  // 3. the airways' band
  int band_low  = k_ifr_lowest_ft;
  int band_high = k_ifr_rvsm_top_ft;
  if (input.level == ifr_level::low)
    band_high = k_ifr_low_top_ft;
  else
  {
    band_low = k_ifr_high_floor_ft;
    cruise.short_for_high = feet < k_ifr_high_floor_ft;
  }
  feet = std::clamp(feet, band_low, band_high);
  // 4. above the terrain (grid MORA: obstacle clearance included), in whole thousands
  int floor_ft = band_low;
  if (input.terrain_ft && *input.terrain_ft > 0)
  {
    cruise.terrain_ft = ((*input.terrain_ft + 999) / 1000) * 1000;
    floor_ft          = std::max(floor_ft, cruise.terrain_ft);
  }
  feet = std::max(feet, floor_ft);
  feet = (feet / 1000) * 1000;
  // 5. the semicircular rule: a thousand down, or up when down is below the floor
  if (!ifr_direction_fits_cai(feet, input.magnetic_course))
    feet = feet - 1000 >= floor_ft && feet - 1000 <= band_high ? feet - 1000 : feet + 1000;
  cruise.feet = feet;
  return cruise;
}

} // namespace mx::flightplan
