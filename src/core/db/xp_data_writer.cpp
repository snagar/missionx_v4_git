// =====================================================================================
// core/db/xp_data_writer.cpp
// Developer: Snagar.Dev
//
// Role:
//   Writes apt.dat / earth_nav.dat into the xp_ tables (see xp_data_writer.hpp).
// =====================================================================================

#include "core/db/xp_data_writer.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>

#include <fmt/format.h>

#include "core/db/xp_schema.hpp"
#include "core/log/log.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::db
{

namespace
{

bool contains_cai(std::string_view text, std::string_view part)
{
  return text.find(part) != std::string_view::npos;
}

std::string lower_cai(std::string_view text)
{
  std::string out(text);
  std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>((c >= 'A' && c <= 'Z') ? c + 32 : c); });
  return out;
}

// "jets|props" -> "|jets|props|" (v3 stored it this way so LIKE '%|props|%' matches whole words).
std::string piped_cai(std::string_view planes)
{
  if (planes.empty())
    return {};
  std::string out;
  if (planes.front() != '|')
    out += '|';
  out.append(planes);
  if (planes.back() != '|')
    out += '|';
  return out;
}

std::string utc_now_cai()
{
  const std::time_t t = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
  std::tm           tm{};
#ifdef _WIN32
  gmtime_s(&tm, &t);
#else
  gmtime_r(&t, &tm);
#endif
  return fmt::format("{:04}-{:02}-{:02}T{:02}:{:02}:{:02}Z", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
}

} // namespace

bool is_hard_surface_cai(int surface)
{
  return surface == 1 || surface == 2 || (surface >= 20 && surface <= 38) || (surface >= 50 && surface <= 57);
}

airport_summary summarize_airport_cai(const apt_airport& a)
{
  airport_summary s;
  s.rw_count = static_cast<int>(a.runways.size());
  for (const auto& rw : a.runways)
  {
    const int len = static_cast<int>(std::lround(rw.landing_m));
    s.rw_max_m    = std::max(s.rw_max_m, len);
    s.rw_min_m    = s.rw_min_m == 0 ? len : std::min(s.rw_min_m, len);
    s.rw_max_width_m = std::max(s.rw_max_width_m, rw.width_m);
    const bool water = rw.code == 101 || rw.surface == 13;
    if (!water)
      s.rw_land_max_m = std::max(s.rw_land_max_m, len);
    if (water)
      ++s.rw_water;
    else if (is_hard_surface_cai(rw.surface))
    {
      ++s.rw_hard;
      s.rw_hard_max_m = std::max(s.rw_hard_max_m, len);
    }
    else if (rw.surface == 4 || rw.surface == 5)
      ++s.rw_dirt_gravel;
    else if (rw.surface == 3)
      ++s.rw_grass;
    else
      ++s.rw_other;
  }
  s.helipads  = static_cast<int>(a.helipads.size());
  s.is_oilrig = a.meta_value_cai("is_oilrig") == "1";

  // Ramp kinds: v3's airports_vu rules, including its name guesses for old scenery.
  s.ramp_count = static_cast<int>(a.ramps.size());
  for (const auto& r : a.ramps)
  {
    const std::string planes = piped_cai(r.for_planes);
    const std::string name   = lower_cai(r.name);
    const std::string op     = lower_cai(r.operation_type);
    const bool        heli   = contains_cai(planes, "helos") || contains_cai(name, "heli");
    if (heli)
      ++s.ramp_helos;
    if ((planes != "|helos|" || planes.empty()) && !contains_cai(name, "heli") && !contains_cai(name, "hold"))
      ++s.ramp_planes;
    if (contains_cai(planes, "|props|"))
      ++s.ramp_props;
    if (contains_cai(planes, "turboprops"))
      ++s.ramp_turboprops;
    if (contains_cai(planes, "jets") || contains_cai(planes, "heavy"))
      ++s.ramp_jet_heavy;
    if (contains_cai(planes, "fighter"))
      ++s.ramp_fighters;
    if (contains_cai(name, "term") || contains_cai(op, "airl"))
      ++s.ramp_terminal;
    if (contains_cai(name, "carg") || contains_cai(op, "carg"))
      ++s.ramp_cargo;
    if (contains_cai(name, "fighter") || contains_cai(op, "military"))
      ++s.ramp_military;
    if (r.width_code.size() == 1 && r.width_code[0] >= 'A' && r.width_code[0] <= 'F' &&
        (s.ramp_max_width_code.empty() || r.width_code[0] > s.ramp_max_width_code[0]))
      s.ramp_max_width_code = r.width_code;
  }
  s.rank = rank_airport_cai(a.type, s);
  return s;
}

