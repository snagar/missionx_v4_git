// =====================================================================================
// core/db/sqlite_db.cpp
// Developer: Snagar.Dev
//
// Role:
//   SQLite wrapper (see sqlite_db.hpp).
// =====================================================================================

#include "core/db/sqlite_db.hpp"

#include <cmath>
#include <utility>

#include <sqlite3.h>

#include "core/log/log.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::db
{

namespace
{

constexpr double k_deg_to_rad = 3.14159265358979323846 / 180.0;

void sql_fn_distance_cai(sqlite3_context* ctx, int argc, sqlite3_value** argv)
{
  if (argc != 5)
  {
    sqlite3_result_null(ctx);
    return;
  }
  for (int i = 0; i < 5; ++i)
  {
    if (sqlite3_value_type(argv[i]) == SQLITE_NULL)
    {
      sqlite3_result_null(ctx);
      return;
    }
  }
  sqlite3_result_double(ctx, sql_distance_cai(sqlite3_value_double(argv[0]), sqlite3_value_double(argv[1]), sqlite3_value_double(argv[2]),
                                              sqlite3_value_double(argv[3]), sqlite3_value_double(argv[4])));
}

void sql_fn_bearing_cai(sqlite3_context* ctx, int argc, sqlite3_value** argv)
{
  if (argc != 4)
  {
    sqlite3_result_null(ctx);
    return;
  }
  for (int i = 0; i < 4; ++i)
  {
    if (sqlite3_value_type(argv[i]) == SQLITE_NULL)
    {
      sqlite3_result_null(ctx);
      return;
    }
  }
  sqlite3_result_double(ctx, sql_bearing_cai(sqlite3_value_double(argv[0]), sqlite3_value_double(argv[1]), sqlite3_value_double(argv[2]),
                                             sqlite3_value_double(argv[3])));
}

} // namespace

double sql_distance_cai(double lat1, double lon1, double lat2, double lon2, double radius)
{
  const double p1   = lat1 * k_deg_to_rad;
  const double p2   = lat2 * k_deg_to_rad;
  const double dphi = (lat2 - lat1) * k_deg_to_rad;
  const double dl   = (lon2 - lon1) * k_deg_to_rad;
  const double a    = std::sin(dphi / 2) * std::sin(dphi / 2) + std::cos(p1) * std::cos(p2) * std::sin(dl / 2) * std::sin(dl / 2);
  return radius * 2.0 * std::atan2(std::sqrt(a), std::sqrt(1.0 - a));
}

double sql_bearing_cai(double lat1, double lon1, double lat2, double lon2)
{
  const double p1 = lat1 * k_deg_to_rad;
  const double p2 = lat2 * k_deg_to_rad;
  const double dl = (lon2 - lon1) * k_deg_to_rad;
  const double y  = std::sin(dl) * std::cos(p2);
  const double x  = std::cos(p1) * std::sin(p2) - std::sin(p1) * std::cos(p2) * std::cos(dl);
  double       b  = std::atan2(y, x) / k_deg_to_rad;
  if (b < 0.0)
    b += 360.0;
  return b;
}

bool rtree_available_cai()
{
  return sqlite3_compileoption_used("ENABLE_RTREE") == 1;
}

// ---------------------------------------------------------------- statement

statement::~statement()
{
  if (m_stmt)
    sqlite3_finalize(m_stmt);
}

statement::statement(statement&& other) noexcept : m_stmt(std::exchange(other.m_stmt, nullptr)) {}

statement& statement::operator=(statement&& other) noexcept
{
  if (this != &other)
  {
    if (m_stmt)
      sqlite3_finalize(m_stmt);
    m_stmt = std::exchange(other.m_stmt, nullptr);
  }
  return *this;
}

statement& statement::bind_int_cai(int idx, std::int64_t value)
{
  if (m_stmt)
    sqlite3_bind_int64(m_stmt, idx, static_cast<sqlite3_int64>(value));
  return *this;
}

statement& statement::bind_double_cai(int idx, double value)
{
  if (m_stmt)
    sqlite3_bind_double(m_stmt, idx, value);
  return *this;
}

statement& statement::bind_text_cai(int idx, std::string_view value)
{
  if (m_stmt)
    sqlite3_bind_text(m_stmt, idx, value.data(), static_cast<int>(value.size()), SQLITE_TRANSIENT);
  return *this;
}

statement& statement::bind_text_or_null_cai(int idx, std::string_view value)
{
  return value.empty() ? bind_null_cai(idx) : bind_text_cai(idx, value);
}

statement& statement::bind_null_cai(int idx)
{
  if (m_stmt)
    sqlite3_bind_null(m_stmt, idx);
  return *this;
}

step_result statement::step_cai()
{
  if (!m_stmt)
    return step_result::error;
  const int rc = sqlite3_step(m_stmt);
  if (rc == SQLITE_ROW)
    return step_result::row;
  if (rc == SQLITE_DONE)
    return step_result::done;
  LOG_WARN("database: step failed: {}", sqlite3_errmsg(sqlite3_db_handle(m_stmt)));
  return step_result::error;
}

bool statement::exec_cai()
{
  step_result r = step_cai();
  while (r == step_result::row)
    r = step_cai();
  reset_cai();
  return r == step_result::done;
}

void statement::reset_cai()
{
  if (m_stmt)
  {
    sqlite3_reset(m_stmt);
    sqlite3_clear_bindings(m_stmt);
  }
}

int statement::column_count_cai() const
{
  return m_stmt ? sqlite3_column_count(m_stmt) : 0;
}

bool statement::column_is_null_cai(int col) const
{
  return !m_stmt || sqlite3_column_type(m_stmt, col) == SQLITE_NULL;
}

std::int64_t statement::column_int_cai(int col) const
{
  return m_stmt ? static_cast<std::int64_t>(sqlite3_column_int64(m_stmt, col)) : 0;
}

double statement::column_double_cai(int col) const
{
  return m_stmt ? sqlite3_column_double(m_stmt, col) : 0.0;
}

std::string statement::column_text_cai(int col) const
{
  if (!m_stmt)
    return {};
  const auto* text = sqlite3_column_text(m_stmt, col);
  if (!text)
    return {};
  return std::string(reinterpret_cast<const char*>(text), static_cast<std::size_t>(sqlite3_column_bytes(m_stmt, col)));
}

// ---------------------------------------------------------------- database

database::~database()
{
  close_cai();
}

bool database::open_cai(const std::filesystem::path& file, open_mode mode)
{
  close_cai();
  int flags = SQLITE_OPEN_NOMUTEX;
  switch (mode)
  {
    case open_mode::read_write_create: flags |= SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE; break;
    case open_mode::read_write:        flags |= SQLITE_OPEN_READWRITE; break;
    case open_mode::read_only:         flags |= SQLITE_OPEN_READONLY; break;
  }
  const std::string name = file == ":memory:" ? std::string(":memory:") : mx::util::to_utf8_cai(file);
  const int         rc   = sqlite3_open_v2(name.c_str(), &m_db, flags, nullptr);
  if (rc != SQLITE_OK)
  {
    m_last_error = m_db ? sqlite3_errmsg(m_db) : "out of memory";
    LOG_ERROR("database: cannot open \"{}\": {}", name, m_last_error);
    if (m_db)
      sqlite3_close(m_db);
    m_db = nullptr;
    return false;
  }
  sqlite3_busy_timeout(m_db, k_busy_timeout_ms);
  sqlite3_create_function(m_db, "mx_calc_distance", 5, SQLITE_UTF8 | SQLITE_DETERMINISTIC, nullptr, &sql_fn_distance_cai, nullptr, nullptr);
  sqlite3_create_function(m_db, "mx_bearing", 4, SQLITE_UTF8 | SQLITE_DETERMINISTIC, nullptr, &sql_fn_bearing_cai, nullptr, nullptr);
  LOG_TRACE(database, "database: opened \"{}\"", name);
  return true;
}

void database::close_cai()
{
  if (m_db)
  {
    // sqlite3_close_v2 waits for any statement still alive (it closes when the last one is finalized).
    sqlite3_close_v2(m_db);
    m_db = nullptr;
  }
}

void database::remember_error_cai(std::string_view where)
{
  m_last_error = m_db ? sqlite3_errmsg(m_db) : "database is not open";
  LOG_WARN("database: {} failed: {}", where, m_last_error);
}

bool database::exec_cai(std::string_view sql)
{
  if (!m_db)
  {
    m_last_error = "database is not open";
    return false;
  }
  const std::string text(sql);
  char*             err = nullptr;
  if (sqlite3_exec(m_db, text.c_str(), nullptr, nullptr, &err) != SQLITE_OK)
  {
    m_last_error = err ? err : sqlite3_errmsg(m_db);
    sqlite3_free(err);
    LOG_WARN("database: exec failed: {} | {}", m_last_error, text.substr(0, 200));
    return false;
  }
  return true;
}

statement database::prepare_cai(std::string_view sql)
{
  if (!m_db)
  {
    m_last_error = "database is not open";
    return {};
  }
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(m_db, sql.data(), static_cast<int>(sql.size()), &stmt, nullptr) != SQLITE_OK)
  {
    remember_error_cai(fmt::format("prepare \"{}\"", sql.substr(0, 120)));
    return {};
  }
  return statement(stmt);
}

