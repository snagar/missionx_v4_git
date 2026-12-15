// =====================================================================================
// core/objects/object_library.cpp
// Developer: Snagar.Dev
//
// Role:
//   Scenery packs, library.txt exports, .obj scans and the cache (see object_library.hpp).
//
// scenery_packs.ini lines used:
//   SCENERY_PACK Custom Scenery/<folder>/
//   SCENERY_PACK_DISABLED Custom Scenery/<folder>/
//   (a path may also be absolute; "*GLOBAL_AIRPORTS*" and other "*...*" entries are skipped)
//
// library.txt lines used (others are ignored):
//   EXPORT          <virtual> <real>
//   EXPORT_EXTEND   <virtual> <real>
//   EXPORT_BACKUP   <virtual> <real>
//   EXPORT_RATIO    <ratio> <virtual> <real>
//   Only virtual names ending in ".obj". A real path may contain spaces: it is the rest
//   of the line.
// =====================================================================================

#include "core/objects/object_library.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <set>
#include <sstream>

#include <nlohmann/json.hpp>

#include "core/log/log.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::objects
{
namespace fs = std::filesystem;

namespace
{

bool ends_with_obj_cai(const std::string& s)
{
  if (s.size() < 4)
    return false;
  std::string ext = s.substr(s.size() - 4);
  std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return ext == ".obj";
}

std::string trim_cai(std::string s)
{
  while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' ' || s.back() == '\t'))
    s.pop_back();
  std::size_t i = 0;
  while (i < s.size() && (s[i] == ' ' || s[i] == '\t'))
    ++i;
  return s.substr(i);
}

bool is_dir_cai(const fs::path& p)
{
  std::error_code ec;
  return fs::is_directory(p, ec);
}

bool is_file_cai(const fs::path& p)
{
  std::error_code ec;
  return fs::is_regular_file(p, ec);
}

scenery_pack make_pack_cai(const fs::path& folder, bool disabled, bool is_default)
{
  scenery_pack p;
  p.folder      = folder;
  p.disabled    = disabled;
  p.is_default  = is_default;
  p.has_library = is_file_cai(folder / "library.txt");
  const auto leaf = mx::util::to_utf8_cai(folder.filename().empty() ? folder.parent_path().filename() : folder.filename());
  p.name          = is_default ? "X-Plane: " + leaf : leaf;
  return p;
}

} // namespace

// ---- packs -----------------------------------------------------------------------------

std::vector<scenery_pack> list_packs_cai(const fs::path& xplane_root)
{
  std::vector<scenery_pack> out;
  std::error_code           ec;

  // step 1: X-Plane's own libraries (only folders with a library.txt)
  std::vector<fs::path> defaults;
  for (const auto& e : fs::directory_iterator(xplane_root / "Resources" / "default scenery", ec))
    if (e.is_directory(ec) && is_file_cai(e.path() / "library.txt"))
      defaults.push_back(e.path());
  std::sort(defaults.begin(), defaults.end());
  for (const auto& d : defaults)
    out.push_back(make_pack_cai(d, false, true));

  // step 2: Custom Scenery in scenery_packs.ini order
  const fs::path        custom = xplane_root / "Custom Scenery";
  std::set<std::string> listed;
  std::ifstream         ini(custom / "scenery_packs.ini");
  std::string           line;
  while (std::getline(ini, line))
  {
    line = trim_cai(line);
    bool disabled = false;
    std::string rest;
    if (line.rfind("SCENERY_PACK_DISABLED ", 0) == 0)
    {
      disabled = true;
      rest     = trim_cai(line.substr(22));
    }
    else if (line.rfind("SCENERY_PACK ", 0) == 0)
      rest = trim_cai(line.substr(13));
    else
      continue;
    if (rest.empty() || rest.front() == '*')
      continue;   // *GLOBAL_AIRPORTS* and the like
    while (!rest.empty() && (rest.back() == '/' || rest.back() == '\\'))
      rest.pop_back();
    fs::path folder = mx::util::from_utf8_cai(rest);
    if (folder.is_relative())
      folder = xplane_root / folder;
    if (!is_dir_cai(folder))
      continue;
    listed.insert(mx::util::to_utf8_cai(folder.lexically_normal()));
    out.push_back(make_pack_cai(folder, disabled, false));
  }

  // step 3: Custom Scenery folders the .ini does not list (X-Plane adds them at its next start)
  std::vector<fs::path> extra;
  for (const auto& e : fs::directory_iterator(custom, ec))
    if (e.is_directory(ec) && listed.count(mx::util::to_utf8_cai(e.path().lexically_normal())) == 0)
      extra.push_back(e.path());
  std::sort(extra.begin(), extra.end());
  for (const auto& f : extra)
    out.push_back(make_pack_cai(f, false, false));
  return out;
}

// ---- library.txt -----------------------------------------------------------------------