int rank_airport_cai(airport_type type, const airport_summary& s)
{
  if (type == airport_type::heliport || s.rw_count == 0)
    return 0;
  const bool hard = s.rw_hard > 0;
  if (hard && s.rw_max_m >= k_rank_major_rw_m && s.ramp_terminal >= k_rank_major_terminal)
    return 5;
  if (hard && s.rw_max_m >= k_rank_large_rw_m && (s.ramp_terminal >= k_rank_large_terminal || s.ramp_jet_heavy >= k_rank_large_jet_ramps))
    return 4;
  if (hard && s.rw_max_m >= k_rank_medium_rw_m)
    return 3;
  if ((hard && s.rw_max_m >= k_rank_small_rw_m) || s.ramp_count >= k_rank_small_ramps)
    return 2;
  return 1;
}

// ---------------------------------------------------------------- writer

bool xp_data_writer::begin_cai(bool fast_build)
{
  if (!rtree_available_cai())
  {
    LOG_ERROR("database: this SQLite has no R-tree module (SQLITE_ENABLE_RTREE). Notify the developer.");
    return false;
  }
  // Statements from an earlier build hold the old tables: finalize them before the drop.
  m_ins_airport = {};
  m_ins_airport_rtree = {};
  m_ins_runway = {};
  m_ins_helipad = {};
  m_ins_ramp = {};
  m_ins_meta = {};
  m_ins_freq = {};
  m_ins_navaid = {};
  m_ins_navaid_rtree = {};
  m_ins_pack = {};
  m_ins_country = {};
  m_pack_ids.clear();
  m_country_ids.clear();
  m_file_countries.clear();
  if (fast_build)
    m_db.exec_cai("PRAGMA synchronous = OFF; PRAGMA journal_mode = MEMORY; PRAGMA temp_store = MEMORY; PRAGMA cache_size = -65536;");
  m_stats         = {};
  if (m_live)
  {
    m_live->airports   = 0;
    m_live->duplicates = 0;
    m_live->ils        = 0;
    m_live->navaids    = 0;
  }
  m_next_icao_id  = 1;
  m_next_nav_id   = 1;
  m_written.clear();
  m_ready = create_meta_table_cai(m_db) && create_xp_tables_cai(m_db) && prepare_cai();
  return m_ready;
}

bool xp_data_writer::prepare_cai()
{
  m_ins_airport = m_db.prepare_cai(
    "insert into xp_airports (icao_id, icao, ident, name, ap_type, elev_ft, lat, lon, is_custom, pack_id, city, country_id, region_code, iata, boundary,"
    " rw_count, rw_min_m, rw_max_m, rw_max_width_m, rw_hard, rw_dirt_gravel, rw_grass, rw_water, rw_other, helipads, is_oilrig,"
    " ramp_count, ramp_helos, ramp_planes, ramp_props, ramp_turboprops, ramp_jet_heavy, ramp_fighters, ramp_terminal, ramp_cargo, ramp_military,"
    " ramp_max_width_code, rank, rw_land_max_m, rw_hard_max_m)"
    " values (?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12,?13,?14,?15,?16,?17,?18,?19,?20,?21,?22,?23,?24,?25,?26,?27,?28,?29,?30,?31,?32,?33,?34,?35,?36,?37,?38,?39,?40)");
  m_ins_airport_rtree = m_db.prepare_cai("insert into xp_airports_rtree (id, min_lat, max_lat, min_lon, max_lon) values (?1, ?2, ?2, ?3, ?3)");
  m_ins_runway        = m_db.prepare_cai(
    "insert into xp_runways (icao_id, icao, code, width_m, surface, shoulder, smoothness, end1, end1_lat, end1_lon, end1_disp_m,"
    " end2, end2_lat, end2_lon, end2_disp_m, length_m, landing_m) values (?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12,?13,?14,?15,?16,?17)");
  m_ins_helipad = m_db.prepare_cai(
    "insert into xp_helipads (icao_id, icao, name, lat, lon, heading_deg, length_m, width_m, surface) values (?1,?2,?3,?4,?5,?6,?7,?8,?9)");
  m_ins_ramp = m_db.prepare_cai(
    "insert into xp_ramps (icao_id, icao, lat, lon, heading_deg, location_type, for_planes, name, width_code, operation_type, airlines)"
    " values (?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11)");
  m_ins_meta   = m_db.prepare_cai("insert into xp_ap_meta (icao_id, icao, key, value) values (?1,?2,?3,?4)");
  m_ins_freq   = m_db.prepare_cai("insert into xp_ap_freq (icao_id, icao, code, freq_khz, name) values (?1,?2,?3,?4,?5)");
  m_ins_navaid = m_db.prepare_cai(
    "insert into xp_navaids (nav_id, code, type, lat, lon, elev_ft, freq, range_nm, bearing_deg, glide_deg, ident, icao, region, name)"
    " values (?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12,?13,?14)");
  m_ins_navaid_rtree = m_db.prepare_cai("insert into xp_navaids_rtree (id, min_lat, max_lat, min_lon, max_lon) values (?1, ?2, ?2, ?3, ?3)");
  m_ins_country      = m_db.prepare_cai("insert into xp_countries (country_id, name) values (?1, ?2)");
  m_ins_pack         = m_db.prepare_cai("insert into xp_packs (pack_id, name, is_custom, priority) values (?1, ?2, ?3, ?1)");

  return m_ins_airport.valid_cai() && m_ins_airport_rtree.valid_cai() && m_ins_runway.valid_cai() && m_ins_helipad.valid_cai() &&
         m_ins_ramp.valid_cai() && m_ins_meta.valid_cai() && m_ins_freq.valid_cai() && m_ins_navaid.valid_cai() && m_ins_navaid_rtree.valid_cai() &&
         m_ins_pack.valid_cai() && m_ins_country.valid_cai();
}

