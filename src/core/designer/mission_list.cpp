// =====================================================================================
// core/designer/mission_list.cpp
// Developer: Snagar.Dev
//
// Role:
//   Finds the mission files in a missions folder (see mission_list.hpp).
// =====================================================================================

#include "core/designer/mission_list.hpp"

#include "core/engine/checkpoint.hpp"

#include "core/mission/io/paths.hpp"

#include <algorithm>
#include <cctype>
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

std::string text_or_empty_cai(const nlohmann::json& object, const char* key)
{
  const auto it = object.find(key);
  return it != object.end() && it->is_string() ? it->get<std::string>() : std::string{};
}

// a point from {"lat":..,"lon":..}
std::optional<route_point> point_of_cai(const nlohmann::json& where)
{
  if (!where.is_object() || !where.contains("lat") || !where.contains("lon") || !where["lat"].is_number() || !where["lon"].is_number())
    return std::nullopt;
  route_point point;
  point.lat   = where["lat"].get<double>();
  point.lon   = where["lon"].get<double>();
  point.known = true;
  return point;
}

// build 90: a leg's target point: its target task's "at" (land / hover) or its area's centre
std::optional<route_point> leg_target_point_cai(const nlohmann::json& leg)
{
  std::string target_task;
  if (const auto target = leg.find("target"); target != leg.end() && target->is_object())
    target_task = text_or_empty_cai(*target, "task");
  const auto tasks = leg.find("tasks");
  if (tasks == leg.end() || !tasks->is_array())
    return std::nullopt;
  for (const auto& task : *tasks)
  {
    if (!task.is_object() || (!target_task.empty() && text_or_empty_cai(task, "id") != target_task))
      continue;
    if (const auto at = task.find("at"); at != task.end())
      if (auto point = point_of_cai(*at))
        return point;
    if (const auto area = task.find("area"); area != task.end() && area->is_object())
    {
      if (const auto centre = area->find("center"); centre != area->end())
        if (auto point = point_of_cai(*centre))
          return point;
      // 108 fix7: a polygon (an airport's outline): the middle of its corners
      if (const auto corners = area->find("points"); corners != area->end() && corners->is_array())
      {
        route_point middle;
        int         count = 0;
        for (const auto& corner : *corners)
          if (const auto point = point_of_cai(corner))
          {
            middle.lat += point->lat;
            middle.lon += point->lon;
            ++count;
          }
        if (count > 0)
        {
          middle.lat /= count;
          middle.lon /= count;
          middle.known = true;
          return middle;
        }
      }
    }
    if (!target_task.empty())
      break;
  }
  // 108 fix7: no point in the task: the target's ramp
  if (const auto target = leg.find("target"); target != leg.end() && target->is_object())
    if (const auto park = target->find("park"); park != target->end())
      if (auto point = point_of_cai(*park))
        return point;
  return std::nullopt;
}

