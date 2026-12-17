// =====================================================================================
// tests/test_world.cpp
// Developer: Snagar.Dev
//
// Role:
//   Step M1a-1: GeoPackage geometry reading (header + WKB), line simplification, a whole
//   conversion from a small GeoPackage made here with the same tables as Natural Earth,
//   and world.bin writing / reading.
// =====================================================================================

#include <doctest/doctest.h>

#include <chrono>
#include <cstring>
#include <thread>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <fmt/format.h>

#include "core/db/sqlite_db.hpp"
#include "core/map/world_convert.hpp"
#include "core/map/world_data.hpp"

namespace fs = std::filesystem;
using namespace mx::map;

namespace
{

void put_u32_le(std::string& s, std::uint32_t v)
{
  for (int i = 0; i < 4; ++i)
    s += static_cast<char>((v >> (8 * i)) & 0xFF);
}

void put_f64_le(std::string& s, double d)
{
  std::uint64_t v = 0;
  std::memcpy(&v, &d, 8);
  for (int i = 0; i < 8; ++i)
    s += static_cast<char>((v >> (8 * i)) & 0xFF);
}

// GeoPackage header with a 2D envelope (flags: little endian, envelope kind 1)
std::string gpkg_header()
{
  std::string s = "GP";
  s += static_cast<char>(0);              // version
  s += static_cast<char>(0x01 | (1 << 1));   // little endian, envelope [minx, maxx, miny, maxy]
  put_u32_le(s, 4326);
  for (int i = 0; i < 4; ++i)
    put_f64_le(s, 0.0);
  return s;
}

std::string wkb_line(const std::vector<std::pair<double, double>>& pts, std::uint32_t type = 2)
{
  std::string s;
  s += static_cast<char>(1);
  put_u32_le(s, type);
  put_u32_le(s, static_cast<std::uint32_t>(pts.size()));
  for (const auto& [lon, lat] : pts)
  {
    put_f64_le(s, lon);
    put_f64_le(s, lat);
    if (type == 1002)
      put_f64_le(s, 99.0);   // Z
  }
  return s;
}

std::string hex(const std::string& bytes)
{
  std::string out;
  for (unsigned char c : bytes)
    out += fmt::format("{:02x}", c);
  return out;
}

} // namespace

TEST_CASE("world: GeoPackage blob -> lines (LineString, LineString Z, MultiLineString, Polygon)")
{
  std::vector<std::vector<float>> lines;
  std::string                     blob = gpkg_header() + wkb_line({ { 34.0, 32.0 }, { 34.5, 32.5 }, { 35.0, 32.0 } });
  REQUIRE(gpkg_blob_to_lines_cai(reinterpret_cast<const unsigned char*>(blob.data()), blob.size(), lines));
  REQUIRE(lines.size() == 1);
  REQUIRE(lines[0].size() == 6);
  CHECK(lines[0][0] == doctest::Approx(34.0f));
  CHECK(lines[0][1] == doctest::Approx(32.0f));

  lines.clear();
  blob = gpkg_header() + wkb_line({ { 1.0, 2.0 }, { 3.0, 4.0 } }, 1002);   // ISO Z
  REQUIRE(gpkg_blob_to_lines_cai(reinterpret_cast<const unsigned char*>(blob.data()), blob.size(), lines));
  REQUIRE(lines.size() == 1);
  CHECK(lines[0][2] == doctest::Approx(3.0f));
  CHECK(lines[0][3] == doctest::Approx(4.0f));

  lines.clear();
  std::string multi;
  multi += static_cast<char>(1);
  put_u32_le(multi, 5);
  put_u32_le(multi, 2);
  multi += wkb_line({ { 0, 0 }, { 1, 1 } }) + wkb_line({ { 2, 2 }, { 3, 3 }, { 4, 4 } });
  blob = gpkg_header() + multi;
  REQUIRE(gpkg_blob_to_lines_cai(reinterpret_cast<const unsigned char*>(blob.data()), blob.size(), lines));
  CHECK(lines.size() == 2);

  lines.clear();
  std::string poly;
  poly += static_cast<char>(1);
  put_u32_le(poly, 3);
  put_u32_le(poly, 1);   // one ring
  put_u32_le(poly, 4);
  for (auto [x, y] : std::vector<std::pair<double, double>>{ { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 0 } })
  {
    put_f64_le(poly, x);
    put_f64_le(poly, y);
  }
  blob = gpkg_header() + poly;
  REQUIRE(gpkg_blob_to_lines_cai(reinterpret_cast<const unsigned char*>(blob.data()), blob.size(), lines));
  REQUIRE(lines.size() == 1);
  CHECK(lines[0].size() == 8);

  const std::string bad = "XX123456";
  lines.clear();
  CHECK_FALSE(gpkg_blob_to_lines_cai(reinterpret_cast<const unsigned char*>(bad.data()), bad.size(), lines));
  std::string cut = gpkg_header() + wkb_line({ { 0, 0 }, { 1, 1 } });
  cut.resize(cut.size() - 5);
  CHECK_FALSE(gpkg_blob_to_lines_cai(reinterpret_cast<const unsigned char*>(cut.data()), cut.size(), lines));
}

TEST_CASE("world: simplification keeps the ends and the shape")
{
  std::vector<float> line;
  for (int i = 0; i <= 100; ++i)
  {
    line.push_back(static_cast<float>(i) * 0.01f);                          // along
    line.push_back(i == 50 ? 0.5f : static_cast<float>(i % 2) * 0.0001f);   // tiny zigzag + one spike
  }
  const auto s = simplify_line_cai(line, 0.01);
  REQUIRE(s.size() >= 6);
  CHECK(s.size() < 20);
  CHECK(s.front() == doctest::Approx(0.0f));
  CHECK(s[s.size() - 2] == doctest::Approx(1.0f));
  bool spike = false;
  for (std::size_t i = 1; i < s.size(); i += 2)
    spike = spike || s[i] == doctest::Approx(0.5f);
  CHECK(spike);
}

