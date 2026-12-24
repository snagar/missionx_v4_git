// =====================================================================================
// core/db/xp_db_service.cpp
// Developer: Snagar.Dev
//
// Role:
//   The database build worker (see xp_db_service.hpp).
// =====================================================================================

#include "core/db/xp_db_service.hpp"

#include <chrono>
#include <system_error>

#include <fmt/format.h>

#include "core/db/xp_schema.hpp"
#include "core/db/xp_sources.hpp"
#include "core/log/log.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::db
{

namespace fs = std::filesystem;

namespace
{

long long now_ms_cai()
{
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

std::uint64_t meta_number_cai(database& db, std::string_view key)
{
  const auto text = get_meta_cai(db, key);
  if (!text || text->empty())
    return 0;
  try
  {
    return std::stoull(*text);
  }
  catch (...)
  {
    return 0;
  }
}

// Escapes a path for a SQL string literal ('' for ').
std::string sql_quote_cai(const std::string& text)
{
  std::string out = "'";
  for (const char c : text)
  {
    out += c;
    if (c == '\'')
      out += '\'';
  }
  return out + "'";
}

} // namespace

const char* build_stage_text_cai(build_stage stage)
{
  switch (stage)
  {
    case build_stage::idle:             return "not started";
    case build_stage::checking:         return "checking for changes";
    case build_stage::reading_airports: return "reading airports";
    case build_stage::reading_navaids:  return "reading navaids";
    case build_stage::indexing:         return "building indexes";
    case build_stage::swapping:         return "saving";
    case build_stage::ready:            return "ready";
    case build_stage::failed:           return "failed";
    case build_stage::stopped:          return "stopped";
  }
  return "";
}

xp_db_service_cai::xp_db_service_cai(fs::path db_file, fs::path xplane_root, int xp_major)
  : m_db_file(std::move(db_file)), m_xplane_root(std::move(xplane_root)), m_xp_major(xp_major)
{
}

xp_db_service_cai::~xp_db_service_cai()
{
  stop_cai();
}

bool xp_db_service_cai::start_cai(bool force)
{
  if (m_busy.load())
    return false;
  if (m_thread.joinable())
    m_thread.join();   // the last run has finished
  m_stop     = false;
  m_busy     = true;
  m_start_ms = now_ms_cai();
  {
    std::lock_guard lock(m_mutex);
    m_error.clear();
    m_current_pack.clear();
    m_built_now = false;
  }
  m_thread = std::thread([this, force] { run_cai(force); });
  return true;
}

void xp_db_service_cai::stop_cai()
{
  m_stop = true;
  if (m_thread.joinable())
    m_thread.join();
}

db_status xp_db_service_cai::status_cai() const
{
  db_status s;
  s.stage       = m_stage.load();
  s.busy        = m_busy.load();
  s.files_done  = m_files_done.load();
  s.files_total = m_files_total.load();
  s.airports    = m_live.airports.load();
  s.duplicates  = m_live.duplicates.load();
  s.ils         = m_live.ils.load();
  s.navaids     = m_live.navaids.load();
  s.seconds     = s.busy ? static_cast<double>(now_ms_cai() - m_start_ms.load()) / 1000.0 : m_seconds.load();
  std::lock_guard lock(m_mutex);
  s.current_pack = m_current_pack;
  s.built_utc    = m_built_utc;
  s.error        = m_error;
  s.built_now    = m_built_now;
  return s;
}

void xp_db_service_cai::set_stage_cai(build_stage stage)
{
  m_stage = stage;
  LOG_TRACE(database, "database: stage: {}", build_stage_text_cai(stage));
}

void xp_db_service_cai::fail_cai(const std::string& error)
{
  {
    std::lock_guard lock(m_mutex);
    m_error = error;
  }
  m_stage = build_stage::failed;
  LOG_ERROR("database: {}", error);
}

void xp_db_service_cai::load_meta_counts_cai(database& db)
{
  m_live.airports   = meta_number_cai(db, "xp_airports");
  m_live.ils        = meta_number_cai(db, "xp_ils");
  m_live.navaids    = meta_number_cai(db, "xp_navaids");
  m_live.duplicates = 0;
  m_seconds         = static_cast<double>(meta_number_cai(db, "xp_build_ms")) / 1000.0;
  std::lock_guard lock(m_mutex);
  m_built_utc = get_meta_cai(db, "xp_built_utc").value_or("");
}

void xp_db_service_cai::run_cai(bool force)
{
  try
  {
    // step 1: the real database (created when missing), WAL so readers never wait for the swap
    std::error_code ec;
    fs::create_directories(m_db_file.parent_path(), ec);
    // build 39: the file was renamed to xp_airports.db; the old one held only X-Plane data
    for (const char* suffix : { "", "-wal", "-shm" })
    {
      const auto old = m_db_file.parent_path() / (std::string(k_old_db_file_name) + suffix);
      // never the file in use (or its -wal / -shm): a database may still be named missionx.db
      if (m_db_file.filename() != fs::path(k_old_db_file_name) && fs::exists(old, ec) && fs::remove(old, ec))
        LOG_INFO("database: removed the old {} (now {})", mx::util::to_utf8_cai(old), k_db_file_name);
    }
    set_stage_cai(build_stage::checking);
    const auto check_start = now_ms_cai();   // build 76: how long the check takes
    const auto sources     = apt_sources_cai(m_xplane_root, m_xp_major);
    const auto nav_file    = nav_dat_file_cai(m_xplane_root);
    const auto fingerprint = sources_fingerprint_cai(sources, nav_file, m_xp_major);
    {
      database db;
      if (!db.open_cai(m_db_file))
      {
        fail_cai(fmt::format("cannot open {}: {}", mx::util::to_utf8_cai(m_db_file), db.last_error_cai()));
        m_busy = false;
        return;
      }
      db.exec_cai("PRAGMA journal_mode = WAL");
      create_meta_table_cai(db);
      const bool same = get_meta_cai(db, "xp_sources_hash").value_or("") == fingerprint &&
                        get_meta_cai(db, "xp_schema").value_or("") == std::to_string(k_xp_schema_version) && db.table_exists_cai("xp_airports");
      if (same && !force)
      {
        load_meta_counts_cai(db);
        m_files_total = static_cast<int>(sources.size());
        m_files_done  = m_files_total.load();
        LOG_INFO("database: up to date ({} airports, {} ILS/LOC, built {}); the check took {} ms ({} apt.dat files)", m_live.airports.load(),
                 m_live.ils.load(), status_cai().built_utc, now_ms_cai() - check_start, sources.size());
        set_stage_cai(build_stage::ready);
        m_busy = false;
        return;
      }
      LOG_INFO("database: {} ({} apt.dat files, X-Plane {})", force ? "rebuild asked" : "X-Plane data changed, building", sources.size(), m_xp_major);
    }

    // step 2: build into a separate file
    const auto start = now_ms_cai();
    if (!build_cai(sources, nav_file, fingerprint))
    {
      m_seconds = static_cast<double>(now_ms_cai() - start) / 1000.0;
      m_busy    = false;
      return;
    }
    m_seconds = static_cast<double>(now_ms_cai() - start) / 1000.0;
    {
      std::lock_guard lock(m_mutex);
      m_built_now = true;
    }
    set_stage_cai(build_stage::ready);
  }
  catch (const std::exception& e)
  {
    fail_cai(fmt::format("build stopped by an error: {}", e.what()));
  }
  catch (...)
  {
    fail_cai("build stopped by an unknown error");
  }
  m_busy = false;
}

bool xp_db_service_cai::build_cai(const std::vector<apt_source>& sources, const fs::path& nav_file, const std::string& fingerprint)
{
  const fs::path  built = fs::path(m_db_file).concat(".building");
  std::error_code ec;
  fs::remove(built, ec);
  const auto start = now_ms_cai();
  {
    database db;
    if (!db.open_cai(built))
    {
      fail_cai(fmt::format("cannot create {}: {}", mx::util::to_utf8_cai(built), db.last_error_cai()));
      return false;
    }
    xp_data_writer writer(db, &m_live);
    if (!writer.begin_cai(true))
    {
      fail_cai(fmt::format("cannot create the tables: {}", db.last_error_cai()));
      return false;
    }

    // step 2a: apt.dat, highest priority first
    set_stage_cai(build_stage::reading_airports);
    m_files_total = static_cast<int>(sources.size());
    m_files_done  = 0;
    for (const auto& src : sources)
    {
      {
        std::lock_guard lock(m_mutex);
        m_current_pack = src.pack;
      }
      writer.add_apt_dat_file_cai(src, &m_stop);   // a bad file is logged and skipped
      if (m_stop.load())
      {
        m_stage = build_stage::stopped;
        LOG_INFO("database: build stopped");
        return false;
      }
      ++m_files_done;
    }

    // step 2b: earth_nav.dat
    set_stage_cai(build_stage::reading_navaids);
    {
      std::lock_guard lock(m_mutex);
      m_current_pack = mx::util::to_utf8_cai(nav_file);
    }
    if (!writer.add_nav_dat_file_cai(nav_file, &m_stop))
    {
      if (m_stop.load())
      {
        m_stage = build_stage::stopped;
        return false;
      }
      LOG_WARN("database: no navaids from {}", mx::util::to_utf8_cai(nav_file));
    }

    // step 2c: indexes and the facts of this build
    set_stage_cai(build_stage::indexing);
    if (!writer.finish_cai())
    {
      fail_cai(fmt::format("cannot finish the build: {}", db.last_error_cai()));
      return false;
    }
    set_meta_cai(db, "xp_sources_hash", fingerprint);
    set_meta_cai(db, "xp_build_ms", std::to_string(now_ms_cai() - start));
    set_meta_cai(db, "xp_version", std::to_string(m_xp_major));
    {
      std::lock_guard lock(m_mutex);
      m_built_utc = get_meta_cai(db, "xp_built_utc").value_or("");
      m_current_pack.clear();
    }
    if (writer.stats_cai().airports_written == 0)
    {
      fail_cai("no airports were read: the database was not changed");
      return false;
    }
  }
  if (m_stop.load())
  {
    m_stage = build_stage::stopped;
    fs::remove(built, ec);
    return false;
  }

  // step 3: swap the xp_ tables of the real database
  set_stage_cai(build_stage::swapping);
  const auto swap_start = now_ms_cai();
  const bool ok         = swap_cai(built);
  fs::remove(built, ec);
  if (ok)
    LOG_INFO("database: saved to {} in {} ms (whole build {:.1f} s)", mx::util::to_utf8_cai(m_db_file), now_ms_cai() - swap_start,
             static_cast<double>(now_ms_cai() - start) / 1000.0);
  return ok;
}

bool xp_db_service_cai::swap_cai(const fs::path& built)
{
  database db;
  if (!db.open_cai(m_db_file))
  {
    fail_cai(fmt::format("cannot open {}: {}", mx::util::to_utf8_cai(m_db_file), db.last_error_cai()));
    return false;
  }
  db.exec_cai("PRAGMA journal_mode = WAL");
  if (!db.exec_cai("ATTACH DATABASE " + sql_quote_cai(mx::util::to_utf8_cai(built)) + " AS built"))
  {
    fail_cai(fmt::format("cannot attach the built data: {}", db.last_error_cai()));
    return false;
  }
  bool ok = false;
  {
    transaction tx(db);
    ok = tx.active_cai() && create_meta_table_cai(db) && create_xp_tables_cai(db);
    for (const char* table : k_xp_tables)
    {
      if (!ok)
        break;
      ok = db.exec_cai(fmt::format("insert into main.{0} select * from built.{0}", table));
    }
    ok = ok && create_xp_indexes_cai(db);
    ok = ok && db.exec_cai("insert or replace into main.mx_meta (key, value) select key, value from built.mx_meta where key like 'xp\\_%' escape '\\'");
    ok = ok && tx.commit_cai();
    if (!ok)
      fail_cai(fmt::format("cannot save the built data: {} (the old data is kept)", db.last_error_cai()));
  }
  db.exec_cai("DETACH DATABASE built");
  return ok;
}

} // namespace mx::db
