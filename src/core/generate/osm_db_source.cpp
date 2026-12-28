// =====================================================================================
// core/generate/osm_db_source.cpp
// Developer: Snagar.Dev
// build 83: see osm_db_source.hpp.
// =====================================================================================

#include "core/generate/osm_db_source.hpp"

#include <algorithm>
#include <chrono>
#include <system_error>

#include <fmt/format.h>
#include <fmt/ranges.h>

#include "core/db/sqlite_db.hpp"
#include "core/generate/query_texts.hpp"
#include "core/log/log.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::generate
{

namespace
{

double ms_since_cai(std::chrono::steady_clock::time_point started)
{
  return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
}

std::string column_text_cai(const db::statement& stmt, std::string_view name)
{
  const int col = stmt.column_index_cai(name);
  return col >= 0 && !stmt.column_is_null_cai(col) ? stmt.column_text_cai(col) : std::string{};
}

// the values of a query, for the log ("?1=32.000000 ?2=...")
std::string binds_text_cai(const std::vector<std::string>& values)
{
  std::string text;
  for (std::size_t index = 0; index < values.size(); ++index)
    text += fmt::format("{}?{}={}", index == 0 ? "" : " ", index + 1, values[index]);
  return text;
}

// One road / trail / place query on one open file; the rows become places.
struct osm_query_run
{
  const char*  text_name{ nullptr };
  const char*  table{ nullptr };   // "road", "trail", "place": the place id's middle part
};

} // namespace

osm_db_source_cai::osm_db_source_cai(std::filesystem::path folder) : m_folder(std::move(folder)) {}

bool osm_db_source_cai::serves_cai(place_kind kind) const
{
  return kind == place_kind::hospital || kind == place_kind::osm_spot;
}

std::vector<std::filesystem::path> osm_db_source_cai::osm_files_cai() const
{
  std::vector<std::filesystem::path> files;
  std::error_code                    error;
  if (!std::filesystem::is_directory(m_folder, error))
    return files;
  for (const auto& entry : std::filesystem::directory_iterator(m_folder, error))
    if (entry.is_regular_file(error))
      files.push_back(entry.path());
  std::sort(files.begin(), files.end());
  return files;
}

source_result osm_db_source_cai::find_cai(const place_query& query, const cancel_check& cancel)
{
  const std::lock_guard<std::mutex> lock(m_mutex);
  const auto                        started = std::chrono::steady_clock::now();
  source_result                     result;
  if (!serves_cai(query.kind))
  {
    result.error = fmt::format("{} has no {}", name_cai(), place_kind_key_cai(query.kind));
    return result;
  }
  const auto files = osm_files_cai();
  if (files.empty())
  {
    // not an error: most users have no local OSM files; Overpass is asked next
    result.asked      = fmt::format("no files in {}", util::to_utf8_cai(m_folder));
    result.elapsed_ms = ms_since_cai(started);
    LOG_TRACE(generate, "generate: osm db: {}", result.asked);
    return result;
  }

  const geo_box box = box_around_cai(query.from_lat, query.from_lon, query.max_nm * k_osmdb_box_margin);
  std::vector<osm_query_run> runs;
  if (query.kind == place_kind::hospital)
    runs.push_back({ k_text_osmdb_places, "place" });
  else
  {
    // build 84: a scenario may ask for roads or trails only
    if (query.way_kind.empty() || query.way_kind == "road")
      runs.push_back({ k_text_osmdb_roads, "road" });
    if (query.way_kind.empty() || query.way_kind == "trail" || query.way_kind == "piste")   // 102 fix7: pistes are in "trails"
      runs.push_back({ k_text_osmdb_trails, "trail" });
  }
  // build 84: the scenario's OSM classes (v3's db_tag filters): "and c.name in ('primary', ...)"
  std::string designer_filter;
  if (query.kind == place_kind::osm_spot)
  {
    const auto classes = safe_class_names_cai(query.way_classes);
    if (!classes.empty())
    {
      std::vector<std::string> quoted;
      for (const auto& name : classes)
        quoted.push_back(fmt::format("'{}'", name));
      designer_filter = fmt::format("and c.name in ({})", fmt::join(quoted, ", "));
    }
    // 102 fix7: pistes: the trails marked as one, by their piste type
    if (query.way_kind == "piste")
    {
      std::vector<std::string> quoted;
      for (const auto& name : classes)
        quoted.push_back(fmt::format("'{}'", name));
      designer_filter = quoted.empty() ? std::string("and t.piste") : fmt::format("and t.piste and pt.name in ({})", fmt::join(quoted, ", "));
    }
  }

  std::vector<std::string> asked_lines;
  for (const auto& file : files)
  {
    if (cancel && cancel())
    {
      result.cancelled  = true;
      result.elapsed_ms = ms_since_cai(started);
      return result;
    }
    const std::string file_name = util::to_utf8_cai(file.filename());
    db::database      osm_db;
    if (!osm_db.open_cai(file, db::open_mode::read_only))
    {
      LOG_TRACE(generate, "generate: osm db: {} does not open: {}", file_name, osm_db.last_error_cai());
      continue;
    }
    // step 1: is it an OSM v2 database? (a file that is not SQLite fails here, quietly)
    {
      db::statement check = osm_db.prepare_cai(query_text_cai(k_text_osmdb_structure));
      if (!check.valid_cai() || check.step_cai() != db::step_result::row || check.column_int_cai(0) != 1)
      {
        LOG_INFO("generate: osm db: {} skipped: not an OSM v2 database (or built before schema 11)", file_name);
        continue;
      }
      LOG_TRACE(generate, "generate: osm db: {} schema {}", file_name, column_text_cai(check, "schema_version"));
    }
    // step 2: does it cover the area? (no "bounds" rows: the R-tree decides)
    {
      db::statement bounds = osm_db.prepare_cai(query_text_cai(k_text_osmdb_bounds));
      if (!bounds.valid_cai())
      {
        LOG_WARN("generate: osm db: {}: the bounds query failed: {}", file_name, osm_db.last_error_cai());
        continue;
      }
      bounds.bind_double_cai(1, box.south).bind_double_cai(2, box.north).bind_double_cai(3, box.west).bind_double_cai(4, box.east);
      if (bounds.step_cai() == db::step_result::row && bounds.column_int_cai(0) > 0 && bounds.column_int_cai(1) == 0)
      {
        LOG_TRACE(generate, "generate: osm db: {} does not cover {:.4f},{:.4f} .. {:.4f},{:.4f}", file_name, box.south, box.west, box.north, box.east);
        continue;
      }
    }
    // step 3: the rows
    for (const auto& run : runs)
    {
      const std::string sql = fill_text_cai(query_text_cai(run.text_name), { { "designer_filter", designer_filter } });
      std::vector<std::string> values = { fmt::format("{:.6f}", query.from_lat), fmt::format("{:.6f}", query.from_lon), fmt::format("{:.6f}", box.south),
                                          fmt::format("{:.6f}", box.north),      fmt::format("{:.6f}", box.west),      fmt::format("{:.6f}", box.east),
                                          fmt::format("{:.2f}", query.min_nm),   fmt::format("{:.2f}", query.max_nm) };
      db::statement stmt = osm_db.prepare_cai(sql);
      if (!stmt.valid_cai())
      {
        LOG_WARN("generate: osm db: {}: \"{}\" does not prepare: {}", file_name, run.text_name, osm_db.last_error_cai());
        continue;
      }
      stmt.bind_double_cai(1, query.from_lat).bind_double_cai(2, query.from_lon);
      stmt.bind_double_cai(3, box.south).bind_double_cai(4, box.north).bind_double_cai(5, box.west).bind_double_cai(6, box.east);
      stmt.bind_double_cai(7, query.min_nm).bind_double_cai(8, query.max_nm);
      const bool places_query = query.kind == place_kind::hospital;
      if (places_query)
      {
        stmt.bind_text_cai(9, "hospital");
        stmt.bind_int_cai(10, k_osmdb_place_rows);
        values.emplace_back("hospital");
        values.push_back(std::to_string(k_osmdb_place_rows));
      }
      else
      {
        stmt.bind_int_cai(9, static_cast<std::int64_t>(query.seed));
        stmt.bind_int_cai(10, k_osmdb_rows_per_query);
        values.push_back(std::to_string(query.seed));
        values.push_back(std::to_string(k_osmdb_rows_per_query));
      }
      log_sent_text_cai("generate: osm db", run.text_name, fmt::format("{} [{}]", file_name, binds_text_cai(values)), sql);

      const auto run_started = std::chrono::steady_clock::now();
      int        rows        = 0;
      while (stmt.step_cai() == db::step_result::row)
      {
        ++rows;
        place found;
        found.kind   = query.kind;
        found.source = name_cai();
        found.id     = fmt::format("osmdb:{}/{}", run.table, column_text_cai(stmt, "id"));
        found.name   = column_text_cai(stmt, "display_name");
        found.detail = column_text_cai(stmt, "display_desc");
        if (places_query)
        {
          found.icao = column_text_cai(stmt, "display_id");
          found.lat  = stmt.column_double_cai(stmt.column_index_cai("lat"));
          found.lon  = stmt.column_double_cai(stmt.column_index_cai("lon"));
        }
        else if (!parse_picked_node_cai(column_text_cai(stmt, "picked_node"), found.lat, found.lon, &found.way_bearing_deg))
          continue;
        if (found.name.empty())
          found.name = found.detail.empty() ? std::string("OSM point") : found.detail;
        result.places.push_back(std::move(found));
      }
      const std::string line = fmt::format("{}: {} {} rows in {:.0f} ms", file_name, run.text_name, rows, ms_since_cai(run_started));
      LOG_INFO("generate: osm db: {}", line);
      asked_lines.push_back(line);
    }
  }
  result.asked      = asked_lines.empty() ? std::string("no OSM v2 file covers the area") : fmt::format("{}", fmt::join(asked_lines, "; "));
  result.elapsed_ms = ms_since_cai(started);
  return result;
}

} // namespace mx::generate
