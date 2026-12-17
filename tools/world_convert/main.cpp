// =====================================================================================
// tools/world_convert/main.cpp
// Developer: Snagar.Dev
//
// Role:
//   Makes assets/world/world.bin (the world map's lines) from the Natural Earth
//   GeoPackage (natural_earth_vector.gpkg, public domain; step M1a-1). Run once when the
//   map data should change; world.bin is committed and ships with the plugin.
//
//   missionx_world_convert <natural_earth_vector.gpkg> <world.bin>
// =====================================================================================

#include <chrono>
#include <cstdio>
#include <string>

#include "core/map/world_convert.hpp"
#include "core/util/utf8_path.hpp"

int main(int argc, char** argv)
{
  if (argc != 3)
  {
    std::printf("usage: missionx_world_convert <natural_earth_vector.gpkg> <world.bin>\n");
    return 2;
  }
  const auto in    = mx::util::from_utf8_cai(argv[1]);
  const auto out   = mx::util::from_utf8_cai(argv[2]);
  const auto start = std::chrono::steady_clock::now();

  mx::map::world_data     data;
  mx::map::convert_report report;
  std::string             error;
  const bool              ok = mx::map::convert_gpkg_cai(in, data, report, error);

  for (const auto& line : report.tables_used)
    std::printf("  used:    %s\n", line.c_str());
  for (const auto& line : report.tables_missing)
    std::printf("  missing: %s\n", line.c_str());
  if (!ok)
  {
    std::printf("error: %s\n", error.c_str());
    if (!report.tables_seen.empty())
    {
      std::printf("tables in the file:\n");
      for (const auto& t : report.tables_seen)
        std::printf("  %s\n", t.c_str());
    }
    return 1;
  }
  if (!mx::map::write_world_file_cai(out, data, error))
  {
    std::printf("error: %s\n", error.c_str());
    return 1;
  }
  std::error_code ec;
  const auto      size = std::filesystem::file_size(out, ec);
  const double    sec  = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  std::printf("wrote %s (%.1f MB) in %.1f s; points per level: %zu / %zu / %zu\n", mx::util::to_utf8_cai(out).c_str(),
              static_cast<double>(ec ? 0 : size) / (1024.0 * 1024.0), sec, data.levels[0].point_count_cai(), data.levels[1].point_count_cai(),
              data.levels[2].point_count_cai());
  return 0;
}