TEST_CASE("world: convert a small GeoPackage, write and read world.bin")
{
  const fs::path gpkg = fs::temp_directory_path() / "mx_test_ne.gpkg";
  const fs::path bin  = fs::temp_directory_path() / "mx_test_world" / "world.bin";
  fs::remove(gpkg);
  fs::remove_all(bin.parent_path());
  {
    mx::db::database db;
    REQUIRE(db.open_cai(gpkg));
    REQUIRE(db.exec_cai("create table gpkg_contents (table_name text primary key, data_type text);"
                        "create table gpkg_geometry_columns (table_name text, column_name text);"
                        "create table ne_110m_coastline (fid integer primary key, geom blob);"
                        "create table ne_110m_admin_0_boundary_lines_land (fid integer primary key, shape blob);"
                        "create table ne_10m_lakes (fid integer primary key, geom blob);"
                        "insert into gpkg_contents values ('ne_110m_coastline', 'features'), ('ne_110m_admin_0_boundary_lines_land', 'features'),"
                        " ('ne_10m_lakes', 'features'), ('ne_110m_rivers', 'features');"
                        "insert into gpkg_geometry_columns values ('ne_110m_coastline', 'geom'), ('ne_110m_admin_0_boundary_lines_land', 'shape'),"
                        " ('ne_10m_lakes', 'geom');"));
    REQUIRE(db.exec_cai("insert into ne_110m_coastline (geom) values (x'" + hex(gpkg_header() + wkb_line({ { 34, 31 }, { 34.5, 32 }, { 35, 33 } })) + "')"));
    REQUIRE(db.exec_cai("insert into ne_110m_coastline (geom) values (x'" + hex(gpkg_header() + wkb_line({ { 179, 10 }, { 180, 10 } })) + "')"));
    REQUIRE(db.exec_cai("insert into ne_110m_coastline (geom) values (x'00')"));   // a bad one: skipped
    REQUIRE(db.exec_cai("insert into ne_110m_admin_0_boundary_lines_land (shape) values (x'" + hex(gpkg_header() + wkb_line({ { 35, 31 }, { 35, 33 } })) + "')"));
    REQUIRE(db.exec_cai("insert into ne_10m_lakes (geom) values (x'" + hex(gpkg_header() + wkb_line({ { 35.5, 32.7 }, { 35.6, 32.8 } })) + "')"));
  }

  world_data     data;
  convert_report report;
  std::string    error;
  REQUIRE(convert_gpkg_cai(gpkg, data, report, error));
  CHECK(report.bad_geometries == 1);
  CHECK(report.tables_used.size() == 3);
  CHECK(report.tables_missing.size() == 6);   // 50m: 3, 10m coastline + borders, 110m lakes
  CHECK(data.levels[0].present);
  CHECK_FALSE(data.levels[1].present);
  CHECK(data.levels[2].present);
  REQUIRE(data.levels[0].layers.size() == 2);
  CHECK(data.levels[0].layers[0].lines.size() == 2);
  CHECK(data.levels[0].layers[1].kind == world_layer_kind::border);
  CHECK(data.levels[0].layers[0].lines[0].min_lat == doctest::Approx(31.0f));
  CHECK(data.levels[0].layers[0].lines[0].max_lon == doctest::Approx(35.0f));

  REQUIRE(write_world_file_cai(bin, data, error));
  world_data back;
  REQUIRE(read_world_file_cai(bin, back, error));
  CHECK(back.levels[0].point_count_cai() == data.levels[0].point_count_cai());
  CHECK(back.levels[2].present);
  CHECK(back.levels[2].layers[0].kind == world_layer_kind::lake);
  CHECK(back.levels[0].layers[0].points == data.levels[0].layers[0].points);
  CHECK(back.levels[0].layers[0].lines[1].first == 2);   // the first line was straight: simplified to 2 points

  // a damaged file is refused, not read
  {
    std::ofstream f(bin, std::ios::binary | std::ios::trunc);
    f << "MXWORLD1garbage";
  }
  CHECK_FALSE(read_world_file_cai(bin, back, error));
  CHECK_FALSE(read_world_file_cai(bin.parent_path() / "none.bin", back, error));
  CHECK(error.find("missing") != std::string::npos);

  // not a GeoPackage
  mx::db::database plain;
  const fs::path   other = fs::temp_directory_path() / "mx_test_plain.sqlite";
  fs::remove(other);
  REQUIRE(plain.open_cai(other));
  plain.close_cai();
  CHECK_FALSE(convert_gpkg_cai(other, data, report, error));

  fs::remove(gpkg);
  fs::remove(other);
  fs::remove_all(bin.parent_path());
}

TEST_CASE("world: the loader reads on its thread")
{
  const fs::path bin = fs::temp_directory_path() / "mx_test_world2" / "world.bin";
  world_data     data;
  data.levels[0].present = true;
  world_layer layer;
  layer.add_line_cai({ 0.f, 0.f, 1.f, 1.f });
  data.levels[0].layers.push_back(layer);
  std::string error;
  REQUIRE(write_world_file_cai(bin, data, error));
  world_data_loader_cai loader;
  loader.start_cai(bin);
  for (int i = 0; i < 500 && loader.busy_cai(); ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  const auto got = loader.data_cai();
  REQUIRE(got != nullptr);
  CHECK(got->levels[0].layers[0].lines.size() == 1);
  fs::remove_all(bin.parent_path());
}