std::vector<library_entry> read_library_cai(const fs::path& library_txt)
{
  std::map<std::string, std::string> found;   // virtual -> first real file
  std::ifstream                      in(library_txt);
  std::string                        line;
  while (std::getline(in, line))
  {
    line = trim_cai(line);
    std::istringstream ss(line);
    std::string        word;
    ss >> word;
    const bool ratio = word == "EXPORT_RATIO";
    if (word != "EXPORT" && word != "EXPORT_EXTEND" && word != "EXPORT_BACKUP" && !ratio)
      continue;
    if (ratio)
    {
      std::string skip;
      ss >> skip;   // the ratio number
    }
    std::string virtual_path;
    ss >> virtual_path;
    std::string real;
    std::getline(ss, real);   // the rest: a real path may have spaces
    real = trim_cai(real);
    std::replace(real.begin(), real.end(), '\\', '/');
    if (virtual_path.empty() || !ends_with_obj_cai(virtual_path))
      continue;
    found.emplace(virtual_path, real);   // the first one wins (regions, ratios)
  }
  std::vector<library_entry> out;
  out.reserve(found.size());
  for (auto& [v, r] : found)
    out.push_back({ v, r });
  return out;
}

// ---- physical files --------------------------------------------------------------------

std::vector<std::string> scan_obj_files_cai(const fs::path& folder, const std::atomic<bool>& cancel, std::atomic<int>& found)
{
  std::vector<std::string> out;
  std::error_code          ec;
  fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec), end;
  while (!ec && it != end && !cancel.load())
  {
    const auto& e = *it;
    if (e.is_regular_file(ec) && ends_with_obj_cai(mx::util::to_utf8_cai(e.path().filename())))
    {
      std::string rel = mx::util::to_utf8_cai(e.path().lexically_relative(folder));
      std::replace(rel.begin(), rel.end(), '\\', '/');
      out.push_back(std::move(rel));
      ++found;
    }
    it.increment(ec);
  }
  std::sort(out.begin(), out.end());
  return out;
}

std::string physical_path_for_mission_cai(const fs::path& obj_file, const fs::path& mission_dir)
{
  if (!mission_dir.empty())
  {
    std::error_code ec;
    const auto      rel = fs::relative(obj_file, mission_dir, ec);
    if (!ec && !rel.empty() && rel.root_name().empty() && rel.is_relative())
    {
      std::string text = mx::util::to_utf8_cai(rel);
      std::replace(text.begin(), text.end(), '\\', '/');
      return text;
    }
  }
  std::string text = mx::util::to_utf8_cai(obj_file);
  std::replace(text.begin(), text.end(), '\\', '/');
  return text;
}

// ---- cache -----------------------------------------------------------------------------

std::int64_t object_cache_cai::folder_time_cai(const fs::path& folder)
{
  std::error_code ec;
  const auto      t = fs::last_write_time(folder, ec);
  if (ec)
    return 0;
  return static_cast<std::int64_t>(t.time_since_epoch().count());
}

void object_cache_cai::load_cai()
{
  std::lock_guard<std::mutex> lock(m_mutex);
  m_entries.clear();
  std::ifstream in(m_file);
  if (!in)
    return;
  const auto j = nlohmann::json::parse(in, nullptr, false);
  if (j.is_discarded() || !j.is_object())
  {
    LOG_WARN("objects: the cache {} cannot be read; it is made again", mx::util::to_utf8_cai(m_file));
    return;
  }
  for (const auto& [folder, v] : j.items())
  {
    if (!v.is_object() || !v.contains("time") || !v.contains("files"))
      continue;
    entry e;
    e.time  = v["time"].get<std::int64_t>();
    e.files = v["files"].get<std::vector<std::string>>();
    m_entries[folder] = std::move(e);
  }
}

void object_cache_cai::save_cai() const
{
  nlohmann::json j = nlohmann::json::object();
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    for (const auto& [folder, e] : m_entries)
      j[folder] = { { "time", e.time }, { "files", e.files } };
  }
  std::error_code ec;
  fs::create_directories(m_file.parent_path(), ec);
  std::ofstream out(m_file, std::ios::binary);
  if (out)
    out << j.dump(1);
}

std::optional<std::vector<std::string>> object_cache_cai::get_cai(const fs::path& folder) const
{
  const auto                  key = mx::util::to_utf8_cai(folder.lexically_normal());
  std::lock_guard<std::mutex> lock(m_mutex);
  const auto                  it = m_entries.find(key);
  if (it == m_entries.end() || it->second.time != folder_time_cai(folder))
    return std::nullopt;
  return it->second.files;
}

void object_cache_cai::put_cai(const fs::path& folder, std::vector<std::string> files)
{
  const auto                  key = mx::util::to_utf8_cai(folder.lexically_normal());
  std::lock_guard<std::mutex> lock(m_mutex);
  m_entries[key] = entry{ folder_time_cai(folder), std::move(files) };
}

} // namespace mx::objects