std::optional<std::int64_t> database::query_int_cai(std::string_view sql)
{
  statement st = prepare_cai(sql);
  if (st.valid_cai() && st.step_cai() == step_result::row && !st.column_is_null_cai(0))
    return st.column_int_cai(0);
  return std::nullopt;
}

std::optional<std::string> database::query_text_cai(std::string_view sql)
{
  statement st = prepare_cai(sql);
  if (st.valid_cai() && st.step_cai() == step_result::row && !st.column_is_null_cai(0))
    return st.column_text_cai(0);
  return std::nullopt;
}

bool database::table_exists_cai(std::string_view name)
{
  statement st = prepare_cai("select 1 from sqlite_master where type in ('table','view') and name = ?1");
  st.bind_text_cai(1, name);
  return st.valid_cai() && st.step_cai() == step_result::row;
}

std::int64_t database::changes_cai() const
{
  return m_db ? static_cast<std::int64_t>(sqlite3_changes(m_db)) : 0;
}

// ---------------------------------------------------------------- transaction

transaction::transaction(database& db) : m_db(db)
{
  m_active = m_db.exec_cai("BEGIN");
}

transaction::~transaction()
{
  if (m_active)
    m_db.exec_cai("ROLLBACK");
}

bool transaction::commit_cai()
{
  if (!m_active)
    return false;
  m_active = false;
  return m_db.exec_cai("COMMIT");
}

} // namespace mx::db
