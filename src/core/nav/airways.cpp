// =====================================================================================
// core/nav/airways.cpp
// Developer: Snagar.Dev
//
// Role: build 115: see airways.hpp.
// =====================================================================================

#include "core/nav/airways.hpp"

#include <algorithm>
#include <cmath>
#include <deque>

#include <fmt/format.h>

#include "core/db/apt_dat_reader.hpp"
#include "core/db/text_lines.hpp"

namespace mx::nav
{

namespace
{
constexpr std::size_t k_awy_fields       = 11;     // the fields of a segment line
constexpr double      k_entry_near_nm    = 2.0;    // the entry fix is this near the route's last point
constexpr double      k_nm_per_deg       = 60.0;

std::vector<std::string_view> split_words_cai(std::string_view line)
{
  std::vector<std::string_view> words;
  std::size_t                   at = 0;
  while (at < line.size())
  {
    while (at < line.size() && (line[at] == ' ' || line[at] == '\t' || line[at] == '\r'))
      ++at;
    const std::size_t start = at;
    while (at < line.size() && line[at] != ' ' && line[at] != '\t' && line[at] != '\r')
      ++at;
    if (at > start)
      words.push_back(line.substr(start, at - start));
  }
  return words;
}

int to_int_cai(std::string_view text, int fallback)
{
  int value = 0;
  if (text.empty())
    return fallback;
  for (const char c : text)
  {
    if (c < '0' || c > '9')
      return fallback;
    value = value * 10 + (c - '0');
  }
  return value;
}

double rough_nm_cai(double lat1, double lon1, double lat2, double lon2)
{
  const double dlat = lat2 - lat1;
  const double dlon = (lon2 - lon1) * std::cos((lat1 + lat2) * 0.5 * 3.14159265358979323846 / 180.0);
  return std::sqrt(dlat * dlat + dlon * dlon) * k_nm_per_deg;
}
} // namespace

bool airway_network_cai::load_file_cai(const std::filesystem::path& file, const resolver_fn& resolve, const std::atomic<bool>* stop)
{
  std::error_code ec;
  if (!std::filesystem::is_regular_file(file, ec))
    return false;
  mx::db::for_each_file_line_cai(file, mx::db::k_apt_read_block, [&](std::string_view line) {
    add_line_cai(line, resolve);
    return true;
  }, stop);
  m_stats.stopped = stop != nullptr && stop->load();
  m_stats.nodes   = m_nodes.size();
  m_stats.airways = m_airway_names.size();
  m_missing.clear();
  return !m_stats.stopped;
}

void airway_network_cai::load_text_cai(std::string_view text, const resolver_fn& resolve)
{
  mx::db::for_each_line_cai(text, [&](std::string_view line) {
    add_line_cai(line, resolve);
    return true;
  });
  m_stats.nodes   = m_nodes.size();
  m_stats.airways = m_airway_names.size();
  m_missing.clear();
}

std::optional<std::uint32_t> airway_network_cai::airway_id_cai(const std::string& name) const
{
  const auto it = m_airway_by_name.find(name);
  if (it == m_airway_by_name.end())
    return std::nullopt;
  return it->second;
}

std::uint32_t airway_network_cai::airway_cai(const std::string& name)
{
  if (const auto it = m_airway_by_name.find(name); it != m_airway_by_name.end())
    return it->second;
  const auto id = static_cast<std::uint32_t>(m_airway_names.size());
  m_airway_names.push_back(name);
  m_airway_by_name.emplace(name, id);
  return id;
}

std::optional<std::uint32_t> airway_network_cai::node_cai(const std::string& ident, const std::string& region, int type, const resolver_fn& resolve)
{
  const std::string key = fmt::format("{}|{}|{}", ident, region, type);
  if (const auto it = m_node_by_key.find(key); it != m_node_by_key.end())
    return it->second;
  if (m_missing.count(key) != 0)
    return std::nullopt;
  const auto at = resolve ? resolve(ident, region, type) : std::nullopt;
  if (!at)
  {
    m_missing.emplace(key, true);
    ++m_stats.ends_not_found;
    return std::nullopt;
  }
  const auto id = static_cast<std::uint32_t>(m_nodes.size());
  m_nodes.push_back({ ident, region, type, at->first, at->second });
  m_edges.emplace_back();
  m_node_by_key.emplace(key, id);
  m_nodes_by_ident[ident].push_back(id);
  return id;
}

void airway_network_cai::add_line_cai(std::string_view line, const resolver_fn& resolve)
{
  ++m_stats.lines;
  const auto words = split_words_cai(line);
  if (words.size() < k_awy_fields)
    return;   // the header ("I", "1100 Version ..."), "99", blank lines
  const int type_a = to_int_cai(words[2], -1);
  const int type_b = to_int_cai(words[5], -1);
  const int level  = to_int_cai(words[7], -1);
  if (type_a < 0 || type_b < 0 || level < 1 || level > 2 || words[6].size() != 1)
    return;
  const auto a = node_cai(std::string(words[0]), std::string(words[1]), type_a, resolve);
  const auto b = node_cai(std::string(words[3]), std::string(words[4]), type_b, resolve);
  if (!a || !b)
    return;
  const char direction = words[6][0];   // N both, F a->b only, B b->a only
  const auto base      = static_cast<std::int16_t>(to_int_cai(words[8], 0));
  const auto top       = static_cast<std::int16_t>(to_int_cai(words[9], 999));
  std::string_view names = words[10];
  std::size_t      from  = 0;
  while (from <= names.size())
  {
    const std::size_t dash = names.find('-', from);
    const auto        name = names.substr(from, dash == std::string_view::npos ? std::string_view::npos : dash - from);
    if (!name.empty())
    {
      const auto airway = airway_cai(std::string(name));
      m_edges[*a].push_back({ *b, airway, static_cast<std::uint8_t>(level), base, top, direction != 'B' });
      m_edges[*b].push_back({ *a, airway, static_cast<std::uint8_t>(level), base, top, direction != 'F' });
      ++m_stats.segments;
      m_segments.push_back({ *a, *b, airway, static_cast<std::uint8_t>(level), direction, base, top });   // 116 fix5
      index_segment_cai(static_cast<std::uint32_t>(m_segments.size() - 1));
    }
    if (dash == std::string_view::npos)
      break;
    from = dash + 1;
  }
}

airway_walk airway_network_cai::walk_cai(const std::string& airway, const std::string& entry_ident, double entry_lat, double entry_lon,
                                         const std::string& exit_ident) const
{
  airway_walk walk;
  if (m_edges.empty())
    return walk;   // no_data
  const auto id = airway_id_cai(airway);
  if (!id)
  {
    walk.status = airway_walk_status::unknown_airway;
    return walk;
  }
  // the entry: fixes of that name on the airway, the one nearest the route's last point
  std::vector<std::uint32_t> entries;
  if (const auto it = m_nodes_by_ident.find(entry_ident); it != m_nodes_by_ident.end())
    for (const auto node : it->second)
      if (std::any_of(m_edges[node].begin(), m_edges[node].end(), [&](const airway_edge& e) { return e.airway == *id; }))
        entries.push_back(node);
  std::sort(entries.begin(), entries.end(), [&](std::uint32_t l, std::uint32_t r) {
    return rough_nm_cai(entry_lat, entry_lon, m_nodes[l].lat, m_nodes[l].lon) < rough_nm_cai(entry_lat, entry_lon, m_nodes[r].lat, m_nodes[r].lon);
  });
  if (entries.empty() || rough_nm_cai(entry_lat, entry_lon, m_nodes[entries.front()].lat, m_nodes[entries.front()].lon) > k_entry_near_nm)
  {
    walk.status = airway_walk_status::entry_not_on;
    return walk;
  }
  // breadth first along the airway only (an airway is a line, or a few branches)
  auto lmbda_search = [&](bool respect_one_way) -> std::optional<std::vector<std::uint32_t>> {
    const std::uint32_t                           start = entries.front();
    std::unordered_map<std::uint32_t, std::uint32_t> came_from{ { start, start } };
    std::deque<std::uint32_t>                     queue{ start };
    while (!queue.empty())
    {
      const auto node = queue.front();
      queue.pop_front();
      if (node != start && m_nodes[node].ident == exit_ident)
      {
        std::vector<std::uint32_t> path;
        for (auto at = node; at != start; at = came_from[at])
          path.push_back(at);
        std::reverse(path.begin(), path.end());
        return path;
      }
      for (const auto& edge : m_edges[node])
        if (edge.airway == *id && (edge.allowed || !respect_one_way) && came_from.count(edge.to) == 0)
        {
          came_from.emplace(edge.to, node);
          queue.push_back(edge.to);
        }
    }
    return std::nullopt;
  };
  if (const auto path = lmbda_search(true))
  {
    walk.status = airway_walk_status::ok;
    for (const auto node : *path)
      walk.fixes.push_back(m_nodes[node]);
    return walk;
  }
  walk.status = lmbda_search(false) ? airway_walk_status::wrong_way : airway_walk_status::exit_not_on;
  return walk;
}

// 116 fix5: the map's squares
namespace
{
constexpr int k_cell_lon_count = 360;
int cell_key_cai(int lat, int lon)
{
  return (lat + 90) * k_cell_lon_count + (lon + 180);
}
constexpr int k_cell_most = 400;   // a segment spread over more squares than this (a long ocean one): its ends' squares only
} // namespace

void airway_network_cai::index_segment_cai(std::uint32_t id)
{
  const auto& seg = m_segments[id];
  const auto& a   = m_nodes[seg.a];
  const auto& b   = m_nodes[seg.b];
  const int   lat_lo = static_cast<int>(std::floor(std::min(a.lat, b.lat)));
  const int   lat_hi = static_cast<int>(std::floor(std::max(a.lat, b.lat)));
  double      lon_lo = std::min(a.lon, b.lon);
  double      lon_hi = std::max(a.lon, b.lon);
  const bool  wraps  = lon_hi - lon_lo > 180.0;   // across the date line: its ends' squares only
  const int   count  = (lat_hi - lat_lo + 1) * (static_cast<int>(std::floor(lon_hi)) - static_cast<int>(std::floor(lon_lo)) + 1);
  if (wraps || count > k_cell_most)
  {
    m_cells[cell_key_cai(static_cast<int>(std::floor(a.lat)), static_cast<int>(std::floor(a.lon)))].push_back(id);
    if (std::floor(a.lat) != std::floor(b.lat) || std::floor(a.lon) != std::floor(b.lon))
      m_cells[cell_key_cai(static_cast<int>(std::floor(b.lat)), static_cast<int>(std::floor(b.lon)))].push_back(id);
    return;
  }
  for (int lat = lat_lo; lat <= lat_hi; ++lat)
    for (int lon = static_cast<int>(std::floor(lon_lo)); lon <= static_cast<int>(std::floor(lon_hi)); ++lon)
      m_cells[cell_key_cai(std::clamp(lat, -90, 89), std::clamp(lon, -180, 179))].push_back(id);
}

std::vector<std::uint32_t> airway_network_cai::segments_in_box_cai(double min_lat, double max_lat, double min_lon, double max_lon, int levels) const
{
  std::vector<std::uint32_t> out;
  if (m_segments.empty())
    return out;
  std::vector<bool> seen(m_segments.size(), false);
  const int lat_lo = std::clamp(static_cast<int>(std::floor(min_lat)), -90, 89);
  const int lat_hi = std::clamp(static_cast<int>(std::floor(max_lat)), -90, 89);
  auto lmbda_lon_range = [&](int lon_lo, int lon_hi) {
    for (int lat = lat_lo; lat <= lat_hi; ++lat)
      for (int lon = lon_lo; lon <= lon_hi; ++lon)
        if (const auto it = m_cells.find(cell_key_cai(lat, lon)); it != m_cells.end())
          for (const auto id : it->second)
            if (!seen[id] && ((levels & m_segments[id].level) != 0))
            {
              seen[id] = true;
              out.push_back(id);
            }
  };
  const int lon_lo = static_cast<int>(std::floor(min_lon));
  const int lon_hi = static_cast<int>(std::floor(max_lon));
  if (max_lon - min_lon >= 360.0)
    lmbda_lon_range(-180, 179);
  else if (lon_lo < -180 || lon_hi > 179)   // the view crosses the date line
  {
    lmbda_lon_range(std::max(lon_lo, -180), std::min(lon_hi, 179));
    if (lon_lo < -180)
      lmbda_lon_range(lon_lo + 360, 179);
    if (lon_hi > 179)
      lmbda_lon_range(-180, lon_hi - 360);
  }
  else
    lmbda_lon_range(lon_lo, lon_hi);
  return out;
}

} // namespace mx::nav
