// =====================================================================================
// core/designer/mission_list.cpp
// Developer: Snagar.Dev
//
// Role:
//   Finds the mission files in a missions folder (see mission_list.hpp).
// =====================================================================================

#include "core/designer/mission_list.hpp"

#include "core/mission/io/paths.hpp"

#include <algorithm>
#include <utility>
#include <fstream>
#include <sstream>
#include <system_error>

#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include "core/mission/types.hpp"
#include "core/log/log.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::designer
{
namespace
{

// Reads the id, title and leg count of one mission file.
mission_entry read_entry_cai(const std::filesystem::path& file, const std::string& name)
{
  mission_entry e;
  e.file = file;
  e.name = name;
  try
  {
    std::ifstream      in(file, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    const auto j = nlohmann::json::parse(ss.str(), nullptr, true, true);
    if (!j.is_object() || !j.contains("flight_plan"))
      return e;

    e.readable    = true;
    e.same_format = j.value("format", 0u) == mx::mission::k_format_version;
    if (const auto it = j.find("mission"); it != j.end() && it->is_object())
    {
      e.id    = it->value("id", std::string{});
      e.title = it->value("title", std::string{});
    }
    if (const auto fp = j.find("flight_plan"); fp->is_object() && fp->contains("legs") && (*fp)["legs"].is_array())
      e.legs = (*fp)["legs"].size();
  }
  catch (...)
  {
    e.readable = false;
  }
  return e;
}

// True for "*.json" files that are not "*.schema.json".
bool is_mission_file_cai(const std::filesystem::path& p)
{
  const std::string name = mx::util::to_utf8_cai(p.filename());
  return p.extension() == ".json" && name.size() > 5 && name.find(".schema.json") == std::string::npos;
}

} // namespace


// <X-Plane>/Custom Scenery/missionx_v4. See mission_list.hpp.
std::filesystem::path default_missions_folder_cai(const std::filesystem::path& xplane_root)
{
  return xplane_root / "Custom Scenery" / "missionx_v4";
}

// The missions in "folder". See mission_list.hpp.
std::vector<mission_entry> list_missions_cai(const std::filesystem::path& folder)
{
  std::vector<mission_entry> out;
  std::error_code            ec;
  if (!std::filesystem::is_directory(folder, ec))
    return out;

  for (const auto& item : std::filesystem::directory_iterator(folder, ec))
  {
    // step 1: <folder>/<pack>/mission/<pack>.json (build 32), the random pack's
    //         random.json ... random_4.json, or the old <pack>/mission.json
    if (item.is_directory(ec))
    {
      namespace io     = mx::mission::io;
      const auto pack  = mx::util::to_utf8_cai(item.path().filename());
      const auto found = io::find_pack_missions_cai(item.path());
      for (const auto& file : found.files)
      {
        const bool  one  = found.files.size() == 1;
        auto        e    = read_entry_cai(file, one ? pack : pack + "/" + mx::util::to_utf8_cai(file.stem()));
        switch (found.how)
        {
          case io::pack_missions::state::name_differs: e.note = "not named after its folder: rename it to " + pack + ".json"; break;
          case io::pack_missions::state::several: e.note = "one of several mission files in " + pack + "/mission/: open the one to keep"; break;
          case io::pack_missions::state::old_layout: e.note = "old layout: move it to " + pack + "/mission/" + pack + ".json"; break;
          default: break;
        }
        out.push_back(std::move(e));
      }
    }
    // step 2: <folder>/<file>.json
    // (a single file that is not a mission, e.g. a settings file, is skipped)
    else if (item.is_regular_file(ec) && is_mission_file_cai(item.path()))
    {
      auto e = read_entry_cai(item.path(), mx::util::to_utf8_cai(item.path().filename()));
      if (e.readable)
        out.push_back(std::move(e));
    }
  }

  std::sort(out.begin(), out.end(), [](const mission_entry& a, const mission_entry& b) { return a.name < b.name; });
  return out;
}

std::vector<std::string> list_folders_cai(const std::filesystem::path& folder)
{
  std::vector<std::string> out;
  std::error_code          ec;
  for (const auto& e : std::filesystem::directory_iterator(folder, ec))
    if (e.is_directory(ec))
      out.push_back(mx::util::to_utf8_cai(e.path().filename()));
  std::sort(out.begin(), out.end());
  return out;
}

std::string folder_name_problem_cai(const std::string& name)
{
  static const char* const k_reserved[] = { "random", "generated", "saves", "templates" };
  if (name.empty())
    return "Type a folder name.";
  for (char c : name)
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'))
      return "Use lowercase letters, digits or _ only.";
  if (name.front() == '_')
    return "Names that start with _ are kept for the plugin (for example _recovery).";
  for (const char* r : k_reserved)
    if (name == r)
      return "\"" + name + "\" is kept for the plugin (random missions, generated missions, saves, templates).";
  return {};
}

std::vector<mission_entry> recent_missions_cai(const std::vector<std::string>& files, std::size_t limit)
{
  std::vector<mission_entry> out;
  for (const auto& f : files)
  {
    if (out.size() >= limit)
      break;
    std::error_code ec;
    const auto      file = mx::util::from_utf8_cai(f);
    if (!std::filesystem::is_regular_file(file, ec))
      continue;   // moved or deleted: left out
    // the pack's name: <pack>/mission/x.json and the old <pack>/mission.json; else the file name
    const bool in_pack = file.parent_path().filename() == mx::mission::io::k_mission_subfolder || file.filename() == "mission.json";
    out.push_back(read_entry_cai(file, mx::util::to_utf8_cai(in_pack ? mx::mission::io::pack_folder_cai(file).filename() : file.filename())));
  }
  return out;
}

// ---- build 89 fix1: deleting generated missions ------------------------------------------

bool is_generated_entry_cai(const mission_entry& entry)
{
  return entry.readable && entry.id.rfind(k_generated_id_prefix, 0) == 0;
}

namespace
{
bool same_folder_cai(const std::filesystem::path& first, const std::filesystem::path& second)
{
  std::error_code error;
  return std::filesystem::equivalent(first, second, error) && !error;
}
} // namespace

delete_result delete_generated_cai(const mission_entry& entry, const std::filesystem::path& missions_folder)
{
  delete_result result;
  // step 1: read the file again: it must still be a generated mission
  const mission_entry now = read_entry_cai(entry.file, entry.name);
  if (!is_generated_entry_cai(now))
  {
    result.text = fmt::format("Not deleted: {} is not a generated mission", mx::util::to_utf8_cai(entry.file));
    LOG_WARN("missions: {}", result.text);
    return result;
  }
  std::error_code error;
  const auto      pack = mx::mission::io::pack_folder_cai(entry.file);
  // step 2: the one slot of the random pack: the mission and its plan only
  if (same_folder_cai(pack, missions_folder / mx::mission::io::k_random_folder_name))
  {
    std::filesystem::remove(entry.file, error);
    std::filesystem::remove(std::filesystem::path(entry.file).replace_extension(k_generated_plan_extension_text), error);
    result.ok   = !std::filesystem::exists(entry.file);
    result.text = result.ok ? fmt::format("Deleted the generated mission {}", now.title.empty() ? now.id : now.title)
                            : fmt::format("Could not delete {}", mx::util::to_utf8_cai(entry.file));
    LOG_INFO("missions: {} ({})", result.text, mx::util::to_utf8_cai(entry.file));
    return result;
  }
  // step 3: a pack of its own: directly in the missions folder, never the random pack itself
  if (!same_folder_cai(pack.parent_path(), missions_folder) || pack.filename() == mx::mission::io::k_random_folder_name)
  {
    result.text = fmt::format("Not deleted: {} is not a mission pack of the missions folder", mx::util::to_utf8_cai(pack));
    LOG_WARN("missions: {}", result.text);
    return result;
  }
  const auto removed = std::filesystem::remove_all(pack, error);
  result.ok          = !error && !std::filesystem::exists(pack);
  result.text        = result.ok ? fmt::format("Deleted the generated mission pack {}", mx::util::to_utf8_cai(pack.filename()))
                                 : fmt::format("Could not delete {}: {}", mx::util::to_utf8_cai(pack), error.message());
  LOG_INFO("missions: {} ({} files, {})", result.text, static_cast<long long>(removed), mx::util::to_utf8_cai(pack));
  return result;
}

delete_result delete_checkpoint_cai(const std::filesystem::path& checkpoint_file, const std::filesystem::path& saves_folder)
{
  delete_result   result;
  std::error_code error;
  if (!same_folder_cai(checkpoint_file.parent_path(), saves_folder) || checkpoint_file.extension() != ".json")
  {
    result.text = fmt::format("Not deleted: {} is not a checkpoint of the saves folder", mx::util::to_utf8_cai(checkpoint_file));
    LOG_WARN("missions: {}", result.text);
    return result;
  }
  std::filesystem::remove(checkpoint_file, error);
  const auto copy = saves_folder / checkpoint_file.stem();   // its own copy of a generated mission
  if (std::filesystem::is_directory(copy, error))
    std::filesystem::remove_all(copy, error);
  result.ok   = !std::filesystem::exists(checkpoint_file);
  result.text = result.ok ? fmt::format("Deleted the checkpoint {}", mx::util::to_utf8_cai(checkpoint_file.stem()))
                          : fmt::format("Could not delete {}", mx::util::to_utf8_cai(checkpoint_file));
  LOG_INFO("missions: {} ({})", result.text, mx::util::to_utf8_cai(checkpoint_file));
  return result;
}

} // namespace mx::designer
