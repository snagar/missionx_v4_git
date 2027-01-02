// =====================================================================================
// core/nav/nav_index.cpp
// Developer: Snagar.Dev
//
// Role:
//   The fix / navaid / MSA index (see nav_index.hpp).
// =====================================================================================

#include "core/nav/nav_index.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <system_error>

#include "core/db/apt_dat_reader.hpp"
#include "core/db/text_lines.hpp"
#include "core/util/number_parse.hpp"

namespace mx::nav
{

namespace
{

constexpr double k_pi              = 3.14159265358979323846;
constexpr double k_earth_radius_nm = 3440.065;

double word_double_cai(std::string_view w, double fallback = 0.0)
{
  const char* p = w.data();
  double      v = 0.0;
  return mx::util::parse_double_cai(p, w.data() + w.size(), v) ? v : fallback;
}

int word_int_cai(std::string_view w, int fallback = 0)
{
  const char*  p = w.data();
  std::int64_t v = 0;
  return mx::util::parse_int_cai(p, w.data() + w.size(), v) ? static_cast<int>(v) : fallback;
}

fix_kind kind_of_nav_code_cai(int code)
{
  switch (code)
  {
    case 2: return fix_kind::ndb;
    case 3: return fix_kind::vor;
    case 4:
    case 5: return fix_kind::localizer;
    case 12:
    case 13: return fix_kind::dme;
    default: return fix_kind::unknown;
  }
}

double freq_of_cai(const mx::db::nav_record& r)
{
  if (r.code == 2)
    return static_cast<double>(r.freq);   // NDB: kHz
  if (r.code == 3 || r.code == 4 || r.code == 5 || r.code == 12 || r.code == 13)
    return r.freq / 100.0;                // 11030 -> 110.30 MHz
  return 0.0;
}

} // namespace

std::vector<resolved_fix> nav_index_cai::places_by_ident_cai(const std::string& ident, double near_lat, double near_lon) const
{
  std::vector<resolved_fix> out;
  if (const auto found = m_fixes.find(ident); found != m_fixes.end())
    for (const auto& e : found->second)
    {
      resolved_fix f;
      f.ident  = ident;
      f.region = e.region;
      f.kind   = fix_kind::waypoint;
      f.found  = true;
      f.lat    = e.lat;
      f.lon    = e.lon;
      out.push_back(std::move(f));
    }
  if (const auto found = m_nav_by_ident.find(ident); found != m_nav_by_ident.end())
    for (const std::size_t index : found->second)
    {
      const auto& r    = m_navaids[index];
      const auto  kind = kind_of_nav_code_cai(r.code);
      if (kind != fix_kind::vor && kind != fix_kind::ndb && kind != fix_kind::dme)
        continue;
      // a VOR-DME is listed twice (VOR and DME): keep the VOR
      if (kind == fix_kind::dme && std::any_of(out.begin(), out.end(), [&r](const resolved_fix& f) {
            return f.kind == fix_kind::vor && distance_nm_cai(f.lat, f.lon, r.lat, r.lon) < 1.0;
          }))
        continue;
      resolved_fix f;
      f.ident    = ident;
      f.region   = r.region;
      f.kind     = kind;
      f.found    = true;
      f.lat      = r.lat;
      f.lon      = r.lon;
      f.freq_mhz = freq_of_cai(r);
      f.type     = r.type;
      f.name     = r.name;
      out.push_back(std::move(f));
    }
  std::sort(out.begin(), out.end(), [near_lat, near_lon](const resolved_fix& a, const resolved_fix& b) {
    return distance_nm_cai(near_lat, near_lon, a.lat, a.lon) < distance_nm_cai(near_lat, near_lon, b.lat, b.lon);
  });
  return out;
}

double distance_nm_cai(double lat1, double lon1, double lat2, double lon2)
{
  const double r    = k_pi / 180.0;
  const double dlat = (lat2 - lat1) * r;
  const double dlon = (lon2 - lon1) * r;
  const double a    = std::sin(dlat / 2) * std::sin(dlat / 2) + std::cos(lat1 * r) * std::cos(lat2 * r) * std::sin(dlon / 2) * std::sin(dlon / 2);
  return 2.0 * k_earth_radius_nm * std::asin(std::min(1.0, std::sqrt(a)));
}

const char* fix_kind_text_cai(fix_kind k)
{
  switch (k)
  {
    case fix_kind::waypoint: return "waypoint";
    case fix_kind::vor: return "VOR";
    case fix_kind::ndb: return "NDB";
    case fix_kind::dme: return "DME";
    case fix_kind::localizer: return "localizer";
    case fix_kind::runway: return "runway";
    case fix_kind::airport: return "airport";
    default: return "unknown";
  }
}

void nav_index_cai::add_fix_line_cai(std::string_view line)
{
  thread_local std::vector<std::string_view> words;
  mx::db::split_words_cai(line, words);
  if (words.size() < 5)
    return;
  const double lat = word_double_cai(words[0], 999.0);
  const double lon = word_double_cai(words[1], 999.0);
  if (lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0)
    return;   // the header, "99", or a bad line
  fix_entry e;
  e.lat    = lat;
  e.lon    = lon;
  e.area   = std::string(words[3]);
  e.region = std::string(words[4]);
  m_fixes[std::string(words[2])].push_back(std::move(e));
  ++m_stats.fixes;
}

// " 3   SKA K1 KSKA M 198 071 25 303 043 25 108 056 25 000 000  0"
void nav_index_cai::add_msa_line_cai(std::string_view line)
{
  thread_local std::vector<std::string_view> words;
  mx::db::split_words_cai(line, words);
  if (words.size() < 8)
    return;
  const char* p    = words[0].data();
  std::int64_t code = 0;
  if (!mx::util::parse_int_cai(p, words[0].data() + words[0].size(), code) || p != words[0].data() + words[0].size() || code == 99)
    return;
  msa_record m;
  m.center_type = static_cast<int>(code);
  m.center      = std::string(words[1]);
  m.region      = std::string(words[2]);
  m.airport     = std::string(words[3]);
  m.magnetic    = words[4] != "T";
  for (std::size_t i = 5; i + 2 < words.size(); i += 3)
  {
    msa_sector s;
    s.from_deg  = word_double_cai(words[i]);
    s.alt_ft    = word_int_cai(words[i + 1]) * 100;
    s.radius_nm = word_int_cai(words[i + 2]);
    if (s.alt_ft <= 0)
      break;   // "000 000": the end
    m.sectors.push_back(s);
  }
  if (m.sectors.empty())
    return;
  m_msa[m.airport].push_back(std::move(m));
  ++m_stats.msa;
}

void nav_index_cai::add_navaid_cai(mx::db::nav_record&& r)
{
  m_nav_by_ident[r.ident].push_back(m_navaids.size());
  m_navaids.push_back(std::move(r));
  ++m_stats.navaids;
}

bool nav_index_cai::load_cai(const std::filesystem::path& folder, const std::atomic<bool>* stop)
{
  std::error_code ec;
  const auto      fix_file = folder / "earth_fix.dat";
  if (std::filesystem::is_regular_file(fix_file, ec))
    mx::db::for_each_file_line_cai(fix_file, mx::db::k_apt_read_block, [&](std::string_view line) {
      add_fix_line_cai(line);
      return true;
    }, stop);
  if (stop != nullptr && stop->load())
  {
    m_stats.stopped = true;
    return false;
  }
  mx::db::nav_read_stats ns;
  mx::db::read_nav_dat_file_cai(folder / "earth_nav.dat", [&](mx::db::nav_record&& r) {
    add_navaid_cai(std::move(r));
    return true;
  }, ns, stop);
  const auto msa_file = folder / "earth_msa.dat";
  if (std::filesystem::is_regular_file(msa_file, ec))
    mx::db::for_each_file_line_cai(msa_file, mx::db::k_apt_read_block, [&](std::string_view line) {
      add_msa_line_cai(line);
      return true;
    }, stop);
  // 116 fix1: the grid MORA (X-Plane 11.50 and later)
  const auto mora_file = folder / "earth_mora.dat";
  if (std::filesystem::is_regular_file(mora_file, ec) && !(stop != nullptr && stop->load()))
    mx::db::for_each_file_line_cai(mora_file, mx::db::k_apt_read_block, [&](std::string_view line) {
      add_mora_line_cai(line);
      return true;
    }, stop);
  // build 115: the airways (their ends' places come from the fixes and navaids above)
  if (!(stop != nullptr && stop->load()))
    m_airways.load_file_cai(folder / "earth_awy.dat", [this](const std::string& ident, const std::string& region, int type) { return airway_end_cai(ident, region, type); },
                            stop);
  m_stats.stopped = stop != nullptr && stop->load();
  return !m_stats.stopped;
}

std::optional<std::pair<double, double>> nav_index_cai::airway_end_cai(const std::string& ident, const std::string& region, int type) const
{
  if (type == k_awy_type_fix)
  {
    const auto it = m_fixes.find(ident);
    if (it == m_fixes.end())
      return std::nullopt;
    const fix_entry* pick = nullptr;
    for (const auto& f : it->second)
      if (f.region == region && (pick == nullptr || f.area == "ENRT"))
        pick = &f;
    if (pick == nullptr)
      return std::nullopt;
    return std::make_pair(pick->lat, pick->lon);
  }
  const auto it = m_nav_by_ident.find(ident);
  if (it == m_nav_by_ident.end())
    return std::nullopt;
  constexpr int k_code_ndb = 2;
  constexpr int k_code_vor = 3;
  constexpr int k_code_dme_a = 12;
  constexpr int k_code_dme_b = 13;
  const mx::db::nav_record* pick = nullptr;
  for (const auto at : it->second)
  {
    const auto& r = m_navaids[at];
    if (r.region != region)
      continue;
    const bool fits = type == k_awy_type_ndb ? r.code == k_code_ndb : (r.code == k_code_vor || r.code == k_code_dme_a || r.code == k_code_dme_b);
    if (fits && (pick == nullptr || r.code == k_code_vor))
      pick = &r;
  }
  if (pick == nullptr)
    return std::nullopt;
  return std::make_pair(pick->lat, pick->lon);
}

void nav_index_cai::load_text_cai(std::string_view fix_text, std::string_view nav_text, std::string_view msa_text, std::string_view awy_text,
                                  std::string_view mora_text)
{
  mx::db::for_each_line_cai(fix_text, [&](std::string_view line) {
    add_fix_line_cai(line);
    return true;
  });
  mx::db::nav_read_stats ns;
  mx::db::read_nav_dat_text_cai(nav_text, [&](mx::db::nav_record&& r) {
    add_navaid_cai(std::move(r));
    return true;
  }, ns);
  mx::db::for_each_line_cai(msa_text, [&](std::string_view line) {
    add_msa_line_cai(line);
    return true;
  });
  mx::db::for_each_line_cai(mora_text, [&](std::string_view line) {   // 116 fix1
    add_mora_line_cai(line);
    return true;
  });
  if (!awy_text.empty())   // build 115
    m_airways.load_text_cai(awy_text, [this](const std::string& ident, const std::string& region, int type) { return airway_end_cai(ident, region, type); });
}

std::optional<resolved_fix> nav_index_cai::navaid_cai(const fix_ref& ref, const std::string& airport, double near_lat, double near_lon,
                                                      bool any_kind) const
{
  const auto it = m_nav_by_ident.find(ref.ident);
  if (it == m_nav_by_ident.end())
    return std::nullopt;
  // what the section asks for
  auto lmbda_wanted = [&](const mx::db::nav_record& r) {
    if (any_kind)
      return true;
    if (ref.section == 'D' && ref.subsection == 'B')
      return r.code == 2;
    if (ref.section == 'P' && ref.subsection == 'N')
      return r.code == 2;
    if (ref.section == 'P' && ref.subsection == 'I')
      return (r.code == 4 || r.code == 5) && r.icao == airport;
    if (ref.section == 'D')
      return r.code == 3 || r.code == 12 || r.code == 13;
    return false;
  };
  const mx::db::nav_record* best      = nullptr;
  double                    best_dist = std::numeric_limits<double>::max();
  for (const auto i : it->second)
  {
    const auto& r = m_navaids[i];
    if (!lmbda_wanted(r) || (!ref.region.empty() && r.region != ref.region))
      continue;
    // a VOR-DME is two lines (3 and 12): the VOR wins at the same place
    double d = distance_nm_cai(near_lat, near_lon, r.lat, r.lon);
    if (r.code == 12 || r.code == 13)
      d += 0.01;
    if (d < best_dist)
    {
      best      = &r;
      best_dist = d;
    }
  }
  if (best == nullptr)
    return std::nullopt;
  resolved_fix f;
  f.ident    = ref.ident;
  f.region   = best->region;
  f.kind     = kind_of_nav_code_cai(best->code);
  f.found    = true;
  f.lat      = best->lat;
  f.lon      = best->lon;
  f.freq_mhz = freq_of_cai(*best);
  f.type     = best->type;
  f.name     = best->name;
  return f;
}

resolved_fix nav_index_cai::resolve_cai(const fix_ref& ref, const std::string& airport, double near_lat, double near_lon,
                                        const cifp_airport* cifp) const
{
  resolved_fix out;
  out.ident  = ref.ident;
  out.region = ref.region;
  if (ref.ident.empty())
    return out;

  // step 1: the airport's own points
  if (ref.section == 'P' && ref.subsection == 'G')
  {
    out.kind = fix_kind::runway;
    if (cifp != nullptr)
      if (const auto* rw = cifp->runway_cai(ref.ident))
      {
        out.found = true;
        out.lat   = rw->lat;
        out.lon   = rw->lon;
      }
    return out;
  }
  if (ref.section == 'P' && ref.subsection == 'A')
  {
    out.kind  = fix_kind::airport;
    out.found = true;
    out.lat   = near_lat;
    out.lon   = near_lon;
    return out;
  }

  // step 2: a navaid when the section says so
  const bool is_navaid = ref.section == 'D' || (ref.section == 'P' && (ref.subsection == 'N' || ref.subsection == 'I'));
  if (is_navaid)
    if (auto n = navaid_cai(ref, airport, near_lat, near_lon, false))
      return *n;

  // step 3: a waypoint: terminal (the airport) or en-route, same region; else any area
  if (const auto it = m_fixes.find(ref.ident); it != m_fixes.end())
  {
    const std::string area      = (ref.section == 'P') ? airport : std::string("ENRT");
    const fix_entry*  best      = nullptr;
    int               best_rank = 99;
    double            best_dist = std::numeric_limits<double>::max();
    for (const auto& e : it->second)
    {
      const bool same_region = ref.region.empty() || e.region == ref.region;
      const int  rank        = same_region ? (e.area == area ? 0 : 1) : 2;
      const double d         = distance_nm_cai(near_lat, near_lon, e.lat, e.lon);
      if (rank < best_rank || (rank == best_rank && d < best_dist))
      {
        best      = &e;
        best_rank = rank;
        best_dist = d;
      }
    }
    if (best != nullptr && best_rank < 2)
    {
      out.kind   = fix_kind::waypoint;
      out.found  = true;
      out.lat    = best->lat;
      out.lon    = best->lon;
      out.region = best->region;
      return out;
    }
  }

  // step 4: any navaid with this name (some files put a navaid under a waypoint section)
  if (auto n = navaid_cai(ref, airport, near_lat, near_lon, true))
    return *n;
  return out;   // not found
}

std::vector<msa_record> nav_index_cai::msa_of_cai(const std::string& airport) const
{
  const auto it = m_msa.find(airport);
  return it == m_msa.end() ? std::vector<msa_record>{} : it->second;
}

std::vector<resolved_fix> nav_index_cai::navaids_near_cai(double lat, double lon, double radius_nm, std::size_t max_count) const
{
  std::vector<std::pair<double, std::size_t>> hits;
  for (std::size_t i = 0; i < m_navaids.size(); ++i)
  {
    const auto& r = m_navaids[i];
    if (r.code != 2 && r.code != 3 && r.code != 4 && r.code != 5)
      continue;
    const double d = distance_nm_cai(lat, lon, r.lat, r.lon);
    if (d <= radius_nm)
      hits.emplace_back(d, i);
  }
  std::sort(hits.begin(), hits.end());
  std::vector<resolved_fix> out;
  for (const auto& [d, i] : hits)
  {
    if (out.size() >= max_count)
      break;
    const auto&  r = m_navaids[i];
    resolved_fix f;
    f.ident    = r.ident;
    f.region   = r.region;
    f.kind     = kind_of_nav_code_cai(r.code);
    f.found    = true;
    f.lat      = r.lat;
    f.lon      = r.lon;
    f.freq_mhz = freq_of_cai(r);
    f.type     = r.type;
    f.name     = r.name;
    out.push_back(std::move(f));
  }
  return out;
}

// 116 fix1: "+47 +000 035 035 ..." the south-west corner of the first square, then 30 squares
// eastwards, in hundreds of feet (ARINC 424 5.143); a value that is not a number: not known
namespace
{
constexpr int    k_mora_row_squares = 30;
constexpr int    k_mora_unit_ft     = 100;
constexpr double k_mora_step_nm     = 10.0;
int mora_key_cai(int lat, int lon)
{
  return (lat + 90) * 360 + (lon + 180);
}
bool whole_number_cai(std::string_view text, int& out)
{
  if (text.empty())
    return false;
  bool        negative = text.front() == '-';
  std::size_t at       = (text.front() == '+' || text.front() == '-') ? 1 : 0;
  if (at >= text.size())
    return false;
  int value = 0;
  for (; at < text.size(); ++at)
  {
    if (text[at] < '0' || text[at] > '9')
      return false;
    value = value * 10 + (text[at] - '0');
  }
  out = negative ? -value : value;
  return true;
}
} // namespace

void nav_index_cai::add_mora_line_cai(std::string_view line)
{
  thread_local std::vector<std::string_view> words;
  mx::db::split_words_cai(line, words);
  if (words.size() < 2 + static_cast<std::size_t>(k_mora_row_squares))
    return;   // the header, "99"
  int lat = 0;
  int lon = 0;
  if (!whole_number_cai(words[0], lat) || !whole_number_cai(words[1], lon) || lat < -90 || lat > 89 || lon < -180 || lon > 179)
    return;
  for (int each = 0; each < k_mora_row_squares; ++each)
  {
    int hundreds = 0;
    if (!whole_number_cai(words[static_cast<std::size_t>(2 + each)], hundreds))
      continue;   // "UNK" and the like
    int square_lon = lon + each;
    if (square_lon >= 180)
      square_lon -= 360;
    m_mora[mora_key_cai(lat, square_lon)] = hundreds * k_mora_unit_ft;
  }
}

std::optional<int> nav_index_cai::mora_ft_cai(double lat, double lon) const
{
  const int  south = static_cast<int>(std::floor(lat));
  const int  west  = static_cast<int>(std::floor(lon));
  const auto it    = m_mora.find(mora_key_cai(std::clamp(south, -90, 89), std::clamp(west, -180, 179)));
  if (it == m_mora.end())
    return std::nullopt;
  return it->second;
}

std::optional<int> nav_index_cai::highest_mora_ft_cai(double lat1, double lon1, double lat2, double lon2) const
{
  if (m_mora.empty())
    return std::nullopt;
  const double distance = distance_nm_cai(lat1, lon1, lat2, lon2);
  const int    steps    = std::max(1, static_cast<int>(std::ceil(distance / k_mora_step_nm)));
  std::optional<int> highest;
  for (int each = 0; each <= steps; ++each)
  {
    // a straight line in degrees is close enough at 10 nm steps for a floor (the squares are 60 nm)
    const double part = static_cast<double>(each) / steps;
    double       dlon = lon2 - lon1;
    if (dlon > 180.0)
      dlon -= 360.0;
    if (dlon < -180.0)
      dlon += 360.0;
    double lon = lon1 + dlon * part;
    if (lon >= 180.0)
      lon -= 360.0;
    if (lon < -180.0)
      lon += 360.0;
    if (const auto ft = mora_ft_cai(lat1 + (lat2 - lat1) * part, lon))
      highest = std::max(highest.value_or(0), *ft);
  }
  return highest;
}

} // namespace mx::nav