// One xp_packs row per pack, in the order the files are added (= priority).
std::int64_t xp_data_writer::pack_id_cai(const apt_source& src)
{
  const auto it = m_pack_ids.find(src.pack);
  if (it != m_pack_ids.end())
    return it->second;
  const auto id = static_cast<std::int64_t>(m_pack_ids.size()) + 1;
  m_ins_pack.bind_int_cai(1, id).bind_text_cai(2, src.pack).bind_int_cai(3, src.is_custom ? 1 : 0);
  m_ins_pack.exec_cai();
  m_pack_ids.emplace(src.pack, id);
  return id;
}

// One xp_countries row per country name (build 36).
std::optional<std::int64_t> xp_data_writer::country_id_cai(std::string_view name)
{
  if (name.empty())
    return std::nullopt;
  const std::string key(name);
  const auto        it = m_country_ids.find(key);
  if (it != m_country_ids.end())
    return it->second;
  std::int64_t id = 1;
  for (const auto& [n, v] : m_country_ids)
    id = std::max(id, v + 1);
  m_ins_country.bind_int_cai(1, id).bind_text_cai(2, key);
  if (!m_ins_country.exec_cai())
    return std::nullopt;
  m_country_ids.emplace(key, id);
  m_file_countries.push_back(key);
  return id;
}

bool xp_data_writer::is_duplicate_cai(const std::string& icao, double lat, double lon) const
{
  const auto it = m_written.find(icao);
  if (it == m_written.end())
    return false;
  for (const auto& [wlat, wlon] : it->second)
  {
    const bool same_degree = std::trunc(wlat) == std::trunc(lat) && std::trunc(wlon) == std::trunc(lon);
    if (same_degree || sql_distance_cai(wlat, wlon, lat, lon, k_sql_radius_nm) < k_duplicate_airport_nm)
      return true;
  }
  return false;
}

