// =====================================================================================
// core/mission/io/paths.cpp
// Developer: Snagar.Dev
//
// Role:
//   File lookup for mission files (see paths.hpp).
//
// Flow inside resolve_file_cai():
//   step 1: path text checks ("\", absolute, "..")
//   step 2: objects: X-Plane library first
//   step 3: search the folders in order
// =====================================================================================

#include "core/mission/io/paths.hpp"

#include <algorithm>
#include <cctype>
#include <mutex>
#include <system_error>
#include <vector>

#include "core/util/utf8_path.hpp"

namespace mx::mission::io
{
namespace
{

// The fixed type folder for each kind of file.
const char* type_folder_cai(file_kind kind)
{
  switch (kind)
  {
    case file_kind::sound:  return "sound";
    case file_kind::object: return "obj";
    case file_kind::image:  return "images";
    case file_kind::script: return "scripts";
    case file_kind::text:   return "text";
  }
  return "";
}

// Name of a kind, for messages.
const char* kind_name_cai(file_kind kind)
{
  switch (kind)
  {
    case file_kind::sound:  return "sound";
    case file_kind::object: return "3D object";
    case file_kind::image:  return "image";
    case file_kind::script: return "script";
    case file_kind::text:   return "text";
  }
  return "";
}

// True when a file exists (never throws).
bool exists_cai(const std::filesystem::path& p)
{
  std::error_code ec;
  return std::filesystem::is_regular_file(p, ec);
}

// True when the path text has a ".." part.
bool has_parent_step_cai(const std::filesystem::path& p)
{
  for (const auto& part : p)
    if (part == "..")
      return true;
  return false;
}

// True when the path text is absolute on any platform ("/x", "C:/x", "C:\x").
bool looks_absolute_cai(const std::string& text, const std::filesystem::path& p)
{
  if (p.is_absolute() || (!text.empty() && (text[0] == '/' || text[0] == '\\')))
    return true;
  return text.size() >= 2 && text[1] == ':';  // drive letter, also when checked on Linux/macOS
}

} // namespace


// Works out the mission folder and root. See paths.hpp.
namespace
{
std::mutex            g_random_mutex;
std::filesystem::path g_random_folder;
} // namespace

void set_random_folder_cai(std::filesystem::path folder)
{
  const std::lock_guard<std::mutex> lock(g_random_mutex);
  g_random_folder = std::move(folder);
}

std::filesystem::path random_folder_cai()
{
  const std::lock_guard<std::mutex> lock(g_random_mutex);
  return g_random_folder;
}

mission_folders folders_for_file_cai(const std::filesystem::path& mission_file)
{
  mission_folders f;
  f.mission_dir = mission_file.parent_path();
  if (f.mission_dir.filename() == k_mission_subfolder)   // <pack>/mission/<pack>.json: paths start at <pack>
    f.mission_dir = f.mission_dir.parent_path();
  f.root_dir = f.mission_dir;

  const auto parent = f.mission_dir.parent_path();
  if (!parent.empty() && parent.filename() == "generated")
    f.root_dir = parent.parent_path();

  // build 93: outside the missions folder: the virtual pack <missions folder>/temp too
  if (const auto random = random_folder_cai(); !random.empty())
  {
    const auto            missions = random.parent_path();
    std::error_code       ec;
    const auto            inside   = std::filesystem::absolute(f.mission_dir, ec).lexically_normal().lexically_relative(std::filesystem::absolute(missions, ec).lexically_normal());
    const bool            outside  = inside.empty() || *inside.begin() == "..";
    if (outside)
      f.virtual_dir = missions / k_virtual_pack_name;
  }
  return f;
}

bool is_reserved_pack_name_cai(const std::string& name)
{
  std::string lower;
  for (const char letter : name)
    lower += static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
  return lower == k_random_folder_name || lower == k_virtual_pack_name;
}

std::filesystem::path pack_folder_cai(const std::filesystem::path& mission_file)
{
  return folders_for_file_cai(mission_file).mission_dir;
}

std::filesystem::path pack_mission_file_cai(const std::filesystem::path& pack_dir)
{
  return pack_dir / k_mission_subfolder / (pack_dir.filename().string() + ".json");
}

pack_missions find_pack_missions_cai(const std::filesystem::path& pack_dir)
{
  pack_missions   out;
  std::error_code ec;
  const auto      sub = pack_dir / k_mission_subfolder;
  std::vector<std::filesystem::path> jsons;
  if (std::filesystem::is_directory(sub, ec))
  {
    for (const auto& e : std::filesystem::directory_iterator(sub, ec))
    {
      const auto name = mx::util::to_utf8_cai(e.path().filename());
      if (e.is_regular_file(ec) && e.path().extension() == ".json" && name.find(".schema.json") == std::string::npos)
        jsons.push_back(e.path());
    }
  }
  std::sort(jsons.begin(), jsons.end());
  const auto expected = pack_mission_file_cai(pack_dir);

  if (pack_dir.filename() == "random" && !jsons.empty())   // random.json, random_2.json ... (newest first by name)
  {
    out.how   = pack_missions::state::random;
    out.files = jsons;
    return out;
  }
  for (const auto& j : jsons)
  {
    if (j.filename() == expected.filename())
    {
      out.how = pack_missions::state::ok;
      out.files.push_back(j);
      return out;
    }
  }
  if (jsons.size() == 1)
  {
    out.how = pack_missions::state::name_differs;
    out.files = jsons;
    return out;
  }
  if (jsons.size() > 1)
  {
    out.how   = pack_missions::state::several;
    out.files = jsons;
    return out;
  }
  if (std::filesystem::is_regular_file(pack_dir / "mission.json", ec))
  {
    out.how = pack_missions::state::old_layout;
    out.files.push_back(pack_dir / "mission.json");
  }
  return out;
}

std::string layout_warning_cai(const std::filesystem::path& mission_file)
{
  const auto dir = mission_file.parent_path();
  if (dir.filename() == k_mission_subfolder)
  {
    const auto pack = dir.parent_path();
    if (pack.filename() == "random")
      return {};
    if (mission_file.filename() != pack_mission_file_cai(pack).filename())
      return "the mission file is not named after its pack folder: rename it to " + mx::util::to_utf8_cai(pack_mission_file_cai(pack).filename());
    return {};
  }
  if (mission_file.filename() == "mission.json" && dir.parent_path().filename() != "generated")
    return "old layout: move mission.json to " + mx::util::to_utf8_cai(dir.filename()) + "/mission/" + mx::util::to_utf8_cai(dir.filename()) +
           ".json (paths in it already start at the pack folder)";
  return {};
}

// Finds one file. See paths.hpp.
resolved_file resolve_file_cai(const mission_folders& folders,
                               file_kind kind,
                               const std::string& path_text,
                               const object_finder_cai* finder,
                               const std::string& json_path,
                               load_report& report)
{
  resolved_file out;
  const std::string what = kind_name_cai(kind);

  if (path_text.empty())
  {
    report.add_error(json_path, what + " path is empty");
    return out;
  }

  // build 89: "{random}/...": the missions folder's random pack, else the one next to the pack
  if (kind == file_kind::object && path_text.rfind(k_random_folder_token, 0) == 0)
  {
    const std::filesystem::path rest = mx::util::from_utf8_cai(path_text.substr(std::string_view(k_random_folder_token).size()));
    std::vector<std::filesystem::path> tries;
    if (const auto folder = random_folder_cai(); !folder.empty())
      tries.push_back(folder / rest);
    tries.push_back(folders.mission_dir.parent_path() / k_random_folder_name / rest);
    if (!folders.virtual_dir.empty())   // build 93
      tries.push_back(folders.virtual_dir.parent_path() / k_random_folder_name / rest);
    for (const auto& candidate : tries)
      if (exists_cai(candidate))
      {
        out.how  = found_as::physical_path;
        out.file = candidate;
        return out;
      }
    return out;   // not found: the caller decides
  }

  // step 1: path text checks
  if (path_text.find('\\') != std::string::npos)
    report.add_warning(json_path, "use '/' in paths, not '\\': " + path_text);

  const std::filesystem::path rel      = mx::util::from_utf8_cai(path_text);
  const bool                  absolute = looks_absolute_cai(path_text, rel);
  const bool                  parent   = has_parent_step_cai(rel);

  if (kind == file_kind::script && (absolute || parent))
  {
    report.add_error(json_path, "scripts must stay inside the scripts/ folder: " + path_text);
    return out;
  }
  if (absolute)
    report.add_warning(json_path, what + " uses an absolute path; the mission will not work on other computers: " + path_text);
  else if (parent && kind != file_kind::object)
    report.add_warning(json_path, what + " points outside the mission folder: " + path_text);

  // step 2: 3D objects: the X-Plane library (virtual path) first
  if (kind == file_kind::object && !absolute && finder != nullptr && finder->find_virtual_cai(path_text))
  {
    out.how = found_as::virtual_path;
    return out;
  }

  // step 3: physical search, in order
  std::vector<std::filesystem::path> tries;
  if (absolute)
  {
    tries.push_back(rel);
  }
  else
  {
    const char* folder = type_folder_cai(kind);
    tries.push_back(folders.mission_dir / folder / rel);
    if (folders.root_dir != folders.mission_dir)
      tries.push_back(folders.root_dir / folder / rel);
    if (kind == file_kind::object)
      tries.push_back(folders.mission_dir / rel);
    if (!folders.virtual_dir.empty())   // build 93: as if in <missions folder>/temp
    {
      // lexically: "temp" is not a real folder ("temp/../random/..." must not need it)
      tries.push_back((folders.virtual_dir / folder / rel).lexically_normal());
      if (kind == file_kind::object)
        tries.push_back((folders.virtual_dir / rel).lexically_normal());
    }
  }

  for (const auto& t : tries)
  {
    if (exists_cai(t))
    {
      out.how  = found_as::physical_path;
      out.file = t.lexically_normal();
      return out;
    }
  }
  return out;
}

} // namespace mx::mission::io
