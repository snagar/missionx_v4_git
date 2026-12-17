// =====================================================================================
// core/db/apt_dat_reader.cpp
// Developer: Snagar.Dev
//
// Role:
//   apt.dat reader (see apt_dat_reader.hpp). Row layouts follow Laminar's apt.dat 1200
//   specification (and the v3 OptimizeAptDat field mapping).
// =====================================================================================

#include "core/db/apt_dat_reader.hpp"

#include <cmath>

#include "core/db/sqlite_db.hpp"
#include "core/db/text_lines.hpp"
#include "core/util/number_parse.hpp"

namespace mx::db
{

namespace
{

constexpr double k_earth_radius_m = 6371008.8;
constexpr int    k_surface_water  = 13;   // apt.dat surface code for water

double word_double_cai(std::string_view w, double fallback = 0.0)
{
  const char* p = w.data();
  double      v = 0.0;
  return mx::util::parse_double_cai(p, w.data() + w.size(), v) ? v : fallback;
}

int word_int_cai(std::string_view w, int fallback = 0)
{
  // Some files write whole numbers as "3.00"; read as a number and round down.
  const char* p = w.data();
  double      v = 0.0;
  return mx::util::parse_double_cai(p, w.data() + w.size(), v) ? static_cast<int>(v) : fallback;
}

// The text from word "from" to the end of the line (names with spaces).
std::string rest_cai(std::string_view line, const std::vector<std::string_view>& words, std::size_t from)
{
  if (from >= words.size())
    return {};
  std::string_view rest = line.substr(static_cast<std::size_t>(words[from].data() - line.data()));
  while (!rest.empty() && (rest.back() == ' ' || rest.back() == '\t'))
    rest.remove_suffix(1);
  return std::string(rest);
}

// Rows the reader uses; every other row is skipped before it is split into words.
bool wanted_row_cai(int c)
{
  switch (c)
  {
    case 1: case 15: case 16: case 17: case 99: case 100: case 101: case 102: case 130:
    case 1300: case 1301: case 1302:
      return true;
    default: return c >= 1050 && c <= 1056;
  }
}

bool valid_lat_lon_cai(double lat, double lon)
{
  return lat >= -90.0 && lat <= 90.0 && lon >= -180.0 && lon <= 180.0 && !(lat == 0.0 && lon == 0.0);
}

// Reads apt.dat lines and builds airports.
class apt_parser
{
public:
  apt_parser(const apt_sink& sink, apt_read_stats& stats) : m_sink(sink), m_stats(stats) {}

  bool line_cai(std::string_view line)
  {
    ++m_stats.lines;
    // The row code first: most apt.dat lines are taxiway and pavement rows we skip, so
    // they are never split into words.
    const char*  p    = line.data();
    std::int64_t code = 0;
    if (!mx::util::parse_int_cai(p, line.data() + line.size(), code))
      return true;   // "I", "A", empty lines, comments
    const int c = static_cast<int>(code);
    const bool boundary_node = c >= 111 && c <= 116;   // also taxiway/pavement nodes: only read inside our boundary
    if (boundary_node ? !(m_in_boundary && m_in_airport) : !wanted_row_cai(c))
    {
      if (m_in_boundary && m_in_airport)
      {
        m_in_boundary = false;   // not closed: not used
        m_boundary.clear();
      }
      m_last_code = c;
      return true;
    }
    split_words_cai(line, m_words);
    const int prev = m_last_code;
    m_last_code    = c;

    switch (c)
    {
      case 1:
      case 16:
      case 17:
        if (!flush_cai())
          return false;
        start_airport_cai(c, line);
        return true;
      case 99:
        return flush_cai();
      default:
        break;
    }
    if (!m_in_airport)
      return true;

    // The boundary: 130, then 111/112 nodes, closed by 113/114. Any other row ends it.
    if (m_in_boundary)
    {
      if (c >= 111 && c <= 114)
      {
        boundary_node_cai();
        if (c >= 113)
        {
          m_in_boundary   = false;
          m_boundary_done = true;
          m_air.boundary  = std::move(m_boundary);
          m_boundary.clear();
        }
        return true;
      }
      m_in_boundary = false;   // not closed: not used
      m_boundary.clear();
    }

    switch (c)
    {
      case 100: land_runway_cai(); break;
      case 101: water_runway_cai(); break;
      case 102: helipad_cai(); break;
      case 1300: ramp_cai(line); break;
      case 1301:
        if (prev == 1300 && !m_air.ramps.empty())
          ramp_meta_cai(line);
        break;
      case 15: old_ramp_cai(line); break;
      case 1302:
        if (m_words.size() >= 2)
          m_air.meta.emplace_back(std::string(m_words[1]), rest_cai(line, m_words, 2));
        break;
      case 130:
        if (!m_boundary_done)
        {
          m_in_boundary = true;
          m_boundary.clear();
        }
        break;
      default:
        if (c >= 1050 && c <= 1056)
          freq_cai(c, line);
        break;
    }
    return true;
  }

