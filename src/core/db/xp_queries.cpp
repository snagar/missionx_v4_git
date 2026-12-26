// =====================================================================================
// core/db/xp_queries.cpp
// Developer: Snagar.Dev
//
// Role:
//   Questions to the xp_ tables (see xp_queries.hpp). Distance queries first take the
//   airports in a box around the point from the R-tree, then keep those whose exact
//   distance (mx_calc_distance) is in range. A box crossing the date line is two boxes.
// =====================================================================================

#include "core/db/xp_queries.hpp"

#include <algorithm>
#include <cmath>

#include <fmt/format.h>

#include "core/log/log.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::db
{

namespace
{
// build 42 fix1: apt.dat ramp headings can be negative or above 360
double heading_360_cai(double h)
{
  h = std::fmod(h, 360.0);
  return h < 0.0 ? h + 360.0 : h;
}
} // namespace


namespace
{

constexpr double k_nm_per_deg_lat = 60.0;

const char* const k_airport_columns =
  "a.icao_id, a.icao, a.name, a.ap_type, a.lat, a.lon, a.elev_ft, ifnull(a.rw_max_m, 0), a.helipads, a.is_oilrig, a.is_custom, a.rank"
  // build 38 (M1b): ILS / LOC at the airport, the country, the longest hard runway
  ", exists (select 1 from xp_navaids n where n.icao = a.icao and n.code in (4, 5))"
  ", ifnull((select c.name from xp_countries c where c.country_id = a.country_id), '')"
  ", a.rw_hard_max_m"
  // build 94: jet / heavy and terminal ramps (the airport's size class)
  ", ifnull(a.ramp_jet_heavy, 0) + ifnull(a.ramp_terminal, 0)";
// the first column after k_airport_columns
constexpr int k_after_airport_columns = 16;

airport_row read_airport_cai(const statement& st)
{
  airport_row r;
  r.id        = st.column_int_cai(0);
  r.icao      = st.column_text_cai(1);
  r.name      = st.column_text_cai(2);
  r.ap_type   = static_cast<int>(st.column_int_cai(3));
  r.lat       = st.column_double_cai(4);
  r.lon       = st.column_double_cai(5);
  r.elev_ft   = static_cast<int>(st.column_int_cai(6));
  r.rw_max_m  = static_cast<int>(st.column_int_cai(7));
  r.helipads  = static_cast<int>(st.column_int_cai(8));
  r.is_oilrig = st.column_int_cai(9) != 0;
  r.is_custom = st.column_int_cai(10) != 0;
  r.rank      = static_cast<int>(st.column_int_cai(11));
  r.has_ils   = st.column_int_cai(12) != 0;
  r.country   = st.column_text_cai(13);
  r.rw_hard_max_m = static_cast<int>(st.column_int_cai(14));
  r.airliner_ramps = static_cast<int>(st.column_int_cai(15));   // build 94
  return r;
}

std::string filter_sql_cai(const airport_filter& f)
{
  std::string w;
  if (f.category)
    w += " and (" + category_condition_sql_cai(*f.category) + ")";
  if (f.min_rank > 0)
    w += fmt::format(" and a.rank >= {}", f.min_rank);
  if (f.custom_only)
    w += " and a.is_custom = 1";
  if (!f.exclude_icao.empty())
    w += " and a.icao <> ?9";
  return w;
}

} // namespace

std::optional<plane_category> plane_category_from_text_cai(std::string_view t)
{
  if (t == "helos" || t == "helicopter")
    return plane_category::helos;
  if (t == "props")
    return plane_category::props;
  if (t == "prop_floats" || t == "ga_floats")
    return plane_category::prop_floats;
  if (t == "turboprops")
    return plane_category::turboprops;
  if (t == "jets")
    return plane_category::jets;
  if (t == "airliner")
    return plane_category::airliner;
  if (t == "heavy_airliner" || t == "heavy")
    return plane_category::heavy_airliner;
  return std::nullopt;
}

const char* plane_category_text_cai(plane_category c)
{
  switch (c)
  {
    case plane_category::helos:          return "helos";
    case plane_category::props:          return "props";
    case plane_category::prop_floats:    return "prop_floats";
    case plane_category::turboprops:     return "turboprops";
    case plane_category::jets:           return "jets";
    case plane_category::airliner:       return "airliner";
    case plane_category::heavy_airliner: return "heavy_airliner";
  }
  return "";
}

std::string category_condition_sql_cai(plane_category c)
{
  switch (c)
  {
    case plane_category::helos:       return "1 = 1";
    case plane_category::props:       return fmt::format("a.rw_land_max_m >= {}", k_need_props_rw_m);
    case plane_category::prop_floats: return "a.rw_water > 0";
    case plane_category::turboprops:  return fmt::format("a.rw_land_max_m >= {}", k_need_turboprops_rw_m);
    case plane_category::jets:        return fmt::format("a.rw_hard_max_m >= {}", k_need_jets_rw_m);
    case plane_category::airliner:
      return fmt::format("a.rw_hard_max_m >= {} and (a.ramp_jet_heavy > 0 or a.ramp_terminal > 0)", k_need_airliner_rw_m);
    case plane_category::heavy_airliner:
      return fmt::format("a.rw_hard_max_m >= {} and a.rw_max_width_m >= {} and "
                         "(a.ramp_max_width_code in ('E', 'F') or (a.ramp_max_width_code is null and a.ramp_jet_heavy > 0))",
                         k_need_heavy_rw_m, k_need_heavy_width_m);
  }
  return "1 = 1";
}

bool xp_queries_cai::open_reader_cai(const std::filesystem::path& db_file)
{
  m_db = nullptr;
  if (!m_own.open_cai(db_file, open_mode::read_only))
    return false;
  if (!m_own.table_exists_cai("xp_airports"))
  {
    LOG_WARN("database: {} has no airport tables yet", mx::util::to_utf8_cai(db_file));
    m_own.close_cai();
    return false;
  }
  m_db = &m_own;
  return true;
}

std::vector<airport_row> xp_queries_cai::box_query_cai(double min_lat, double max_lat, double min_lon, double max_lon, const std::string& where,
                                                       const std::string& order, int limit, double lat, double lon, bool with_distance)
{
  // Bound here: ?1..?4 the box, ?5 ?6 the point. The caller's "where" may use ?7 ?8
  // (min/max nm) and ?9 (excluded ICAO): set through m_bind_*.
  std::vector<airport_row> out;
  if (!ready_cai())
    return out;
  const std::string sql = fmt::format("select {}, {} as nm from xp_airports_rtree r join xp_airports a on a.icao_id = r.id"
                                      " where r.min_lat <= ?2 and r.max_lat >= ?1 and r.min_lon <= ?4 and r.max_lon >= ?3 {} {} limit {}",
                                      k_airport_columns, with_distance ? "mx_calc_distance(?5, ?6, a.lat, a.lon, 3440.065)" : "0.0", where, order,
                                      limit);
  statement st = m_db->prepare_cai(sql);
  if (!st.valid_cai())
    return out;
  st.bind_double_cai(1, min_lat).bind_double_cai(2, max_lat).bind_double_cai(3, min_lon).bind_double_cai(4, max_lon);
  st.bind_double_cai(5, lat).bind_double_cai(6, lon).bind_double_cai(7, m_bind_min_nm).bind_double_cai(8, m_bind_max_nm);
  st.bind_text_cai(9, m_bind_exclude);
  while (st.step_cai() == step_result::row)
  {
    airport_row r = read_airport_cai(st);
    r.distance_nm = st.column_double_cai(k_after_airport_columns);
    if (with_distance)
      r.bearing_deg = sql_bearing_cai(lat, lon, r.lat, r.lon);
    out.push_back(std::move(r));
  }
  return out;
}

std::vector<airport_row> xp_queries_cai::airports_near_cai(double lat, double lon, double min_nm, double max_nm, const airport_filter& filter, int limit)
{
  std::vector<airport_row> out;
  if (max_nm <= 0.0 || min_nm > max_nm)
    return out;
  m_bind_min_nm  = min_nm;
  m_bind_max_nm  = max_nm;
  m_bind_exclude = filter.exclude_icao;
  const std::string where = filter_sql_cai(filter) + " and nm >= ?7 and nm <= ?8";

  // The box: max_nm in degrees of latitude, and of longitude at the box edge nearest a pole.
  const double dlat    = max_nm / k_nm_per_deg_lat;
  const double min_lat = std::max(-90.0, lat - dlat);
  const double max_lat = std::min(90.0, lat + dlat);
  const double edge    = std::max(std::abs(min_lat), std::abs(max_lat));
  const double cos_e   = std::cos(edge * 3.14159265358979323846 / 180.0);
  const double dlon    = cos_e < 0.01 || dlat / cos_e >= 180.0 ? 180.0 : dlat / cos_e;
  const double lo      = lon - dlon;
  const double hi      = lon + dlon;

  if (dlon >= 180.0)
    out = box_query_cai(min_lat, max_lat, -180.0, 180.0, where, "order by nm", limit, lat, lon, true);
  else if (lo < -180.0)   // crosses the date line: two boxes
  {
    out      = box_query_cai(min_lat, max_lat, -180.0, hi, where, "order by nm", limit, lat, lon, true);
    auto two = box_query_cai(min_lat, max_lat, lo + 360.0, 180.0, where, "order by nm", limit, lat, lon, true);
    out.insert(out.end(), two.begin(), two.end());
  }
  else if (hi > 180.0)
  {
    out      = box_query_cai(min_lat, max_lat, lo, 180.0, where, "order by nm", limit, lat, lon, true);
    auto two = box_query_cai(min_lat, max_lat, -180.0, hi - 360.0, where, "order by nm", limit, lat, lon, true);
    out.insert(out.end(), two.begin(), two.end());
  }
  else
    out = box_query_cai(min_lat, max_lat, lo, hi, where, "order by nm", limit, lat, lon, true);

  std::sort(out.begin(), out.end(), [](const airport_row& a, const airport_row& b) { return a.distance_nm < b.distance_nm; });
  if (static_cast<int>(out.size()) > limit)
    out.resize(static_cast<std::size_t>(limit));
  LOG_TRACE(database, "database: {} airports {:.0f}-{:.0f} nm from {:.4f},{:.4f}{}", out.size(), min_nm, max_nm, lat, lon,
            filter.category ? fmt::format(" for {}", plane_category_text_cai(*filter.category)) : std::string());
  return out;
}

std::optional<airport_row> xp_queries_cai::random_airport_near_cai(double lat, double lon, double min_nm, double max_nm, const airport_filter& filter,
                                                                   std::mt19937& rng)
{
  const auto all = airports_near_cai(lat, lon, min_nm, max_nm, filter, k_query_default_limit);
  if (all.empty())
    return std::nullopt;
  std::uniform_int_distribution<std::size_t> pick(0, all.size() - 1);
  return all[pick(rng)];
}

std::optional<airport_row> xp_queries_cai::airport_by_icao_cai(std::string_view icao, std::optional<double> near_lat, std::optional<double> near_lon)
{
  if (!ready_cai() || icao.empty())
    return std::nullopt;
  const bool        near = near_lat && near_lon;
  const std::string sql  = fmt::format("select {}, {} as nm from xp_airports a where a.icao = ?1 collate nocase order by nm, a.is_custom desc limit 1",
                                       k_airport_columns, near ? "mx_calc_distance(?2, ?3, a.lat, a.lon, 3440.065)" : "0.0");
  statement st = m_db->prepare_cai(sql);
  st.bind_text_cai(1, icao);
  if (near)
    st.bind_double_cai(2, *near_lat).bind_double_cai(3, *near_lon);
  if (!st.valid_cai() || st.step_cai() != step_result::row)
    return std::nullopt;
  airport_row r = read_airport_cai(st);
  r.distance_nm = st.column_double_cai(k_after_airport_columns);
  if (near)
    r.bearing_deg = sql_bearing_cai(*near_lat, *near_lon, r.lat, r.lon);
  return r;
}

std::vector<airport_row> xp_queries_cai::airports_in_box_cai(double min_lat, double max_lat, double min_lon, double max_lon, int min_rank, int limit,
                                                             int max_rank)
{
  m_bind_exclude.clear();
  std::string where = min_rank > 0 ? fmt::format(" and a.rank >= {}", min_rank) : std::string();
  if (max_rank < 5)
    where += fmt::format(" and a.rank <= {}", max_rank);
  if (min_lon > max_lon)   // the box crosses the date line
  {
    auto out = box_query_cai(min_lat, max_lat, min_lon, 180.0, where, "order by a.rank desc", limit, 0, 0, false);
    auto two = box_query_cai(min_lat, max_lat, -180.0, max_lon, where, "order by a.rank desc", limit, 0, 0, false);
    out.insert(out.end(), two.begin(), two.end());
    std::stable_sort(out.begin(), out.end(), [](const airport_row& a, const airport_row& b) { return a.rank > b.rank; });
    if (static_cast<int>(out.size()) > limit)
      out.resize(static_cast<std::size_t>(limit));
    return out;
  }
  return box_query_cai(min_lat, max_lat, min_lon, max_lon, where, "order by a.rank desc", limit, 0, 0, false);
}

std::optional<xp_queries_cai::airport_at_result> xp_queries_cai::airport_at_cai(double lat, double lon)
{
  if (!ready_cai())
    return std::nullopt;
  // ?1 ?2 the point, ?3 the margin (degrees), ?4 the heliport radius (m)
  const std::string sql = fmt::format(R"(
with near as (
  select a.* from xp_airports_rtree r join xp_airports a on a.icao_id = r.id
  where r.min_lat <= ?1 + ?3 and r.max_lat >= ?1 - ?3 and r.min_lon <= ?2 + ?3 and r.max_lon >= ?2 - ?3
),
hit as (
  select a.*,
         case
           when a.boundary is not null and a.boundary <> '' and mx_is_plane_in_airport_boundary(?1, ?2, a.boundary) = 1 then 1
           when exists (select 1 from xp_runways w where w.icao_id = a.icao_id
                          and mx_is_plane_in_rw_area(?1, ?2, w.end1_lat, w.end1_lon, w.end2_lat, w.end2_lon, ifnull(w.width_m, 30.0)) = 1) then 2
           when a.ap_type in (16, 17) and mx_calc_distance(?1, ?2, a.lat, a.lon, 6371000.0) <= ?4 then 3
           else 0
         end as how,
         mx_calc_distance(?1, ?2, a.lat, a.lon, 6371000.0) as dist_m
  from near a
)
select {}, a.how from hit a where a.how > 0 order by a.how, a.dist_m limit 1)", k_airport_columns);
  statement st = m_db->prepare_cai(sql);
  st.bind_double_cai(1, lat).bind_double_cai(2, lon).bind_double_cai(3, k_default_airport_find_margin_deg).bind_double_cai(4, k_default_airport_find_radius_m);
  if (!st.valid_cai() || st.step_cai() != step_result::row)
    return std::nullopt;
  airport_at_result out;
  out.row             = read_airport_cai(st);
  out.how             = static_cast<int>(st.column_int_cai(k_after_airport_columns));
  out.row.distance_nm = sql_distance_cai(lat, lon, out.row.lat, out.row.lon, 3440.065);
  return out;
}

std::vector<airport_row> xp_queries_cai::airports_search_cai(std::string_view text, int limit)
{
  // build 38 (M1b): the ICAO exactly first, then ICAO starting with the text, then the name
  // containing it; bigger airports first in each group.
  std::vector<airport_row> out;
  if (!ready_cai() || text.empty())
    return out;
  const std::string sql = fmt::format(
    "select {}, case when upper(a.icao) = upper(?1) then 0 when upper(a.icao) like upper(?1) || '%' then 1 else 2 end as grp"
    " from xp_airports a where upper(a.icao) like upper(?1) || '%' or a.name like '%' || ?1 || '%'"
    " order by grp, a.rank desc, a.icao limit {}",
    k_airport_columns, limit);
  statement st = m_db->prepare_cai(sql);
  if (!st.valid_cai())
    return out;
  st.bind_text_cai(1, std::string(text));
  while (st.step_cai() == step_result::row)
    out.push_back(read_airport_cai(st));
  return out;
}

std::vector<runway_row> xp_queries_cai::runways_cai(std::int64_t airport_id)
{
  std::vector<runway_row> out;
  if (!ready_cai())
    return out;
  statement st = m_db->prepare_cai("select code, end1, end2, end1_lat, end1_lon, end2_lat, end2_lon, length_m, landing_m, width_m, surface"
                                   " from xp_runways where icao_id = ?1 order by landing_m desc");
  st.bind_int_cai(1, airport_id);
  while (st.step_cai() == step_result::row)
  {
    runway_row r;
    r.airport_id = airport_id;
    r.code      = static_cast<int>(st.column_int_cai(0));
    r.end1      = st.column_text_cai(1);
    r.end2      = st.column_text_cai(2);
    r.lat1      = st.column_double_cai(3);
    r.lon1      = st.column_double_cai(4);
    r.lat2      = st.column_double_cai(5);
    r.lon2      = st.column_double_cai(6);
    r.length_m  = static_cast<int>(st.column_int_cai(7));
    r.landing_m = static_cast<int>(st.column_int_cai(8));
    r.width_m   = st.column_double_cai(9);
    r.surface   = static_cast<int>(st.column_int_cai(10));
    out.push_back(std::move(r));
  }
  return out;
}

std::vector<runway_row> xp_queries_cai::runways_in_box_cai(double min_lat, double max_lat, double min_lon, double max_lon, int limit)
{
  std::vector<runway_row> out;
  if (!ready_cai())
    return out;
  // min_lon > max_lon: the box crosses the date line
  const std::string lon_cond = min_lon <= max_lon ? "r.max_lon >= ?3 and r.min_lon <= ?4" : "(r.max_lon >= ?3 or r.min_lon <= ?4)";
  statement st = m_db->prepare_cai(
    "select w.icao_id, w.code, w.end1, w.end2, w.end1_lat, w.end1_lon, w.end2_lat, w.end2_lon, w.length_m, w.landing_m, w.width_m, w.surface"
    " from xp_airports_rtree r join xp_runways w on w.icao_id = r.id"
    " where r.max_lat >= ?1 and r.min_lat <= ?2 and " + lon_cond + " order by w.length_m desc limit ?5");
  st.bind_double_cai(1, min_lat).bind_double_cai(2, max_lat).bind_double_cai(3, min_lon).bind_double_cai(4, max_lon).bind_int_cai(5, limit);
  while (st.step_cai() == step_result::row)
  {
    runway_row r;
    r.airport_id = st.column_int_cai(0);
    r.code       = static_cast<int>(st.column_int_cai(1));
    r.end1       = st.column_text_cai(2);
    r.end2       = st.column_text_cai(3);
    r.lat1       = st.column_double_cai(4);
    r.lon1       = st.column_double_cai(5);
    r.lat2       = st.column_double_cai(6);
    r.lon2       = st.column_double_cai(7);
    r.length_m   = static_cast<int>(st.column_int_cai(8));
    r.landing_m  = static_cast<int>(st.column_int_cai(9));
    r.width_m    = st.column_double_cai(10);
    r.surface    = static_cast<int>(st.column_int_cai(11));
    out.push_back(std::move(r));
  }
  return out;
}

std::vector<ramp_row> xp_queries_cai::ramps_in_box_cai(double min_lat, double max_lat, double min_lon, double max_lon, int limit)
{
  // fix (build 46): the tables directly, through their icao_id index. Joining the R-tree with
  // ramps_vu (a UNION ALL view) made SQLite scan every ramp for every airport: X-Plane froze
  // for seconds at ramp zoom.
  std::vector<ramp_row> out;
  if (!ready_cai())
    return out;
  const std::string lon_cond = min_lon <= max_lon ? "r.max_lon >= ?3 and r.min_lon <= ?4" : "(r.max_lon >= ?3 or r.min_lon <= ?4)";
  const std::string ids      = "(select r.id from xp_airports_rtree r where r.max_lat >= ?1 and r.min_lat <= ?2 and " + lon_cond + ")";
  statement st = m_db->prepare_cai("select icao_id, name, lat, lon, heading_deg, ifnull(for_planes, ''), ifnull(width_code, ''), 1, 0.0,"
                                   " ifnull(location_type, ''), ifnull(operation_type, ''), ifnull(airlines, '') from xp_ramps where icao_id in " + ids +
                                   " union all select icao_id, name, lat, lon, heading_deg, '|helos|', 'B', 2, max(ifnull(length_m, 0), ifnull(width_m, 0)),"
                                   " '', 'general_aviation', '' from xp_helipads where icao_id in " + ids + " limit ?5");
  st.bind_double_cai(1, min_lat).bind_double_cai(2, max_lat).bind_double_cai(3, min_lon).bind_double_cai(4, max_lon).bind_int_cai(5, limit);
  while (st.step_cai() == step_result::row)
  {
    ramp_row r;
    r.airport_id  = st.column_int_cai(0);
    r.name        = st.column_text_cai(1);
    r.lat         = st.column_double_cai(2);
    r.lon         = st.column_double_cai(3);
    r.heading_deg = heading_360_cai(st.column_double_cai(4));
    r.for_planes  = st.column_text_cai(5);
    r.width_code  = st.column_text_cai(6);
    r.is_helipad  = st.column_int_cai(7) == 2;
    r.size_m      = st.column_double_cai(8);   // build 89
    r.location_type  = st.column_text_cai(9);   // build 92
    r.operation_type = st.column_text_cai(10);
    r.airlines       = st.column_text_cai(11);
    out.push_back(std::move(r));
  }
  return out;
}

std::string xp_queries_cai::boundary_cai(std::int64_t airport_id)
{
  if (!ready_cai())
    return {};
  statement st = m_db->prepare_cai("select ifnull(boundary, '') from xp_airports where icao_id = ?1");
  st.bind_int_cai(1, airport_id);
  return st.step_cai() == step_result::row ? st.column_text_cai(0) : std::string{};
}

std::vector<std::pair<std::int64_t, std::string>> xp_queries_cai::boundaries_in_box_cai(double min_lat, double max_lat, double min_lon, double max_lon,
                                                                                         int limit)
{
  std::vector<std::pair<std::int64_t, std::string>> out;
  if (!ready_cai())
    return out;
  const std::string lon_cond = min_lon <= max_lon ? "r.max_lon >= ?3 and r.min_lon <= ?4" : "(r.max_lon >= ?3 or r.min_lon <= ?4)";
  statement st = m_db->prepare_cai("select a.icao_id, a.boundary from xp_airports_rtree r join xp_airports a on a.icao_id = r.id"
                                   " where r.max_lat >= ?1 and r.min_lat <= ?2 and " + lon_cond + " and ifnull(a.boundary, '') <> '' limit ?5");
  st.bind_double_cai(1, min_lat).bind_double_cai(2, max_lat).bind_double_cai(3, min_lon).bind_double_cai(4, max_lon).bind_int_cai(5, limit);
  while (st.step_cai() == step_result::row)
    out.emplace_back(st.column_int_cai(0), st.column_text_cai(1));
  return out;
}

std::vector<freq_row> xp_queries_cai::freqs_cai(std::int64_t airport_id)
{
  std::vector<freq_row> out;
  if (!ready_cai())
    return out;
  statement st = m_db->prepare_cai("select code, freq_khz, ifnull(name, '') from xp_ap_freq where icao_id = ?1 order by code, freq_khz");
  st.bind_int_cai(1, airport_id);
  while (st.step_cai() == step_result::row)
  {
    freq_row f;
    f.code     = static_cast<int>(st.column_int_cai(0));
    f.freq_khz = static_cast<int>(st.column_int_cai(1));
    f.name     = st.column_text_cai(2);
    out.push_back(std::move(f));
  }
  return out;
}

std::vector<ramp_row> xp_queries_cai::ramps_cai(std::int64_t airport_id, std::optional<plane_category> category)
{
  std::vector<ramp_row> out;
  if (!ready_cai())
    return out;
  // ramps_vu: ramps and (for helos) helipads, with v3's kind flags
  std::string cond;
  if (category)
  {
    switch (*category)
    {
      case plane_category::helos:          cond = " and helos = 1"; break;
      case plane_category::props:
      case plane_category::prop_floats:    cond = " and which_table = 1 and (props = 1 or ifnull(for_planes, '') = '')"; break;
      case plane_category::turboprops:     cond = " and which_table = 1 and (turboprops = 1 or props = 1 or ifnull(for_planes, '') = '')"; break;
      case plane_category::jets:           cond = " and which_table = 1 and (jet = 1 or heavy = 1)"; break;
      case plane_category::airliner:       cond = " and which_table = 1 and (jet = 1 or heavy = 1 or terminal = 1)"; break;
      case plane_category::heavy_airliner: cond = " and which_table = 1 and (heavy = 1 or width_code in ('E', 'F'))"; break;
    }
  }
  // build 92: ramps_vu has the operation type; the location type and the airlines come from
  // xp_ramps (the view is in databases built before; it is not changed)
  statement st = m_db->prepare_cai("select v.name, v.lat, v.lon, v.heading_deg, v.for_planes, v.width_code, v.which_table, ifnull(v.operation_type, ''),"
                                   " ifnull((select x.location_type from xp_ramps x where x.icao_id = v.icao_id and x.lat = v.lat and x.lon = v.lon limit 1), ''),"
                                   " ifnull((select x.airlines from xp_ramps x where x.icao_id = v.icao_id and x.lat = v.lat and x.lon = v.lon limit 1), '')"
                                   " from ramps_vu v where v.icao_id = ?1" + cond);
  st.bind_int_cai(1, airport_id);
  while (st.step_cai() == step_result::row)
  {
    ramp_row r;
    r.airport_id  = airport_id;
    r.name        = st.column_text_cai(0);
    r.lat         = st.column_double_cai(1);
    r.lon         = st.column_double_cai(2);
    r.heading_deg = heading_360_cai(st.column_double_cai(3));   // build 42 fix1: -7 -> 353
    r.for_planes  = st.column_text_cai(4);
    r.width_code  = st.column_text_cai(5);
    r.is_helipad  = st.column_int_cai(6) == 2;
    r.operation_type = st.column_text_cai(7);   // build 92
    if (!r.is_helipad)
    {
      r.location_type = st.column_text_cai(8);
      r.airlines      = st.column_text_cai(9);
    }
    out.push_back(std::move(r));
  }
  return out;
}

std::vector<navaid_row> xp_queries_cai::ils_in_box_cai(double min_lat, double max_lat, double min_lon, double max_lon, int limit)
{
  std::vector<navaid_row> out;
  if (!ready_cai())
    return out;
  if (min_lon > max_lon)   // the box crosses the date line: two reads
  {
    out       = ils_in_box_cai(min_lat, max_lat, min_lon, 180.0, limit);
    auto east = ils_in_box_cai(min_lat, max_lat, -180.0, max_lon, limit);
    out.insert(out.end(), std::make_move_iterator(east.begin()), std::make_move_iterator(east.end()));
    return out;
  }
  statement st = m_db->prepare_cai(
    "select n.nav_id, n.code, n.ident, n.name, n.type, n.region, n.lat, n.lon, n.freq, n.range_nm, n.bearing_deg, n.icao"
    "  from xp_navaids_rtree r join xp_navaids n on n.nav_id = r.id"
    " where r.min_lat <= ?2 and r.max_lat >= ?1 and r.min_lon <= ?4 and r.max_lon >= ?3 and n.code in (4, 5)"
    " limit ?5");
  st.bind_double_cai(1, min_lat);
  st.bind_double_cai(2, max_lat);
  st.bind_double_cai(3, min_lon);
  st.bind_double_cai(4, max_lon);
  st.bind_int_cai(5, limit);
  while (st.step_cai() == step_result::row)
  {
    navaid_row row;
    row.id          = st.column_int_cai(0);
    row.code        = static_cast<int>(st.column_int_cai(1));
    row.ident       = st.column_text_cai(2);
    row.name        = st.column_text_cai(3);
    row.type        = st.column_text_cai(4);
    row.region      = st.column_text_cai(5);
    row.lat         = st.column_double_cai(6);
    row.lon         = st.column_double_cai(7);
    row.freq        = static_cast<int>(st.column_int_cai(8));
    row.range_nm    = static_cast<int>(st.column_int_cai(9));
    row.bearing_deg = st.column_double_cai(10);
    row.icao        = st.column_text_cai(11);
    out.push_back(std::move(row));
  }
  return out;
}

std::vector<navaid_row> xp_queries_cai::navaids_in_box_cai(double min_lat, double max_lat, double min_lon, double max_lon, int limit)
{
  std::vector<navaid_row> out;
  if (!ready_cai())
    return out;
  if (min_lon > max_lon)   // the box crosses the date line: two reads
  {
    out       = navaids_in_box_cai(min_lat, max_lat, min_lon, 180.0, limit);
    auto east = navaids_in_box_cai(min_lat, max_lat, -180.0, max_lon, limit);
    out.insert(out.end(), std::make_move_iterator(east.begin()), std::make_move_iterator(east.end()));
    if (static_cast<int>(out.size()) > limit)
      out.resize(static_cast<std::size_t>(limit));
    return out;
  }
  statement st = m_db->prepare_cai(
    "select n.nav_id, n.code, n.ident, n.name, n.type, n.region, n.lat, n.lon, n.freq, n.range_nm"
    "  from xp_navaids_rtree r join xp_navaids n on n.nav_id = r.id"
    " where r.min_lat <= ?2 and r.max_lat >= ?1 and r.min_lon <= ?4 and r.max_lon >= ?3"
    "   and (n.code in (2, 3, 13)"
    // 97 fix6: the VOR next to a DME is looked up through the R-tree (it scanned the whole table for
    // each DME: 13 s a read)
    "        or (n.code = 12 and not exists (select 1 from xp_navaids_rtree r2 join xp_navaids v on v.nav_id = r2.id"
    "                                         where r2.min_lat <= n.lat + 0.05 and r2.max_lat >= n.lat - 0.05"
    "                                           and r2.min_lon <= n.lon + 0.05 and r2.max_lon >= n.lon - 0.05"
    "                                           and v.code = 3 and v.ident = n.ident"
    "                                           and abs(v.lat - n.lat) < 0.05 and abs(v.lon - n.lon) < 0.05)))"
    " order by n.range_nm desc limit ?5");
  st.bind_double_cai(1, min_lat);
  st.bind_double_cai(2, max_lat);
  st.bind_double_cai(3, min_lon);
  st.bind_double_cai(4, max_lon);
  st.bind_int_cai(5, limit);
  while (st.step_cai() == step_result::row)
  {
    navaid_row row;
    row.id       = st.column_int_cai(0);
    row.code     = static_cast<int>(st.column_int_cai(1));
    row.ident    = st.column_text_cai(2);
    row.name     = st.column_text_cai(3);
    row.type     = st.column_text_cai(4);
    row.region   = st.column_text_cai(5);
    row.lat      = st.column_double_cai(6);
    row.lon      = st.column_double_cai(7);
    row.freq     = static_cast<int>(st.column_int_cai(8));
    row.range_nm = static_cast<int>(st.column_int_cai(9));
    out.push_back(std::move(row));
  }
  return out;
}

std::vector<ils_row> xp_queries_cai::ils_cai(std::string_view icao)
{
  std::vector<ils_row> out;
  if (!ready_cai())
    return out;
  statement st = m_db->prepare_cai("select ident, name, type, lat, lon, freq, bearing_deg from xp_navaids where icao = ?1 and code in (4, 5) order by name");
  st.bind_text_cai(1, icao);
  while (st.step_cai() == step_result::row)
  {
    ils_row r;
    r.ident      = st.column_text_cai(0);
    r.runway     = st.column_text_cai(1);
    r.type       = st.column_text_cai(2);
    r.lat        = st.column_double_cai(3);
    r.lon        = st.column_double_cai(4);
    r.freq       = static_cast<int>(st.column_int_cai(5));
    r.course_deg = st.column_double_cai(6);
    out.push_back(std::move(r));
  }
  return out;
}

} // namespace mx::db
