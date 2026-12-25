#pragma once
// =====================================================================================
// core/db/sqlite_db.hpp
// Developer: Snagar.Dev
//
// Role:
//   A small C++ wrapper over SQLite (step DB1a). One "database" is one connection; use it
//   from one thread at a time. Threads that read at the same time each open their own
//   connection to the same file.
//
//   Every connection gets v3's Mission-X SQL functions (mx_calc_distance, mx_bearing,
//   mx_get_center_between_2_points, ... : see sql_functions.hpp).
//
// Classes:
//   database     - open_cai(), close_cai(), exec_cai(), prepare_cai(), last_error_cai()
//   statement    - bind_*_cai() (1-based), step_cai(), reset_cai(), column_*_cai() (0-based)
//   transaction  - BEGIN on construction, ROLLBACK on destruction unless commit_cai()
// =====================================================================================

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

struct sqlite3;
struct sqlite3_stmt;

namespace mx::db
{

inline constexpr double k_sql_radius_nm = 3440.065;   // earth radius in nautical miles, for mx_calc_distance
inline constexpr int    k_busy_timeout_ms = 5000;     // a reader waits this long for a writer

enum class open_mode
{
  read_write_create,
  read_write,
  read_only,
};

enum class step_result
{
  row,     // a row is ready: read it with column_*_cai()
  done,    // no more rows / the statement finished
  error,
};

class statement
{
public:
  statement() = default;
  ~statement();
  statement(const statement&)            = delete;
  statement& operator=(const statement&) = delete;
  statement(statement&& other) noexcept;
  statement& operator=(statement&& other) noexcept;

  [[nodiscard]] bool valid_cai() const { return m_stmt != nullptr; }

  // Binding (index from 1, as SQLite). Text is copied.
  statement& bind_int_cai(int idx, std::int64_t value);
  statement& bind_double_cai(int idx, double value);
  statement& bind_text_cai(int idx, std::string_view value);
  statement& bind_text_or_null_cai(int idx, std::string_view value);   // empty -> NULL
  statement& bind_null_cai(int idx);

  step_result step_cai();
  bool        exec_cai();   // step until done; false on error. Resets the statement after.
  void        reset_cai();  // ready for the next bind/step (bindings are cleared too)

  // Reading (index from 0).
  [[nodiscard]] int          column_count_cai() const;
  // build 83: a column's name (its alias), and the index of a name (-1 = none; case is ignored)
  [[nodiscard]] std::string  column_name_cai(int col) const;
  [[nodiscard]] int          column_index_cai(std::string_view name) const;
  [[nodiscard]] bool         column_is_null_cai(int col) const;
  [[nodiscard]] std::int64_t column_int_cai(int col) const;
  [[nodiscard]] double       column_double_cai(int col) const;
  [[nodiscard]] std::string  column_text_cai(int col) const;
  [[nodiscard]] std::string  column_blob_cai(int col) const;   // the bytes as stored

private:
  friend class database;
  explicit statement(sqlite3_stmt* stmt) : m_stmt(stmt) {}
  sqlite3_stmt* m_stmt{ nullptr };
};

class database
{
public:
  database() = default;
  ~database();
  database(const database&)            = delete;
  database& operator=(const database&) = delete;

  // ":memory:" opens an in-memory database (tests).
  bool open_cai(const std::filesystem::path& file, open_mode mode = open_mode::read_write_create);
  void close_cai();
  [[nodiscard]] bool is_open_cai() const { return m_db != nullptr; }

  bool      exec_cai(std::string_view sql);       // one or more statements, no rows
  statement prepare_cai(std::string_view sql);    // invalid statement on error (see last_error_cai)

  // The first column of the first row, if any (counts, checks).
  std::optional<std::int64_t> query_int_cai(std::string_view sql);
  std::optional<std::string>  query_text_cai(std::string_view sql);

  [[nodiscard]] bool               table_exists_cai(std::string_view name);
  [[nodiscard]] std::int64_t       changes_cai() const;
  [[nodiscard]] const std::string& last_error_cai() const { return m_last_error; }
  [[nodiscard]] sqlite3*           handle_cai() const { return m_db; }

private:
  void remember_error_cai(std::string_view where);
  sqlite3*    m_db{ nullptr };
  std::string m_last_error;
};

class transaction
{
public:
  explicit transaction(database& db);
  ~transaction();
  transaction(const transaction&)            = delete;
  transaction& operator=(const transaction&) = delete;

  bool commit_cai();
  [[nodiscard]] bool active_cai() const { return m_active; }

private:
  database& m_db;
  bool      m_active{ false };
};

// Pure maths behind the SQL functions (also used by the C++ code).
double sql_distance_cai(double lat1, double lon1, double lat2, double lon2, double radius);
double sql_bearing_cai(double lat1, double lon1, double lat2, double lon2);

// True when this SQLite build has the R-tree module (SQLITE_ENABLE_RTREE).
bool rtree_available_cai();

} // namespace mx::db
