#pragma once
// =====================================================================================
// core/map/world_data.hpp
// Developer: Snagar.Dev
//
// Role:
//   The world map's lines (step M1a-1): coastlines, country borders and lakes at three
//   detail levels, read from assets/world/world.bin (made once by tools/world_convert from
//   Natural Earth, public domain).
//
// world.bin (little endian):
//   "MXWORLD1"  u32 version (k_world_file_version)  u32 level count
//   per level:  u8 level (0 = 1:110m, 1 = 1:50m, 2 = 1:10m)  u32 layer count
//   per layer:  u8 kind (world_layer_kind)  u32 line count  u32 point count
//               per line: f32 min_lon, min_lat, max_lon, max_lat  u32 point count
//               then all points: f32 lon, f32 lat
//
// Classes / functions:
//   world_data                  - everything in memory, ready to draw
//   read_world_file_cai()       - file -> world_data (false + error text on a bad file)
//   write_world_file_cai()      - world_data -> file (used by the converter)
//   world_data_loader_cai       - reads the file on a worker thread; data_cai() is null
//                                 until it is ready
// =====================================================================================

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace mx::map
{

inline constexpr std::uint32_t k_world_file_version = 1;
inline constexpr int           k_world_levels       = 3;   // 110m, 50m, 10m

enum class world_layer_kind : std::uint8_t
{
  coastline = 0,
  border    = 1,   // country borders on land
  lake      = 2,
};
inline constexpr int k_world_layer_kinds = 3;

struct world_line
{
  float         min_lon{ 0 }, min_lat{ 0 }, max_lon{ 0 }, max_lat{ 0 };
  std::uint32_t first{ 0 };   // index of its first point in world_layer::points
  std::uint32_t count{ 0 };
};

struct world_layer
{
  world_layer_kind        kind{ world_layer_kind::coastline };
  std::vector<world_line> lines;
  std::vector<float>      points;   // lon, lat, lon, lat, ...

  void add_line_cai(const std::vector<float>& lon_lat);   // computes the box
};

struct world_level
{
  bool                     present{ false };
  std::vector<world_layer> layers;
  [[nodiscard]] std::size_t point_count_cai() const;
};

struct world_data
{
  std::array<world_level, k_world_levels> levels;
  [[nodiscard]] bool has_any_cai() const;
};

bool read_world_file_cai(const std::filesystem::path& file, world_data& out, std::string& error);
bool write_world_file_cai(const std::filesystem::path& file, const world_data& data, std::string& error);

class world_data_loader_cai
{
public:
  ~world_data_loader_cai();
  // Starts reading (once). Later calls do nothing.
  void start_cai(const std::filesystem::path& file);
  // Null until loaded (or when it failed: see error_cai()).
  [[nodiscard]] std::shared_ptr<const world_data> data_cai() const;
  [[nodiscard]] bool                              busy_cai() const { return m_busy.load(); }
  [[nodiscard]] std::string                       error_cai() const;
  [[nodiscard]] const std::filesystem::path&      file_cai() const { return m_file; }

private:
  std::filesystem::path             m_file;
  std::thread                       m_thread;
  std::atomic<bool>                 m_busy{ false };
  bool                              m_started{ false };
  mutable std::mutex                m_mutex;
  std::shared_ptr<const world_data> m_data;
  std::string                       m_error;
};

} // namespace mx::map
