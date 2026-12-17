// =====================================================================================
// core/map/world_data.cpp
// Developer: Snagar.Dev
//
// Role:
//   world.bin reading and writing, and the worker-thread loader (see world_data.hpp).
// =====================================================================================

#include "core/map/world_data.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>

#include <fmt/format.h>

#include "core/log/log.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::map
{

namespace
{

constexpr char        k_magic[8]          = { 'M', 'X', 'W', 'O', 'R', 'L', 'D', '1' };
constexpr std::size_t k_max_world_points = 50'000'000;   // a sanity limit against a corrupt count

// Little-endian helpers (the file is little endian on every platform).
void put_u32_cai(std::string& out, std::uint32_t v)
{
  for (int i = 0; i < 4; ++i)
    out += static_cast<char>((v >> (8 * i)) & 0xFF);
}

void put_f32_cai(std::string& out, float f)
{
  std::uint32_t v = 0;
  std::memcpy(&v, &f, 4);
  put_u32_cai(out, v);
}

class byte_reader
{
public:
  byte_reader(const std::string& data) : m_data(data) {}
  bool u8_cai(std::uint8_t& v)
  {
    if (m_pos + 1 > m_data.size())
      return false;
    v = static_cast<std::uint8_t>(m_data[m_pos++]);
    return true;
  }
  bool u32_cai(std::uint32_t& v)
  {
    if (m_pos + 4 > m_data.size())
      return false;
    v = 0;
    for (int i = 0; i < 4; ++i)
      v |= static_cast<std::uint32_t>(static_cast<unsigned char>(m_data[m_pos + static_cast<std::size_t>(i)])) << (8 * i);
    m_pos += 4;
    return true;
  }
  bool f32_cai(float& f)
  {
    std::uint32_t v = 0;
    if (!u32_cai(v))
      return false;
    std::memcpy(&f, &v, 4);
    return true;
  }
  bool bytes_cai(void* out, std::size_t n)
  {
    if (m_pos + n > m_data.size())
      return false;
    std::memcpy(out, m_data.data() + m_pos, n);
    m_pos += n;
    return true;
  }
  [[nodiscard]] std::size_t left_cai() const { return m_data.size() - m_pos; }

private:
  const std::string& m_data;
  std::size_t        m_pos{ 0 };
};

} // namespace

void world_layer::add_line_cai(const std::vector<float>& lon_lat)
{
  if (lon_lat.size() < 4)
    return;   // a line needs two points
  world_line l;
  l.first   = static_cast<std::uint32_t>(points.size() / 2);
  l.count   = static_cast<std::uint32_t>(lon_lat.size() / 2);
  l.min_lon = l.max_lon = lon_lat[0];
  l.min_lat = l.max_lat = lon_lat[1];
  for (std::size_t i = 0; i + 1 < lon_lat.size(); i += 2)
  {
    l.min_lon = std::min(l.min_lon, lon_lat[i]);
    l.max_lon = std::max(l.max_lon, lon_lat[i]);
    l.min_lat = std::min(l.min_lat, lon_lat[i + 1]);
    l.max_lat = std::max(l.max_lat, lon_lat[i + 1]);
  }
  points.insert(points.end(), lon_lat.begin(), lon_lat.end());
  lines.push_back(l);
}

std::size_t world_level::point_count_cai() const
{
  std::size_t n = 0;
  for (const auto& l : layers)
    n += l.points.size() / 2;
  return n;
}

bool world_data::has_any_cai() const
{
  return std::any_of(levels.begin(), levels.end(), [](const world_level& l) { return l.present; });
}

bool write_world_file_cai(const std::filesystem::path& file, const world_data& data, std::string& error)
{
  std::string out(k_magic, sizeof(k_magic));
  put_u32_cai(out, k_world_file_version);
  std::uint32_t present = 0;
  for (const auto& lv : data.levels)
    present += lv.present ? 1u : 0u;
  put_u32_cai(out, present);
  for (std::size_t li = 0; li < data.levels.size(); ++li)
  {
    const auto& lv = data.levels[li];
    if (!lv.present)
      continue;
    out += static_cast<char>(li);
    put_u32_cai(out, static_cast<std::uint32_t>(lv.layers.size()));
    for (const auto& layer : lv.layers)
    {
      out += static_cast<char>(layer.kind);
      put_u32_cai(out, static_cast<std::uint32_t>(layer.lines.size()));
      put_u32_cai(out, static_cast<std::uint32_t>(layer.points.size() / 2));
      for (const auto& l : layer.lines)
      {
        put_f32_cai(out, l.min_lon);
        put_f32_cai(out, l.min_lat);
        put_f32_cai(out, l.max_lon);
        put_f32_cai(out, l.max_lat);
        put_u32_cai(out, l.count);
      }
      for (const float f : layer.points)
        put_f32_cai(out, f);
    }
  }
  std::error_code ec;
  if (file.has_parent_path())
    std::filesystem::create_directories(file.parent_path(), ec);
  std::ofstream f(file, std::ios::binary | std::ios::trunc);
  if (!f || !f.write(out.data(), static_cast<std::streamsize>(out.size())))
  {
    error = fmt::format("cannot write {}", mx::util::to_utf8_cai(file));
    return false;
  }
  return true;
}

bool read_world_file_cai(const std::filesystem::path& file, world_data& out, std::string& error)
{
  out = world_data{};
  std::ifstream f(file, std::ios::binary);
  if (!f)
  {
    error = fmt::format("the world map file is missing: {}", mx::util::to_utf8_cai(file));
    return false;
  }
  const std::string data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  byte_reader       r(data);
  char              magic[8] = {};
  std::uint32_t     version = 0, level_count = 0;
  if (!r.bytes_cai(magic, 8) || std::memcmp(magic, k_magic, 8) != 0 || !r.u32_cai(version) || !r.u32_cai(level_count))
  {
    error = "not a Mission-X world map file";
    return false;
  }
  if (version != k_world_file_version)
  {
    error = fmt::format("world map file version {} (this plugin reads {}): convert it again", version, k_world_file_version);
    return false;
  }
  for (std::uint32_t i = 0; i < level_count; ++i)
  {
    std::uint8_t  li = 0;
    std::uint32_t layer_count = 0;
    if (!r.u8_cai(li) || li >= k_world_levels || !r.u32_cai(layer_count) || layer_count > 16)
    {
      error = "the world map file is damaged (level)";
      return false;
    }
    auto& lv   = out.levels[li];
    lv.present = true;
    for (std::uint32_t k = 0; k < layer_count; ++k)
    {
      std::uint8_t  kind = 0;
      std::uint32_t line_count = 0, point_count = 0;
      if (!r.u8_cai(kind) || kind >= k_world_layer_kinds || !r.u32_cai(line_count) || !r.u32_cai(point_count) ||
          point_count > k_max_world_points || static_cast<std::size_t>(line_count) * 20u > r.left_cai())
      {
        error = "the world map file is damaged (layer)";
        return false;
      }
      world_layer layer;
      layer.kind = static_cast<world_layer_kind>(kind);
      layer.lines.resize(line_count);
      std::uint32_t first = 0;
      for (auto& l : layer.lines)
      {
        if (!r.f32_cai(l.min_lon) || !r.f32_cai(l.min_lat) || !r.f32_cai(l.max_lon) || !r.f32_cai(l.max_lat) || !r.u32_cai(l.count))
        {
          error = "the world map file is damaged (line)";
          return false;
        }
        l.first = first;
        first += l.count;
      }
      if (first != point_count || static_cast<std::size_t>(point_count) * 8u > r.left_cai())
      {
        error = "the world map file is damaged (points)";
        return false;
      }
      layer.points.resize(static_cast<std::size_t>(point_count) * 2u);
      for (auto& p : layer.points)
        r.f32_cai(p);
      lv.layers.push_back(std::move(layer));
    }
  }
  return true;
}

// ---------------------------------------------------------------- loader

world_data_loader_cai::~world_data_loader_cai()
{
  if (m_thread.joinable())
    m_thread.join();   // reading a few MB: never long
}

void world_data_loader_cai::start_cai(const std::filesystem::path& file)
{
  if (m_started)
    return;
  m_started = true;
  m_file    = file;
  m_busy    = true;
  m_thread  = std::thread([this] {
    const auto start = std::chrono::steady_clock::now();
    auto       data  = std::make_shared<world_data>();
    std::string error;
    const bool ok = read_world_file_cai(m_file, *data, error);
    const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    {
      std::lock_guard lock(m_mutex);
      if (ok)
        m_data = std::move(data);
      else
        m_error = error;
    }
    if (ok)
      LOG_INFO("map: world map read in {:.0f} ms ({} / {} / {} points)", ms, m_data->levels[0].point_count_cai(),
               m_data->levels[1].point_count_cai(), m_data->levels[2].point_count_cai());
    else
      LOG_WARN("map: {}", error);
    m_busy = false;
  });
}

std::shared_ptr<const world_data> world_data_loader_cai::data_cai() const
{
  std::lock_guard lock(m_mutex);
  return m_data;
}

std::string world_data_loader_cai::error_cai() const
{
  std::lock_guard lock(m_mutex);
  return m_error;
}

} // namespace mx::map
