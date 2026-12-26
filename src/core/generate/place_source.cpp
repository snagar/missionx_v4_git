// =====================================================================================
// core/generate/place_source.cpp
// Developer: Snagar.Dev
// build 82: see place_source.hpp.
// =====================================================================================

#include "core/generate/place_source.hpp"

#include <chrono>
#include <thread>
#include <utility>

#include <fmt/format.h>

#include "core/engine/geo.hpp"
#include "core/log/log.hpp"

namespace mx::generate
{

namespace
{

inline constexpr int k_cancel_poll_ms = 10;   // a fixed source's test pause checks Cancel this often

double ms_since_cai(std::chrono::steady_clock::time_point started)
{
  return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
}

// Does a database airport row count as this kind of place?
bool row_is_kind_cai(const db::airport_row& row, place_kind kind)
{
  constexpr int k_ap_type_land     = 1;
  constexpr int k_ap_type_heliport = 17;
  switch (kind)
  {
    case place_kind::airport:  return row.ap_type != k_ap_type_heliport && !row.is_oilrig;
    case place_kind::heliport: return row.ap_type == k_ap_type_heliport && !row.is_oilrig;
    case place_kind::helipad:  return row.ap_type == k_ap_type_land && row.helipads > 0 && !row.is_oilrig;
    case place_kind::oil_rig:  return row.is_oilrig;
    default:                   return false;
  }
}

} // namespace

// --- the X-Plane database ------------------------------------------------------------

db_place_source_cai::db_place_source_cai(std::filesystem::path db_file) : m_db_file(std::move(db_file)) {}

db_place_source_cai::db_place_source_cai(db::database* open_db) : m_open_db(open_db) {}

bool db_place_source_cai::serves_cai(place_kind kind) const
{
  return kind == place_kind::airport || kind == place_kind::heliport || kind == place_kind::helipad || kind == place_kind::oil_rig;
}

source_result db_place_source_cai::find_cai(const place_query& query, const cancel_check& cancel)
{
  const std::lock_guard<std::mutex> lock(m_mutex);
  const auto                        started = std::chrono::steady_clock::now();
  source_result                     result;
  if (!serves_cai(query.kind))
  {
    result.error = fmt::format("{} has no {}", name_cai(), place_kind_key_cai(query.kind));
    return result;
  }
  if (cancel && cancel())
  {
    result.cancelled = true;
    return result;
  }

  // a reader on this (worker) thread; the tests pass an open connection
  db::xp_queries_cai queries(m_open_db);
  if (m_open_db == nullptr && !queries.open_reader_cai(m_db_file))
  {
    result.error      = fmt::format("{}: cannot open {}", name_cai(), m_db_file.filename().string());
    result.elapsed_ms = ms_since_cai(started);
    return result;
  }
  if (!queries.ready_cai())
  {
    result.error = fmt::format("{}: not ready", name_cai());
    return result;
  }

  db::airport_filter filter;
  // a heliport, a helipad or an oil rig is for helicopters whatever the plane: no category there
  if (query.kind == place_kind::airport)
    filter.category = query.plane;
  result.asked = fmt::format("airports_near({:.4f}, {:.4f}, {:.1f}..{:.1f} nm, category {}, limit {}), then kind {}", query.from_lat,
                             query.from_lon, query.min_nm, query.max_nm,
                             filter.category ? db::plane_category_text_cai(*filter.category) : "any", query.limit,
                             place_kind_key_cai(query.kind));
  const auto rows = queries.airports_near_cai(query.from_lat, query.from_lon, query.min_nm, query.max_nm, filter, query.limit);
  if (rows.empty() && !queries.last_error_cai().empty())
    result.error = fmt::format("{}: {}", name_cai(), queries.last_error_cai());
  for (const auto& row : rows)
  {
    if (!row_is_kind_cai(row, query.kind))
      continue;
    place found;
    found.kind        = query.kind;
    found.id          = place_id_for_icao_cai(row.icao);
    found.name        = row.name;
    found.icao        = row.icao;
    found.lat         = row.lat;
    found.lon         = row.lon;
    found.elev_ft     = row.elev_ft;
    found.source      = name_cai();
    found.distance_nm = row.distance_nm;
    found.bearing_deg = row.bearing_deg;
    if (query.kind == place_kind::airport)   // build 94
      found.size = airport_size_for_cai(row.rw_max_m, row.rw_hard_max_m, row.airliner_ramps);
    result.places.push_back(std::move(found));
  }
  result.elapsed_ms = ms_since_cai(started);
  return result;
}

// --- a fixed list -----------------------------------------------------------------------

fixed_place_source_cai::fixed_place_source_cai(std::string name, std::vector<place> places) : m_name(std::move(name)), m_places(std::move(places)) {}

bool fixed_place_source_cai::serves_cai(place_kind kind) const
{
  for (const auto& known : m_places)
    if (known.kind == kind)
      return true;
  return false;
}

source_result fixed_place_source_cai::find_cai(const place_query& query, const cancel_check& cancel)
{
  const auto started = std::chrono::steady_clock::now();
  ++m_calls;
  source_result result;
  result.asked = fmt::format("fixed list \"{}\": {}", m_name, describe_query_cai(query));
  for (int waited_ms = 0; waited_ms < m_delay_ms; waited_ms += k_cancel_poll_ms)
  {
    if (cancel && cancel())
    {
      result.cancelled  = true;
      result.elapsed_ms = ms_since_cai(started);
      return result;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(k_cancel_poll_ms));
  }
  const engine::geo_point from{ query.from_lat, query.from_lon };
  for (const auto& known : m_places)
  {
    if (known.kind != query.kind)
      continue;
    const double distance_nm = engine::distance_m_cai(from, { known.lat, known.lon }) / engine::k_m_per_nm;
    if (distance_nm < query.min_nm || distance_nm > query.max_nm)
      continue;
    place found       = known;
    found.source      = m_name;
    found.distance_nm = distance_nm;
    found.bearing_deg = engine::bearing_deg_cai(from, { known.lat, known.lon });
    result.places.push_back(std::move(found));
  }
  result.elapsed_ms = ms_since_cai(started);
  return result;
}

} // namespace mx::generate
