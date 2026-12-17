#pragma once
// =====================================================================================
// core/map/world_convert.hpp
// Developer: Snagar.Dev
//
// Role:
//   Natural Earth GeoPackage -> world_data (step M1a-1). Used by tools/world_convert; the
//   plugin itself never reads the GeoPackage.
//
//   Tables are found by name in gpkg_contents (Natural Earth names), per level:
//     ne_<110m|50m|10m>_coastline                  -> coastline
//     ne_<..>_admin_0_boundary_lines_land          -> border
//     ne_<..>_lakes                                -> lake (polygon rings as lines)
//   The geometry column comes from gpkg_geometry_columns.
//
//   Geometry blob: GeoPackage header ("GP", version, flags, srs id, envelope by flags),
//   then standard WKB (LineString, Polygon, MultiLineString, MultiPolygon; Z/M ignored).
//
//   Lines are simplified (Douglas-Peucker) per level: k_simplify_deg.
//
// Functions:
//   gpkg_blob_to_lines_cai() - one geometry -> lines (lon,lat,lon,lat,...) (tested)
//   simplify_line_cai()      - Douglas-Peucker on lon/lat
//   convert_gpkg_cai()       - the whole file
// =====================================================================================

#include <array>
#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

#include "core/map/world_data.hpp"

namespace mx::map
{

// Douglas-Peucker tolerance in degrees per level (110m, 50m, 10m).
inline constexpr std::array<double, k_world_levels> k_simplify_deg = { 0.02, 0.005, 0.0008 };

bool               gpkg_blob_to_lines_cai(const unsigned char* data, std::size_t size, std::vector<std::vector<float>>& out_lines);
std::vector<float> simplify_line_cai(const std::vector<float>& lon_lat, double tolerance_deg);

struct convert_report
{
  std::vector<std::string> tables_used;      // "ne_110m_coastline -> level 0 coastline: 134 lines, 5 256 points"
  std::vector<std::string> tables_missing;   // names looked for and not found
  std::vector<std::string> tables_seen;      // every table in gpkg_contents (for a mismatch)
  std::size_t              bad_geometries{ 0 };
};

bool convert_gpkg_cai(const std::filesystem::path& gpkg, world_data& out, convert_report& report, std::string& error);

} // namespace mx::map