  bool flush_cai()
  {
    if (!m_in_airport)
      return true;
    m_in_airport = false;
    finish_airport_cai(m_air);
    ++m_stats.airports;
    const bool go_on = m_sink(std::move(m_air));
    m_air            = apt_airport{};
    if (!go_on)
      m_stats.stopped = true;
    return go_on;
  }

private:
  void start_airport_cai(int code, std::string_view line)
  {
    m_air           = apt_airport{};
    m_in_airport    = true;
    m_in_boundary   = false;
    m_boundary_done = false;
    m_boundary.clear();
    m_air.type = static_cast<airport_type>(code);
    // 1 <elev ft> <deprecated> <deprecated> <ident> <name...>
    if (m_words.size() >= 5)
    {
      m_air.elev_ft = word_int_cai(m_words[1]);
      m_air.ident   = std::string(m_words[4]);
      m_air.name    = rest_cai(line, m_words, 5);
    }
    else
    {
      ++m_stats.bad_lines;
      m_in_airport = false;   // nothing to name it by
    }
  }

  void land_runway_cai()
  {
    // 100 width surface shoulder smooth centre_lights edge_lights auto_signs
    //     [end: number lat lon displaced blast markings approach_lights tdz reil] x 2
    if (m_words.size() < 8 + 9 + 4)
    {
      ++m_stats.bad_lines;
      return;
    }
    apt_runway rw;
    rw.code       = 100;
    rw.width_m    = word_double_cai(m_words[1]);
    rw.surface    = word_int_cai(m_words[2]);
    rw.shoulder   = word_int_cai(m_words[3]);
    rw.smoothness = word_double_cai(m_words[4]);
    rw.end1       = std::string(m_words[8]);
    rw.lat1       = word_double_cai(m_words[9]);
    rw.lon1       = word_double_cai(m_words[10]);
    rw.disp1_m    = word_double_cai(m_words[11]);
    rw.end2       = std::string(m_words[17]);
    rw.lat2       = word_double_cai(m_words[18]);
    rw.lon2       = word_double_cai(m_words[19]);
    rw.disp2_m    = word_double_cai(m_words[20]);
    add_runway_cai(rw);
  }

  void water_runway_cai()
  {
    // 101 width buoys end1 lat1 lon1 end2 lat2 lon2
    if (m_words.size() < 9)
    {
      ++m_stats.bad_lines;
      return;
    }
    apt_runway rw;
    rw.code    = 101;
    rw.width_m = word_double_cai(m_words[1]);
    rw.surface = k_surface_water;
    rw.end1    = std::string(m_words[3]);
    rw.lat1    = word_double_cai(m_words[4]);
    rw.lon1    = word_double_cai(m_words[5]);
    rw.end2    = std::string(m_words[6]);
    rw.lat2    = word_double_cai(m_words[7]);
    rw.lon2    = word_double_cai(m_words[8]);
    add_runway_cai(rw);
  }

  void add_runway_cai(apt_runway& rw)
  {
    if (!valid_lat_lon_cai(rw.lat1, rw.lon1) || !valid_lat_lon_cai(rw.lat2, rw.lon2))
    {
      ++m_stats.bad_lines;
      return;
    }
    rw.length_m  = sql_distance_cai(rw.lat1, rw.lon1, rw.lat2, rw.lon2, k_earth_radius_m);
    rw.landing_m = rw.length_m - rw.disp1_m - rw.disp2_m;
    if (rw.landing_m < 0.0)
      rw.landing_m = 0.0;
    m_air.runways.push_back(std::move(rw));
  }

  void helipad_cai()
  {
    // 102 name lat lon heading length width surface ...
    if (m_words.size() < 7)
    {
      ++m_stats.bad_lines;
      return;
    }
    apt_helipad h;
    h.name        = std::string(m_words[1]);
    h.lat         = word_double_cai(m_words[2]);
    h.lon         = word_double_cai(m_words[3]);
    h.heading_deg = word_double_cai(m_words[4]);
    h.length_m    = word_double_cai(m_words[5]);
    h.width_m     = word_double_cai(m_words[6]);
    h.surface     = m_words.size() > 7 ? word_int_cai(m_words[7]) : 0;
    if (!valid_lat_lon_cai(h.lat, h.lon))
    {
      ++m_stats.bad_lines;
      return;
    }
    m_air.helipads.push_back(std::move(h));
  }

  void ramp_cai(std::string_view line)
  {
    // 1300 lat lon heading type planes name...
    if (m_words.size() < 6)
    {
      ++m_stats.bad_lines;
      m_last_code = 0;   // a following 1301 has no ramp to go with
      return;
    }
    apt_ramp r;
    r.lat           = word_double_cai(m_words[1]);
    r.lon           = word_double_cai(m_words[2]);
    r.heading_deg   = word_double_cai(m_words[3]);
    r.location_type = std::string(m_words[4]);
    r.for_planes    = std::string(m_words[5]);
    r.name          = rest_cai(line, m_words, 6);
    if (!valid_lat_lon_cai(r.lat, r.lon))
    {
      ++m_stats.bad_lines;
      m_last_code = 0;
      return;
    }
    m_air.ramps.push_back(std::move(r));
  }