bool xp_data_writer::write_airport_cai(apt_airport&& a, const apt_source& src)
{
  ++m_stats.airports_read;
  if (!a.has_position)
  {
    ++m_stats.no_position;
    LOG_TRACE(database, "database: {} ({}) has no position, skipped", a.ident, src.pack);
    return true;
  }
  const auto  icao_code = a.meta_value_cai("icao_code");
  std::string icao      = icao_code.empty() ? a.ident : std::string(icao_code);
  if (is_duplicate_cai(icao, a.lat, a.lon))
  {
    ++m_stats.duplicates;
    if (m_live)
      ++m_live->duplicates;
    LOG_TRACE(database, "database: {} in \"{}\" is a duplicate of a higher pack, skipped", icao, src.pack);
    return true;
  }

  const auto            write_start = std::chrono::steady_clock::now();
  const airport_summary s           = summarize_airport_cai(a);
  const std::int64_t    id          = m_next_icao_id;

  auto& st = m_ins_airport;
  st.bind_int_cai(1, id).bind_text_cai(2, icao).bind_text_cai(3, a.ident).bind_text_or_null_cai(4, a.name);
  st.bind_int_cai(5, static_cast<int>(a.type)).bind_int_cai(6, a.elev_ft).bind_double_cai(7, a.lat).bind_double_cai(8, a.lon);
  st.bind_int_cai(9, src.is_custom ? 1 : 0).bind_int_cai(10, pack_id_cai(src));
  st.bind_text_or_null_cai(11, a.meta_value_cai("city"));
  if (const auto cid = country_id_cai(a.meta_value_cai("country")))
    st.bind_int_cai(12, *cid);
  else
    st.bind_null_cai(12);
  st.bind_text_or_null_cai(13, a.meta_value_cai("region_code")).bind_text_or_null_cai(14, a.meta_value_cai("iata_code"));
  st.bind_text_or_null_cai(15, a.boundary);
  st.bind_int_cai(16, s.rw_count);
  if (s.rw_count > 0)
    st.bind_int_cai(17, s.rw_min_m).bind_int_cai(18, s.rw_max_m).bind_double_cai(19, s.rw_max_width_m);
  else
    st.bind_null_cai(17).bind_null_cai(18).bind_null_cai(19);
  st.bind_int_cai(20, s.rw_hard).bind_int_cai(21, s.rw_dirt_gravel).bind_int_cai(22, s.rw_grass).bind_int_cai(23, s.rw_water).bind_int_cai(24, s.rw_other);
  st.bind_int_cai(25, s.helipads).bind_int_cai(26, s.is_oilrig ? 1 : 0);
  st.bind_int_cai(27, s.ramp_count).bind_int_cai(28, s.ramp_helos).bind_int_cai(29, s.ramp_planes).bind_int_cai(30, s.ramp_props);
  st.bind_int_cai(31, s.ramp_turboprops).bind_int_cai(32, s.ramp_jet_heavy).bind_int_cai(33, s.ramp_fighters).bind_int_cai(34, s.ramp_terminal);
  st.bind_int_cai(35, s.ramp_cargo).bind_int_cai(36, s.ramp_military).bind_text_or_null_cai(37, s.ramp_max_width_code).bind_int_cai(38, s.rank);
  st.bind_int_cai(39, s.rw_land_max_m).bind_int_cai(40, s.rw_hard_max_m);
  if (!st.exec_cai())
    return false;
  m_ins_airport_rtree.bind_int_cai(1, id).bind_double_cai(2, a.lat).bind_double_cai(3, a.lon);
  if (!m_ins_airport_rtree.exec_cai())
    return false;

  for (const auto& rw : a.runways)
  {
    auto& r = m_ins_runway;
    r.bind_int_cai(1, id).bind_text_cai(2, icao).bind_int_cai(3, rw.code).bind_double_cai(4, rw.width_m).bind_int_cai(5, rw.surface);
    r.bind_int_cai(6, rw.shoulder).bind_double_cai(7, rw.smoothness);
    r.bind_text_or_null_cai(8, rw.end1).bind_double_cai(9, rw.lat1).bind_double_cai(10, rw.lon1).bind_double_cai(11, rw.disp1_m);
    r.bind_text_or_null_cai(12, rw.end2).bind_double_cai(13, rw.lat2).bind_double_cai(14, rw.lon2).bind_double_cai(15, rw.disp2_m);
    r.bind_int_cai(16, std::lround(rw.length_m)).bind_int_cai(17, std::lround(rw.landing_m));
    if (!r.exec_cai())
      return false;
  }
  for (const auto& h : a.helipads)
  {
    auto& r = m_ins_helipad;
    r.bind_int_cai(1, id).bind_text_cai(2, icao).bind_text_or_null_cai(3, h.name).bind_double_cai(4, h.lat).bind_double_cai(5, h.lon);
    r.bind_double_cai(6, h.heading_deg).bind_double_cai(7, h.length_m).bind_double_cai(8, h.width_m).bind_int_cai(9, h.surface);
    if (!r.exec_cai())
      return false;
  }
  for (const auto& rp : a.ramps)
  {
    auto& r = m_ins_ramp;
    r.bind_int_cai(1, id).bind_text_cai(2, icao).bind_double_cai(3, rp.lat).bind_double_cai(4, rp.lon).bind_double_cai(5, rp.heading_deg);
    r.bind_text_or_null_cai(6, rp.location_type).bind_text_or_null_cai(7, piped_cai(rp.for_planes)).bind_text_or_null_cai(8, rp.name);
    r.bind_text_or_null_cai(9, rp.width_code).bind_text_or_null_cai(10, rp.operation_type).bind_text_or_null_cai(11, rp.airlines);
    if (!r.exec_cai())
      return false;
  }
  for (const auto& [key, value] : a.meta)
  {
    m_ins_meta.bind_int_cai(1, id).bind_text_cai(2, icao).bind_text_cai(3, key).bind_text_or_null_cai(4, value);
    if (!m_ins_meta.exec_cai())
      return false;
  }
  for (const auto& f : a.freqs)
  {
    m_ins_freq.bind_int_cai(1, id).bind_text_cai(2, icao).bind_int_cai(3, f.code).bind_int_cai(4, f.freq_khz).bind_text_or_null_cai(5, f.name);
    if (!m_ins_freq.exec_cai())
      return false;
  }

  m_written[icao].emplace_back(a.lat, a.lon);
  m_file_icaos.push_back(icao);
  ++m_next_icao_id;
  ++m_stats.airports_written;
  if (m_live)
    ++m_live->airports;
  m_stats.write_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - write_start).count();
  return true;
}