// build 90: the details the mission screens show, and the route sketch
void read_summary_cai(const nlohmann::json& doc, mission_entry& e)
{
  if (const auto info = doc.find("mission"); info != doc.end() && info->is_object())
  {
    e.written_by    = text_or_empty_cai(*info, "written_by");
    e.plane_type    = text_or_empty_cai(*info, "plane_type");
    e.difficulty    = text_or_empty_cai(*info, "difficulty");
    e.estimate_time = text_or_empty_cai(*info, "estimate_time");
    e.weather_notes = text_or_empty_cai(*info, "weather_notes");
    e.scenery_notes = text_or_empty_cai(*info, "scenery_notes");
    if (const std::string image = text_or_empty_cai(*info, "image"); !image.empty())
    {
      const auto      file = mx::mission::io::pack_folder_cai(e.file) / k_images_folder / mx::util::from_utf8_cai(image);
      std::error_code error;
      if (std::filesystem::is_regular_file(file, error))
        e.image = file;
    }
  }
  if (const auto start = doc.find("start"); start != doc.end() && start->is_object())
  {
    e.start_icao = text_or_empty_cai(*start, "icao");
    e.start_name = text_or_empty_cai(*start, "name");
    if (const auto cold = start->find("cold_and_dark"); cold != start->end() && cold->is_boolean())
      e.cold_and_dark = cold->get<bool>();
    if (auto point = point_of_cai(*start))
    {
      point->label = e.start_icao.empty() ? e.start_name : e.start_icao;
      e.route.push_back(*point);
    }
  }
  // 102 fix2: "legs_shown": "one_by_one": the first leg only (the others: "?"), as when flown
  bool generated = false;
  if (const auto plan = doc.find("flight_plan"); plan != doc.end() && plan->is_object())
    generated = text_or_empty_cai(*plan, "legs_shown") == "one_by_one";
  std::size_t leg_index = 0;
  if (const auto plan = doc.find("flight_plan"); plan != doc.end() && plan->is_object())
    if (const auto legs = plan->find("legs"); legs != plan->end() && legs->is_array())
      for (const auto& leg : *legs)
      {
        if (!leg.is_object())
          continue;
        route_point point;
        bool        hidden = leg.contains("hidden") && leg["hidden"].is_boolean() && leg["hidden"].get<bool>();
        hidden             = hidden || (generated && leg_index > 0);
        ++leg_index;
        // 102 fix1: an "unknown location" leg: never its scene: the search marker (the first marker)
        if (!hidden && leg.contains("unknown_location"))
        {
          if (const auto markers = leg.find("markers"); markers != leg.end() && markers->is_array() && !markers->empty() && (*markers)[0].is_object())
            if (const auto at = (*markers)[0].find("at"); at != (*markers)[0].end())
              if (auto found = point_of_cai(*at))
              {
                point       = *found;
                point.label = "Search area";
              }
          e.route.push_back(point);   // no marker: a "?"
          continue;
        }
        if (!hidden)   // a hidden leg stays a "?" (it is revealed when it starts)
          if (auto found = leg_target_point_cai(leg))
            point = *found;
        if (point.known)
          if (const auto target = leg.find("target"); target != leg.end() && target->is_object())
          {
            point.label = text_or_empty_cai(*target, "icao");   // 108 fix7: the ICAO first ("KSFO")
            if (point.label.empty())
              point.label = text_or_empty_cai(*target, "name");
          }
        if (point.known && point.label.empty())
          point.label = text_or_empty_cai(leg, "title");
        e.route.push_back(point);
      }
  // a generated mission made leg by leg: its plan says how many legs there will be
  const auto plan_file = std::filesystem::path(e.file).replace_extension(k_generated_plan_extension_text);
  std::error_code plan_error;
  if (e.id.rfind(k_generated_id_prefix, 0) == 0 && std::filesystem::is_regular_file(plan_file, plan_error))
  {
    try
    {
      std::ifstream      in(plan_file, std::ios::binary);
      std::ostringstream text;
      text << in.rdbuf();
      const auto plan = nlohmann::json::parse(text.str(), nullptr, false);
      if (plan.is_object() && plan.contains("leg_count") && plan["leg_count"].is_number_integer())
        e.legs_to_come = std::max(0, plan["leg_count"].get<int>() - static_cast<int>(e.legs));
    }
    catch (...)
    {
      e.legs_to_come = 0;
    }
  }
  e.category = category_for_cai(e.plane_type, e.id);
}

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
    read_summary_cai(j, e);   // build 90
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
std::filesystem::path saves_folder_cai(const std::filesystem::path& missions_folder)
{
  return missions_folder / k_saves_folder_name;
}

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
  // build 93: "temp" too (the virtual pack of a mission file outside the missions folder)
  static const char* const k_reserved[] = { "random", "temp", "tmp", "generated", "saves", "templates" };   // 102 fix4: "tmp" too
  if (name.empty())
    return "Type a folder name.";
  for (char c : name)
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'))
      return "Use lowercase letters, digits or _ only.";
  if (name.front() == '_')
    return "Names that start with _ are kept for the plugin (for example _recovery).";
  for (const char* r : k_reserved)
    if (name == r)
      return "\"" + name + "\" is kept for the plugin (random and generated missions, the virtual temp pack, saves, templates).";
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

