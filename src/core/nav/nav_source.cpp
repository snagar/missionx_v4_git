// =====================================================================================
// core/nav/nav_source.cpp
// Developer: Snagar.Dev
//
// Role:
//   The navigation data sources (see nav_source.hpp).
// =====================================================================================

#include "core/nav/nav_source.hpp"

#include <cctype>
#include <fstream>
#include <system_error>

namespace mx::nav
{

namespace fs = std::filesystem;

namespace
{

// the 4 digits after "marker" in "line" ("" = none)
std::string four_digits_after_cai(const std::string& line, const std::string& marker)
{
  const auto at = line.find(marker);
  if (at == std::string::npos)
    return {};
  std::size_t i = at + marker.size();
  while (i < line.size() && (line[i] == ' ' || line[i] == ':' || line[i] == '\t'))
    ++i;
  std::string out;
  while (i < line.size() && std::isdigit(static_cast<unsigned char>(line[i])) && out.size() < 4)
    out.push_back(line[i++]);
  return out.size() == 4 ? out : std::string{};
}

} // namespace

std::string nav_source_info::label_cai() const
{
  std::string s = source == nav_source::custom ? "Custom Data" : "X-Plane data";
  if (!cycle.empty())
    s += ", AIRAC " + cycle;
  return s;
}

fs::path nav_folder_cai(const fs::path& xplane_root, nav_source source)
{
  return source == nav_source::custom ? xplane_root / "Custom Data" : xplane_root / "Resources" / "default data";
}

nav_source_info nav_source_info_cai(const fs::path& xplane_root, nav_source source)
{
  nav_source_info i;
  i.source = source;
  i.folder = nav_folder_cai(xplane_root, source);
  std::error_code ec;
  i.available = fs::is_directory(i.folder / "CIFP", ec);
  if (i.available)
    i.cycle = read_cycle_cai(i.folder);
  return i;
}

nav_source_info pick_nav_source_cai(const fs::path& xplane_root, nav_source wanted)
{
  auto i = nav_source_info_cai(xplane_root, wanted);
  if (i.available)
    return i;
  auto other = nav_source_info_cai(xplane_root, wanted == nav_source::custom ? nav_source::xplane : nav_source::custom);
  if (!other.available)
    return i;   // neither: the wanted one, not available
  other.fallback = true;
  return other;
}

nav_source nav_source_from_text_cai(const std::string& text)
{
  return text == "xplane" ? nav_source::xplane : nav_source::custom;
}

const char* nav_source_text_cai(nav_source source)
{
  return source == nav_source::xplane ? "xplane" : "custom";
}

std::string read_cycle_cai(const fs::path& folder)
{
  {
    std::ifstream in(folder / "cycle_info.txt");
    std::string   line;
    while (in && std::getline(in, line))
      if (auto c = four_digits_after_cai(line, "AIRAC cycle"); !c.empty())
        return c;
  }
  for (const char* name : { "earth_fix.dat", "earth_nav.dat" })
  {
    std::ifstream in(folder / name);
    std::string   line;
    for (int n = 0; n < 3 && in && std::getline(in, line); ++n)
      if (auto c = four_digits_after_cai(line, "data cycle"); !c.empty())
        return c;
  }
  return {};
}

} // namespace mx::nav
