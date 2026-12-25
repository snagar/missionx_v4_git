#pragma once
// =====================================================================================
// core/generate/osm_db_source.hpp
// Developer: Snagar.Dev
//
// Role:
//   build 83: places from the local OSM databases (v3's "OSM v2" files, built by v3's
//   build_db.py) in {plugin}/db/osm. Every regular file there is tried, in name order; a
//   file that is not an OSM v2 database (the structure check) or does not cover the area
//   (its "bounds" rows) is skipped. Serves:
//     hospital  - the "places" table, kind "hospital", nearest first
//     osm_spot  - a point on a road ("ways") or a trail ("trails"), seeded
//   The SQL comes from query_texts (osmdb_*): each query is logged in full with its values.
//
// Functions:
//   osm_db_source_cai(folder), osm_files_cai(), find_cai()
// =====================================================================================

#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

#include "core/generate/place_source.hpp"

namespace mx::generate
{

inline constexpr int    k_osmdb_rows_per_query = 40;    // roads (and trails) read per file for one search
inline constexpr int    k_osmdb_place_rows     = 200;   // hospitals read per file, nearest first
inline constexpr double k_osmdb_box_margin     = 1.05;  // the search box a little larger than the ring

class osm_db_source_cai final : public place_source_cai
{
public:
  explicit osm_db_source_cai(std::filesystem::path folder);

  [[nodiscard]] std::string name_cai() const override { return "local OSM database"; }
  [[nodiscard]] bool        serves_cai(place_kind kind) const override;
  source_result             find_cai(const place_query& query, const cancel_check& cancel) override;

  // the files that will be tried (regular files, by name)
  [[nodiscard]] std::vector<std::filesystem::path> osm_files_cai() const;

private:
  std::filesystem::path m_folder;
  std::mutex            m_mutex;
};

} // namespace mx::generate