mission_entry read_mission_entry_cai(const std::filesystem::path& file)
{
  const auto pack = mx::mission::io::pack_folder_cai(file);
  return read_entry_cai(file, mx::util::to_utf8_cai(pack.filename()));
}

// ---- build 90: the mission's category ------------------------------------------------------

mission_category category_for_cai(const std::string& plane_type, const std::string& id)
{
  std::string text = plane_type;
  std::transform(text.begin(), text.end(), text.begin(), [](unsigned char letter) { return static_cast<char>(std::tolower(letter)); });
  if (text.find("helo") != std::string::npos || text.find("heli") != std::string::npos || id.rfind("generated_medevac", 0) == 0)
    return mission_category::helicopter;
  if (text.find("jet") != std::string::npos || text.find("airliner") != std::string::npos || text.find("heavy") != std::string::npos)
    return mission_category::jet;
  if (text.find("prop") != std::string::npos || text.find("ga") != std::string::npos || id.rfind("generated_ga", 0) == 0)
    return mission_category::ga;
  if (text.empty() || text.find("any") != std::string::npos)
    return mission_category::any;
  return mission_category::other;
}

const char* category_label_cai(mission_category category)
{
  switch (category)
  {
    case mission_category::helicopter: return "Helicopter";
    case mission_category::ga:         return "GA";
    case mission_category::jet:        return "Jet";
    case mission_category::any:        return "Any plane";
    case mission_category::other:      return "Other";
  }
  return "Other";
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

// 102 fix4: a deleted mission's checkpoints go too (<missions folder>/saves/<mission id>/)
void delete_mission_checkpoints_cai(const std::string& mission_id, const std::filesystem::path& missions_folder)
{
  if (mission_id.empty())
    return;
  const auto      folder = missions_folder / k_saves_folder_name / mx::engine::checkpoint_folder_name_cai(mission_id);
  std::error_code error;
  if (!std::filesystem::is_directory(folder, error))
    return;
  const auto removed = std::filesystem::remove_all(folder, error);
  LOG_INFO("missions: deleted the checkpoints of {} ({} files{})", mission_id, static_cast<long long>(removed), error ? ", " + error.message() : "");
}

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
    if (result.ok)
      delete_mission_checkpoints_cai(now.id, missions_folder);   // 102 fix4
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
  if (result.ok)
    delete_mission_checkpoints_cai(now.id, missions_folder);   // 102 fix4
  result.text        = result.ok ? fmt::format("Deleted the generated mission pack {}", mx::util::to_utf8_cai(pack.filename()))
                                 : fmt::format("Could not delete {}: {}", mx::util::to_utf8_cai(pack), error.message());
  LOG_INFO("missions: {} ({} files, {})", result.text, static_cast<long long>(removed), mx::util::to_utf8_cai(pack));
  return result;
}

delete_result delete_checkpoint_cai(const std::filesystem::path& checkpoint_file, const std::filesystem::path& saves_folder)
{
  delete_result   result;
  std::error_code error;
  // 102 fix4: a slot file in a mission's folder of the saves folder
  if (!same_folder_cai(checkpoint_file.parent_path().parent_path(), saves_folder) || checkpoint_file.extension() != ".json")
  {
    result.text = fmt::format("Not deleted: {} is not a checkpoint of the saves folder", mx::util::to_utf8_cai(checkpoint_file));
    LOG_WARN("missions: {}", result.text);
    return result;
  }
  std::filesystem::remove(checkpoint_file, error);
  const auto copy = checkpoint_file.parent_path() / checkpoint_file.stem();   // its own copy of a generated mission
  if (std::filesystem::is_directory(copy, error))
    std::filesystem::remove_all(copy, error);
  result.ok   = !std::filesystem::exists(checkpoint_file);
  result.text = result.ok ? fmt::format("Deleted the checkpoint {}", mx::util::to_utf8_cai(checkpoint_file.stem()))
                          : fmt::format("Could not delete {}", mx::util::to_utf8_cai(checkpoint_file));
  LOG_INFO("missions: {} ({})", result.text, mx::util::to_utf8_cai(checkpoint_file));
  return result;
}

} // namespace mx::designer