  void ramp_meta_cai(std::string_view line)
  {
    // 1301 width_code operation_type airlines...
    apt_ramp& r = m_air.ramps.back();
    if (m_words.size() > 1)
      r.width_code = std::string(m_words[1]);
    if (m_words.size() > 2 && m_words[2] != "none")
      r.operation_type = std::string(m_words[2]);
    r.airlines = rest_cai(line, m_words, 3);
  }

  void old_ramp_cai(std::string_view line)
  {
    // 15 lat lon heading name...
    if (m_words.size() < 4)
    {
      ++m_stats.bad_lines;
      return;
    }
    apt_ramp r;
    r.lat         = word_double_cai(m_words[1]);
    r.lon         = word_double_cai(m_words[2]);
    r.heading_deg = word_double_cai(m_words[3]);
    r.name        = rest_cai(line, m_words, 4);
    if (!valid_lat_lon_cai(r.lat, r.lon))
    {
      ++m_stats.bad_lines;
      return;
    }
    m_air.ramps.push_back(std::move(r));
  }

  void freq_cai(int code, std::string_view line)
  {
    if (m_words.size() < 2)
    {
      ++m_stats.bad_lines;
      return;
    }
    apt_freq f;
    f.code     = code;
    f.freq_khz = word_int_cai(m_words[1]);
    f.name     = rest_cai(line, m_words, 2);
    m_air.freqs.push_back(std::move(f));
  }

  void boundary_node_cai()
  {
    if (m_words.size() < 3)
      return;
    if (!m_boundary.empty())
      m_boundary += '|';
    m_boundary.append(m_words[1]).append(",").append(m_words[2]);
  }

  const apt_sink&               m_sink;
  apt_read_stats&               m_stats;
  std::vector<std::string_view> m_words;
  apt_airport                   m_air;
  std::string                   m_boundary;
  int                           m_last_code{ 0 };
  bool                          m_in_airport{ false };
  bool                          m_in_boundary{ false };
  bool                          m_boundary_done{ false };
};

} // namespace

std::string_view apt_airport::meta_value_cai(std::string_view key) const
{
  for (const auto& [k, v] : meta)
  {
    if (k == key)
      return v;
  }
  return {};
}

void finish_airport_cai(apt_airport& a)
{
  a.has_position = false;
  const auto lat_s = a.meta_value_cai("datum_lat");
  const auto lon_s = a.meta_value_cai("datum_lon");
  if (!lat_s.empty() && !lon_s.empty())
  {
    const double lat = word_double_cai(lat_s, 999.0);
    const double lon = word_double_cai(lon_s, 999.0);
    if (valid_lat_lon_cai(lat, lon))
    {
      a.lat          = lat;
      a.lon          = lon;
      a.has_position = true;
      return;
    }
  }
  if (!a.runways.empty())
  {
    const auto& rw = a.runways.front();
    a.lat          = (rw.lat1 + rw.lat2) * 0.5;
    a.lon          = (rw.lon1 + rw.lon2) * 0.5;
    if (std::abs(rw.lon1 - rw.lon2) > 180.0)   // crosses the date line
      a.lon = a.lon > 0.0 ? a.lon - 180.0 : a.lon + 180.0;
    a.has_position = true;
  }
  else if (!a.helipads.empty())
  {
    a.lat          = a.helipads.front().lat;
    a.lon          = a.helipads.front().lon;
    a.has_position = true;
  }
  else if (!a.ramps.empty())
  {
    a.lat          = a.ramps.front().lat;
    a.lon          = a.ramps.front().lon;
    a.has_position = true;
  }
}

bool read_apt_dat_text_cai(std::string_view text, const apt_sink& sink, apt_read_stats& stats, const std::atomic<bool>* stop)
{
  apt_parser parser(sink, stats);
  const bool all = for_each_line_cai(text, [&](std::string_view line) { return parser.line_cai(line); }, stop);
  if (!all)
  {
    stats.stopped = true;
    return false;
  }
  return parser.flush_cai();
}

bool read_apt_dat_file_cai(const std::filesystem::path& file, const apt_sink& sink, apt_read_stats& stats, const std::atomic<bool>* stop, std::size_t block_size)
{
  apt_parser parser(sink, stats);
  const bool all = for_each_file_line_cai(file, block_size, [&](std::string_view line) { return parser.line_cai(line); }, stop);
  if (!all)
  {
    if (stop && stop->load())
      stats.stopped = true;
    return false;
  }
  return parser.flush_cai();
}

} // namespace mx::db
