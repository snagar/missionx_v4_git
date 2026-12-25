#pragma once
// =====================================================================================
// core/generate/place_source.hpp
// Developer: Snagar.Dev
//
// Role:
//   build 82: where places come from. One small interface, several sources:
//     db_place_source_cai     - the X-Plane database (airports, heliports, helipads, oil rigs)
//     fixed_place_source_cai  - a fixed list (tests, the test app, later a user's own list)
//     (build 83: Overpass on the web, the local OSM database in {plugin}/db/osm)
//   A source is called on a worker thread. It returns every candidate it has in the ring;
//   place_pick chooses one. It says what it asked (for the log) and how long it took.
//
// Functions:
//   place_source_cai::name_cai(), serves_cai(), find_cai()
//   db_place_source_cai(db file) / db_place_source_cai(open database, tests)
//   fixed_place_source_cai(name, places)
// =====================================================================================

#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "core/db/sqlite_db.hpp"
#include "core/generate/place.hpp"

namespace mx::generate
{

// True when the work should stop now (the pilot pressed Cancel, the plugin is stopping).
using cancel_check = std::function<bool()>;

struct source_result
{
  std::vector<place> places;
  std::string        asked;            // what was asked, as text (an SQL condition, an Overpass query ...)
  std::string        error;            // "" = the source answered (maybe with no places)
  double             elapsed_ms{ 0.0 };
  bool               cancelled{ false };
};

class place_source_cai
{
public:
  virtual ~place_source_cai() = default;
  [[nodiscard]] virtual std::string name_cai() const                       = 0;
  [[nodiscard]] virtual bool        serves_cai(place_kind kind) const        = 0;
  virtual source_result             find_cai(const place_query& query, const cancel_check& cancel) = 0;
};

// The X-Plane database built by xp_db_service (or an open one in the tests).
class db_place_source_cai final : public place_source_cai
{
public:
  explicit db_place_source_cai(std::filesystem::path db_file);
  explicit db_place_source_cai(db::database* open_db);   // tests: a connection someone else owns

  [[nodiscard]] std::string name_cai() const override { return "X-Plane database"; }
  [[nodiscard]] bool        serves_cai(place_kind kind) const override;
  source_result             find_cai(const place_query& query, const cancel_check& cancel) override;

private:
  std::filesystem::path m_db_file;
  db::database*         m_open_db{ nullptr };
  std::mutex            m_mutex;   // one find at a time per source
};

// A fixed list of places; serves the kinds that are in it.
class fixed_place_source_cai final : public place_source_cai
{
public:
  fixed_place_source_cai(std::string name, std::vector<place> places);

  [[nodiscard]] std::string name_cai() const override { return m_name; }
  [[nodiscard]] bool        serves_cai(place_kind kind) const override;
  source_result             find_cai(const place_query& query, const cancel_check& cancel) override;

  // tests: how many times find_cai ran, and a pause in each (to test Cancel)
  [[nodiscard]] int calls_cai() const { return m_calls.load(); }
  void              set_delay_ms_cai(int delay_ms) { m_delay_ms = delay_ms; }

private:
  std::string        m_name;
  std::vector<place> m_places;
  std::atomic<int>   m_calls{ 0 };
  int                m_delay_ms{ 0 };
};

using place_sources = std::vector<std::shared_ptr<place_source_cai>>;

} // namespace mx::generate