bool xp_data_writer::add_apt_dat_file_cai(const apt_source& src, const std::atomic<bool>* stop)
{
  if (!m_ready)
    return false;
  const auto           start       = std::chrono::steady_clock::now();
  const double         write_start = m_stats.write_ms;
  const xp_build_stats before      = m_stats;
  m_file_icaos.clear();
  m_file_countries.clear();
  pack_id_cai(src);   // the pack's row is written outside the file's transaction (a failed file keeps it)
  transaction    tx(m_db);
  apt_read_stats rs;
  bool           write_ok = true;
  const bool     read_ok  = read_apt_dat_file_cai(
    src.file, [&](apt_airport&& a) { return write_ok = write_airport_cai(std::move(a), src); }, rs, stop);
  m_stats.lines += rs.lines;
  m_stats.bad_lines += rs.bad_lines;
  if (!read_ok || !write_ok)
  {
    undo_file_cai(before);
    if (!rs.stopped)
    {
      ++m_stats.failed_files;
      LOG_WARN("database: \"{}\" not added ({})", mx::util::to_utf8_cai(src.file), !write_ok ? m_db.last_error_cai() : "read error");
    }
    return false;   // the transaction rolls back
  }
  if (!tx.commit_cai())
  {
    undo_file_cai(before);
    ++m_stats.failed_files;
    return false;
  }
  ++m_stats.files;
  const double ms       = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
  const double write_ms = m_stats.write_ms - write_start;
  m_stats.read_ms += ms - write_ms;
  LOG_TRACE(database, "database: {} airports from \"{}\": {:.0f} ms (read {:.0f}, write {:.0f}), {} lines", rs.airports, src.pack, ms, ms - write_ms,
            write_ms, rs.lines);
  return true;
}

void xp_data_writer::undo_file_cai(const xp_build_stats& before)
{
  for (const auto& icao : m_file_icaos)
  {
    auto it = m_written.find(icao);
    if (it != m_written.end() && !it->second.empty())
      it->second.pop_back();
  }
  m_file_icaos.clear();
  for (const auto& c : m_file_countries)   // their rows went with the file's transaction
    m_country_ids.erase(c);
  m_file_countries.clear();
  if (m_live)
  {
    m_live->airports -= m_stats.airports_written - before.airports_written;
    m_live->duplicates -= m_stats.duplicates - before.duplicates;
  }
  const auto lines = m_stats.lines;
  const auto bad   = m_stats.bad_lines;
  const auto failed = m_stats.failed_files;
  m_stats           = before;
  m_stats.lines     = lines;
  m_stats.bad_lines = bad;
  m_stats.failed_files = failed;
}

bool xp_data_writer::add_apt_dat_text_cai(std::string_view text, const apt_source& src)
{
  if (!m_ready)
    return false;
  pack_id_cai(src);
  transaction    tx(m_db);
  apt_read_stats rs;
  bool           write_ok = true;
  const bool     read_ok  = read_apt_dat_text_cai(text, [&](apt_airport&& a) { return write_ok = write_airport_cai(std::move(a), src); }, rs);
  m_stats.lines += rs.lines;
  m_stats.bad_lines += rs.bad_lines;
  if (!read_ok || !write_ok || !tx.commit_cai())
    return false;
  ++m_stats.files;
  return true;
}

