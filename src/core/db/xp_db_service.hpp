#pragma once
// =====================================================================================
// core/db/xp_db_service.hpp
// Developer: Snagar.Dev
//
// Role:
//   Keeps the X-Plane data in the Mission-X database up to date (step DB1b). One worker
//   thread; the main thread only starts it and reads its progress (never waits, except
//   when the plugin stops: then the build is stopped and the thread joined).
//
// The database file: <plugin folder>/db/xp_airports.db (as v3: inside the plugin folder; X-Plane data only, build 39).
//
// check_and_build_cai(force):
//   1. The fingerprint of the source files (xp_sources) is compared with the one in
//      mx_meta. Same, and the xp_ tables are there: done, nothing read.
//   2. Otherwise the data is built into "<db>.building" (a separate file: a crash or a
//      stop never leaves the real database half built).
//   3. Swap: in ONE transaction on the real database, the xp_ tables are dropped and
//      created again, and filled from the built file (ATTACH ... insert ... select).
//      Other table groups (stats_, saves_ later) are never touched. Readers keep the old
//      data until the commit (WAL journal).
//   4. The built file is deleted.
//
// Progress (snapshot_cai): stage, file n of m and its pack, airports, duplicates,
// ILS/LOC, navaids, seconds. After a build, or at start when nothing changed: the counts
// and build date from mx_meta.
// =====================================================================================

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>

#include "core/db/xp_data_writer.hpp"

namespace mx::db
{

inline constexpr const char* k_db_folder    = "db";
inline constexpr const char* k_db_file_name     = "xp_airports.db";   // build 39: X-Plane data only, as in v3
inline constexpr const char* k_old_db_file_name = "missionx.db";      // builds 27-38: removed on the first start

enum class build_stage
{
  idle,              // not started
  checking,          // comparing the fingerprint
  reading_airports,
  reading_navaids,
  indexing,
  swapping,
  ready,             // the data is there (built now or earlier)
  failed,
  stopped,
};

const char* build_stage_text_cai(build_stage stage);

struct db_status
{
  build_stage   stage{ build_stage::idle };
  bool          busy{ false };          // the worker is running
  bool          built_now{ false };     // ready after a build in this session (not "up to date")
  int           files_done{ 0 };
  int           files_total{ 0 };
  std::string   current_pack;
  std::uint64_t airports{ 0 };
  std::uint64_t duplicates{ 0 };
  std::uint64_t ils{ 0 };
  std::uint64_t navaids{ 0 };
  double        seconds{ 0.0 };         // the running build, or the last one
  std::string   built_utc;              // ready: when the data was built
  std::string   error;                  // failed: why
};

class xp_db_service_cai
{
public:
  // xp_major: 11 or 12.
  xp_db_service_cai(std::filesystem::path db_file, std::filesystem::path xplane_root, int xp_major);
  ~xp_db_service_cai();
  xp_db_service_cai(const xp_db_service_cai&)            = delete;
  xp_db_service_cai& operator=(const xp_db_service_cai&) = delete;

  // Starts the worker unless it runs. force: build even when nothing changed (Rebuild).
  bool start_cai(bool force);
  // Asks a running build to stop and waits for the thread.
  void stop_cai();

  [[nodiscard]] db_status                    status_cai() const;
  [[nodiscard]] bool                         busy_cai() const { return m_busy.load(); }
  [[nodiscard]] const std::filesystem::path& db_file_cai() const { return m_db_file; }

  // build 51: the X-Plane folder it reads (the procedures read from it too)
  [[nodiscard]] const std::filesystem::path& xplane_root_cai() const { return m_xplane_root; }

private:
  void run_cai(bool force);
  bool build_cai(const std::vector<apt_source>& sources, const std::filesystem::path& nav_file, const std::string& fingerprint);
  bool swap_cai(const std::filesystem::path& built);
  void load_meta_counts_cai(database& db);
  void set_stage_cai(build_stage stage);
  void fail_cai(const std::string& error);

  std::filesystem::path m_db_file;
  std::filesystem::path m_xplane_root;
  int                   m_xp_major{ 12 };

  std::thread       m_thread;
  std::atomic<bool> m_stop{ false };
  std::atomic<bool> m_busy{ false };

  xp_live_counters        m_live;
  std::atomic<int>        m_files_done{ 0 };
  std::atomic<int>        m_files_total{ 0 };
  std::atomic<build_stage> m_stage{ build_stage::idle };
  std::atomic<double>     m_seconds{ 0.0 };
  std::atomic<long long>  m_start_ms{ 0 };   // steady clock, while busy

  mutable std::mutex m_mutex;   // the strings below
  std::string        m_current_pack;
  std::string        m_built_utc;
  std::string        m_error;
  bool               m_built_now{ false };
};

} // namespace mx::db
