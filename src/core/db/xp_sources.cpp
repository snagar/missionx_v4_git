// =====================================================================================
// core/db/xp_sources.cpp
// Developer: Snagar.Dev
//
// Role:
//   The database's source files and their fingerprint (see xp_sources.hpp).
// =====================================================================================

#include "core/db/xp_sources.hpp"

#include <cstdint>
#include <fstream>
#include <sstream>
#include <system_error>

#include <fmt/format.h>

#include "core/db/text_lines.hpp"
#include "core/db/xp_schema.hpp"
#include "core/log/log.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::db
{

namespace fs = std::filesystem;

namespace
{

std::string_view trim_cai(std::string_view s)
{
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t'))
    s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '/' || s.back() == '\\'))
    s.remove_suffix(1);
  return s;
}

// FNV-1a, 64 bit: enough to notice a change; not for security.
void hash_add_cai(std::uint64_t& h, std::string_view text)
{
  for (const char c : text)
  {
    h ^= static_cast<unsigned char>(c);
    h *= 1099511628211ull;
  }
  h ^= 0xFFu;   // a separator, so "ab"+"c" differs from "a"+"bc"
  h *= 1099511628211ull;
}

void hash_file_cai(std::uint64_t& h, const fs::path& file)
{
  std::error_code ec;
  const auto      size  = fs::file_size(file, ec);
  const auto      when  = fs::last_write_time(file, ec);
  const auto      ticks = ec ? 0 : static_cast<long long>(when.time_since_epoch().count());
  hash_add_cai(h, mx::util::to_utf8_cai(file));
  hash_add_cai(h, fmt::format("{}:{}", ec ? 0 : size, ticks));
}

} // namespace

fs::path xp12_global_apt_dat_cai(const fs::path& xplane_root)
{
  return xplane_root / "Global Scenery" / "Global Airports" / "Earth nav data" / "apt.dat";
}

fs::path xp11_default_apt_dat_cai(const fs::path& xplane_root)
{
  return xplane_root / "Resources" / "default scenery" / "default apt dat" / "Earth nav data" / "apt.dat";
}

std::vector<std::string> scenery_pack_lines_cai(std::string_view ini_text)
{
  std::vector<std::string> packs;
  for_each_line_cai(ini_text, [&](std::string_view line) {
    line = trim_cai(line);
    constexpr std::string_view k_tag = "SCENERY_PACK ";   // "SCENERY_PACK_DISABLED" does not match (no space)
    if (line.substr(0, k_tag.size()) != k_tag)
      return true;
    const auto path = trim_cai(line.substr(k_tag.size()));
    packs.emplace_back(path == k_global_airports_tag ? std::string() : std::string(path));
    return true;
  });
  return packs;
}

std::vector<apt_source> apt_sources_cai(const fs::path& xplane_root, int xp_major)
{
  std::vector<apt_source> out;
  std::error_code         ec;
  bool                    global_added = false;

  const auto add_global = [&] {
    const auto file = xp_major >= 12 ? xp12_global_apt_dat_cai(xplane_root) : xp11_default_apt_dat_cai(xplane_root);
    if (fs::is_regular_file(file, ec))
      out.push_back({ file, xp_major >= 12 ? "Global Airports" : "Default apt dat", false });
    else
      LOG_WARN("database: the global apt.dat was not found: {}", mx::util::to_utf8_cai(file));
    global_added = true;
  };

  const fs::path ini = xplane_root / "Custom Scenery" / "scenery_packs.ini";
  std::ifstream  in(ini, std::ios::binary);
  if (in)
  {
    std::stringstream text;
    text << in.rdbuf();
    for (const auto& line : scenery_pack_lines_cai(text.str()))
    {
      if (line.empty())
      {
        if (xp_major >= 12 && !global_added)
          add_global();
        continue;
      }
      fs::path pack = mx::util::from_utf8_cai(line);
      if (pack.is_relative())
        pack = xplane_root / pack;
      const fs::path apt = pack / "Earth nav data" / "apt.dat";
      if (fs::is_regular_file(apt, ec))
        out.push_back({ apt, mx::util::to_utf8_cai(pack.filename()), true });
    }
  }
  else
    LOG_WARN("database: no scenery_packs.ini at {}; only the global airports are read", mx::util::to_utf8_cai(ini));

  if (!global_added)
    add_global();
  return out;
}

std::string sources_fingerprint_cai(const std::vector<apt_source>& apt, const fs::path& nav_file, int xp_major)
{
  std::uint64_t h = 14695981039346656037ull;
  hash_add_cai(h, fmt::format("schema {} xp {}", k_xp_schema_version, xp_major));
  for (const auto& s : apt)
    hash_file_cai(h, s.file);
  hash_file_cai(h, nav_file);
  return fmt::format("{:016x}", h);
}

} // namespace mx::db
