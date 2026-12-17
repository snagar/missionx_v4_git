// =====================================================================================
// core/db/nav_dat_reader.cpp
// Developer: Snagar.Dev
//
// Role:
//   earth_nav.dat reader (see nav_dat_reader.hpp).
// =====================================================================================

#include "core/db/nav_dat_reader.hpp"

#include <cmath>
#include <system_error>
#include <vector>

#include "core/db/text_lines.hpp"
#include "core/util/number_parse.hpp"

namespace mx::db
{

namespace
{

constexpr int k_nav_min_words = 12;   // code .. type

double word_double_cai(std::string_view w, double fallback = 0.0)
{
  const char* p = w.data();
  double      v = 0.0;
  return mx::util::parse_double_cai(p, w.data() + w.size(), v) ? v : fallback;
}

bool wanted_code_cai(int code)
{
  switch (code)
  {
    case 2: case 3: case 4: case 5: case 12: case 13: case 14: case 15: return true;
    default: return false;
  }
}

class nav_parser
{
public:
  nav_parser(const nav_sink& sink, nav_read_stats& stats) : m_sink(sink), m_stats(stats) {}

  bool line_cai(std::string_view line)
  {
    ++m_stats.lines;
    split_words_cai(line, m_words);
    if (m_words.empty())
      return true;
    const char*  p    = m_words[0].data();
    std::int64_t code = 0;
    if (!mx::util::parse_int_cai(p, m_words[0].data() + m_words[0].size(), code) || p != m_words[0].data() + m_words[0].size())
      return true;   // "I", "A", the version line is read below as an unknown code
    if (code == 99)
      return false;   // end of data (not an error: see read_*)
    if (!wanted_code_cai(static_cast<int>(code)))
      return true;
    if (m_words.size() < static_cast<std::size_t>(k_nav_min_words))
    {
      ++m_stats.bad_lines;
      return true;
    }
    nav_record r;
    r.code     = static_cast<int>(code);
    r.lat      = word_double_cai(m_words[1], 999.0);
    r.lon      = word_double_cai(m_words[2], 999.0);
    r.elev_ft  = static_cast<int>(word_double_cai(m_words[3]));
    r.freq     = static_cast<int>(word_double_cai(m_words[4]));
    r.range_nm = static_cast<int>(word_double_cai(m_words[5]));
    const double value = word_double_cai(m_words[6]);
    switch (r.code)
    {
      case 4:
      case 5: r.bearing_deg = std::fmod(value, 360.0); break;   // XP encodes extra data above 360 (v3)
      case 15:
        r.bearing_deg = std::fmod(value, 1000.0);                    // "300270.12": 3.00 deg, 270.12
        r.glide_deg   = std::floor(value / 1000.0) / 100.0;
        break;
      default: r.bearing_deg = value; break;
    }
    r.ident  = std::string(m_words[7]);
    r.icao   = std::string(m_words[8]);
    r.region = std::string(m_words[9]);
    r.type   = std::string(m_words.back());
    // name / runway: words 10 .. last-1
    const auto* first = m_words[10].data();
    const auto* last  = m_words[m_words.size() - 2].data() + m_words[m_words.size() - 2].size();
    r.name            = std::string(first, static_cast<std::size_t>(last - first));
    if (r.lat < -90.0 || r.lat > 90.0 || r.lon < -180.0 || r.lon > 180.0)
    {
      ++m_stats.bad_lines;
      return true;
    }
    ++m_stats.records;
    if (!m_sink(std::move(r)))
    {
      m_stats.stopped = true;
      return false;
    }
    return true;
  }

private:
  const nav_sink&               m_sink;
  nav_read_stats&               m_stats;
  std::vector<std::string_view> m_words;
};

} // namespace

bool read_nav_dat_text_cai(std::string_view text, const nav_sink& sink, nav_read_stats& stats, const std::atomic<bool>* stop)
{
  nav_parser parser(sink, stats);
  for_each_line_cai(text, [&](std::string_view line) { return parser.line_cai(line); }, stop);
  if (stop && stop->load())
    stats.stopped = true;
  return !stats.stopped;
}

bool read_nav_dat_file_cai(const std::filesystem::path& file, const nav_sink& sink, nav_read_stats& stats, const std::atomic<bool>* stop, std::size_t block_size)
{
  std::error_code ec;
  if (!std::filesystem::is_regular_file(file, ec))
    return false;
  nav_parser parser(sink, stats);
  for_each_file_line_cai(file, block_size, [&](std::string_view line) { return parser.line_cai(line); }, stop);
  if (stop && stop->load())
    stats.stopped = true;
  return !stats.stopped;
}

std::filesystem::path nav_dat_file_cai(const std::filesystem::path& xplane_root)
{
  std::error_code ec;
  const auto      custom = xplane_root / "Custom Data" / "earth_nav.dat";
  if (std::filesystem::is_regular_file(custom, ec))
    return custom;
  return xplane_root / "Resources" / "default data" / "earth_nav.dat";
}

} // namespace mx::db