bool xp_data_writer::write_navaid_cai(nav_record&& n)
{
  const std::int64_t id = m_next_nav_id++;
  auto&              st = m_ins_navaid;
  st.bind_int_cai(1, id).bind_int_cai(2, n.code).bind_text_or_null_cai(3, n.type).bind_double_cai(4, n.lat).bind_double_cai(5, n.lon);
  st.bind_int_cai(6, n.elev_ft).bind_int_cai(7, n.freq).bind_int_cai(8, n.range_nm).bind_double_cai(9, n.bearing_deg);
  if (n.code == 15)
    st.bind_double_cai(10, n.glide_deg);
  else
    st.bind_null_cai(10);
  st.bind_text_or_null_cai(11, n.ident).bind_text_or_null_cai(12, n.icao).bind_text_or_null_cai(13, n.region).bind_text_or_null_cai(14, n.name);
  if (!st.exec_cai())
    return false;
  m_ins_navaid_rtree.bind_int_cai(1, id).bind_double_cai(2, n.lat).bind_double_cai(3, n.lon);
  if (!m_ins_navaid_rtree.exec_cai())
    return false;
  ++m_stats.navaids;
  const bool ils = n.code == 4 || n.code == 5;
  if (ils)
    ++m_stats.ils;
  if (m_live)
  {
    ++m_live->navaids;
    if (ils)
      ++m_live->ils;
  }
  return true;
}

bool xp_data_writer::add_nav_dat_file_cai(const std::filesystem::path& file, const std::atomic<bool>* stop)
{
  if (!m_ready)
    return false;
  const auto     start = std::chrono::steady_clock::now();
  transaction    tx(m_db);
  nav_read_stats rs;
  bool           write_ok = true;
  const bool     read_ok  = read_nav_dat_file_cai(file, [&](nav_record&& n) { return write_ok = write_navaid_cai(std::move(n)); }, rs, stop);
  if (!read_ok || !write_ok)
  {
    LOG_WARN("database: \"{}\" not added ({})", mx::util::to_utf8_cai(file), !write_ok ? m_db.last_error_cai() : "read error or stopped");
    return false;
  }
  if (!tx.commit_cai())
    return false;
  const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
  m_stats.nav_ms += ms;
  LOG_TRACE(database, "database: {} navaids ({} ILS/LOC) from \"{}\" in {:.0f} ms", rs.records, m_stats.ils, mx::util::to_utf8_cai(file), ms);
  return true;
}

bool xp_data_writer::add_nav_dat_text_cai(std::string_view text)
{
  if (!m_ready)
    return false;
  transaction    tx(m_db);
  nav_read_stats rs;
  bool           write_ok = true;
  const bool     read_ok  = read_nav_dat_text_cai(text, [&](nav_record&& n) { return write_ok = write_navaid_cai(std::move(n)); }, rs);
  return read_ok && write_ok && tx.commit_cai();
}

bool xp_data_writer::finish_cai()
{
  if (!m_ready)
    return false;
  const auto start = std::chrono::steady_clock::now();
  bool       ok    = create_xp_indexes_cai(m_db);
  ok = ok && set_meta_cai(m_db, "xp_schema", std::to_string(k_xp_schema_version));
  ok = ok && set_meta_cai(m_db, "xp_built_utc", utc_now_cai());
  ok = ok && set_meta_cai(m_db, "xp_airports", std::to_string(m_stats.airports_written));
  ok = ok && set_meta_cai(m_db, "xp_navaids", std::to_string(m_stats.navaids));
  ok = ok && set_meta_cai(m_db, "xp_ils", std::to_string(m_stats.ils));
  m_stats.index_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
  LOG_INFO("database: {} airports ({} duplicates, {} without position skipped), {} navaids ({} ILS/LOC), {} files ({} failed); "
           "apt.dat read {:.0f} ms, write {:.0f} ms, earth_nav.dat {:.0f} ms, indexes {:.0f} ms",
           m_stats.airports_written, m_stats.duplicates, m_stats.no_position, m_stats.navaids, m_stats.ils, m_stats.files, m_stats.failed_files,
           m_stats.read_ms, m_stats.write_ms, m_stats.nav_ms, m_stats.index_ms);
  return ok;
}

} // namespace mx::db
