// =====================================================================================
// src/core/generate/template_check.cpp
// Developer: Snagar.Dev
//
// Role: see template_check.hpp (build 102 fix20).
// =====================================================================================

#include "core/generate/template_check.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <random>
#include <set>
#include <sstream>

#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include "core/engine/geo.hpp"
#include "core/generate/leg_builder.hpp"
#include "core/info.hpp"
#include "core/mission/io/paths.hpp"
#include "core/mission/io/random_pack.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::generate
{

namespace
{

constexpr double k_metres_per_deg_lat = 110540.0;
constexpr double k_metres_per_deg_lon = 111320.0;
constexpr double k_deg_to_rad         = 3.14159265358979323846 / 180.0;
constexpr int    k_chance_max         = 100;
constexpr double k_spread_max_deg     = 180.0;

std::string read_text_cai(const std::filesystem::path& file, bool& ok)
{
  std::ifstream input(file, std::ios::binary);
  ok = static_cast<bool>(input);
  if (!ok)
    return {};
  std::ostringstream text;
  text << input.rdbuf();
  return text.str();
}

std::string trim_cai(std::string_view text)
{
  const auto first = text.find_first_not_of(" \t\r\n");
  if (first == std::string_view::npos)
    return {};
  const auto last = text.find_last_not_of(" \t\r\n");
  return std::string(text.substr(first, last - first + 1));
}

// the next word of "rest" (rest moves past it)
std::string next_word_cai(std::string& rest)
{
  rest            = trim_cai(rest);
  const auto stop = rest.find_first_of(" \t");
  std::string word = rest.substr(0, stop);
  rest             = stop == std::string::npos ? std::string{} : rest.substr(stop);
  return word;
}

std::string slashes_cai(std::string text)
{
  std::replace(text.begin(), text.end(), '\\', '/');
  return text;
}

void add_cai(template_check& check, issue_level level, std::string text)
{
  check.issues.push_back({ level, std::move(text) });
}

bool number_in_cai(const nlohmann::json& item, const char* key, double low, double high, std::string& problem)
{
  if (!item.contains(key))
    return true;
  if (!item[key].is_number())
  {
    problem = fmt::format("\"{}\" is not a number", key);
    return false;
  }
  const double value = item[key].get<double>();
  if (value < low || value > high)
  {
    problem = fmt::format("\"{}\" is {} (expected {} to {})", key, value, low, high);
    return false;
  }
  return true;
}

// the raw JSON: what the plugin's reader would skip without a word
void check_raw_cai(const nlohmann::json& doc, template_check& check)
{
  if (!doc.contains("format"))
    add_cai(check, issue_level::error, fmt::format("\"format\" is missing (this build reads {})", k_scenario_data_format));
  for (const char* key : { "scenarios", "scenes", "pools" })
    if (!doc.contains(key))
      add_cai(check, issue_level::error, fmt::format("\"{}\" is missing", key));
  if (doc.contains("scenarios") && !doc["scenarios"].is_array())
    add_cai(check, issue_level::error, "\"scenarios\" is not a list");
  for (const char* key : { "scenes", "pools", "filters" })
    if (doc.contains(key) && !doc[key].is_object())
      add_cai(check, issue_level::error, fmt::format("\"{}\" is not an object", key));

  auto lmbda_variants = [&check](const nlohmann::json& list, const std::string& where) {
    if (!list.is_array() || list.empty())
    {
      add_cai(check, issue_level::error, fmt::format("{}: expected a list of variants (each a list of objects)", where));
      return;
    }
    for (std::size_t v = 0; v < list.size(); ++v)
    {
      if (!list[v].is_array())
      {
        add_cai(check, issue_level::error, fmt::format("{} variant {}: not a list of objects", where, v + 1));
        continue;
      }
      if (list[v].empty())
        add_cai(check, issue_level::warning, fmt::format("{} variant {}: no objects", where, v + 1));
      for (std::size_t o = 0; o < list[v].size(); ++o)
      {
        const auto&       item = list[v][o];
        const std::string at   = fmt::format("{} variant {} object {}", where, v + 1, o + 1);
        if (!item.is_object())
        {
          add_cai(check, issue_level::error, at + ": not an object");
          continue;
        }
        const std::string named = item.value("name", std::string{});
        const std::string label = named.empty() ? at : fmt::format("{} (\"{}\")", at, named);
        if (!item.contains("pool") || !item["pool"].is_string() || item["pool"].get<std::string>().empty())
          add_cai(check, issue_level::error, label + ": no \"pool\" (the object is left out)");
        std::string problem;
        if (!number_in_cai(item, "chance", 0, k_chance_max, problem))
          add_cai(check, issue_level::error, label + ": " + problem);
        if (!number_in_cai(item, "distance_m", 0, k_scene_land_radius_m, problem))
          add_cai(check, issue_level::error, label + ": " + problem);
        else if (item.contains("distance_m") && item["distance_m"].get<double>() > k_road_people_max_m)
          add_cai(check, issue_level::warning,
                  fmt::format("{}: {} m from the spot: Generate pulls it back to {} m", label, item["distance_m"].get<double>(), k_road_people_max_m));
        if (!number_in_cai(item, "heading_spread", 0, k_spread_max_deg, problem))
          add_cai(check, issue_level::error, label + ": " + problem);
        for (const char* key : { "bearing", "heading", "roll" })
          if (!number_in_cai(item, key, -360.0, 360.0, problem))
            add_cai(check, issue_level::error, label + ": " + problem);
      }
    }
  };
  if (doc.contains("scenes") && doc["scenes"].is_object())
    for (const auto& [name, list] : doc["scenes"].items())
      lmbda_variants(list, fmt::format("scene \"{}\"", name));
  if (doc.contains("hospital_scene"))
    lmbda_variants(doc["hospital_scene"], "hospital_scene");
  if (doc.contains("pools") && doc["pools"].is_object())
    for (const auto& [name, list] : doc["pools"].items())
    {
      if (!list.is_array())
        add_cai(check, issue_level::error, fmt::format("pool \"{}\": not a list of files", name));
      else if (list.empty())
        add_cai(check, issue_level::error, fmt::format("pool \"{}\": no files", name));
      else
        for (const auto& file : list)
          if (!file.is_string() || file.get<std::string>().empty())
            add_cai(check, issue_level::error, fmt::format("pool \"{}\": an entry is not a file path", name));
    }
  if (doc.contains("scenarios") && doc["scenarios"].is_array())
  {
    std::set<std::string> ids;
    for (std::size_t s = 0; s < doc["scenarios"].size(); ++s)
    {
      const auto& item = doc["scenarios"][s];
      if (!item.is_object())
      {
        add_cai(check, issue_level::error, fmt::format("scenario {}: not an object", s + 1));
        continue;
      }
      const std::string id = item.value("id", std::string{});
      if (id.empty())
      {
        add_cai(check, issue_level::error, fmt::format("scenario {}: no \"id\" (it is left out)", s + 1));
        continue;
      }
      const std::string label = fmt::format("scenario \"{}\"", id);
      if (!ids.insert(id).second)
        add_cai(check, issue_level::error, label + ": the id is used twice");
      if (!item.contains("weight") || !item["weight"].is_number_integer())
        add_cai(check, issue_level::warning, label + ": no whole-number \"weight\" (0: never picked by \"Any\")");
      else if (item["weight"].get<int>() < 0)
        add_cai(check, issue_level::error, label + ": \"weight\" is below 0");
      if (item.value("story", std::string{}).empty())
        add_cai(check, issue_level::warning, label + ": no \"story\"");
      if (!item.contains("pickup") || !item["pickup"].is_object())
        add_cai(check, issue_level::error, label + ": no \"pickup\"");
      else
      {
        const auto&       pickup = item["pickup"];
        const std::string task   = pickup.value("task", std::string{});
        if (!task.empty() && task != k_pickup_task_land && task != k_pickup_task_land_hover)
          add_cai(check, issue_level::error, fmt::format("{}: pickup \"task\" is \"{}\" (\"land\" or \"land_hover\")", label, task));
        const std::string way = pickup.value("way", std::string("road"));
        if (way != "road" && way != "trail" && way != "piste")
          add_cai(check, issue_level::warning, fmt::format("{}: pickup \"way\" is \"{}\" (Generate knows road, trail, piste)", label, way));
      }
      if (item.contains("calls"))
      {
        const auto& calls = item["calls"];
        if (!calls.is_array() || calls.size() != 2 || !calls[0].is_number_integer() || !calls[1].is_number_integer())
          add_cai(check, issue_level::error, label + ": \"calls\" must be [lowest, highest] (whole numbers)");
        else if (calls[0].get<int>() < 1 || calls[1].get<int>() < calls[0].get<int>())
          add_cai(check, issue_level::warning, label + ": \"calls\": the lowest is at least 1 and not above the highest");
      }
    }
  }
}

// the references between the parts, on what the plugin read
void check_references_cai(const scenario_data& data, template_check& check)
{
  std::set<std::string> scenes_used;
  std::set<std::string> pools_used;
  for (const auto& made : data.scenarios)
  {
    const std::string label = fmt::format("scenario \"{}\"", made.id);
    if (!made.pickup.filter.empty() && data.filters.find(made.pickup.filter) == data.filters.end())
      add_cai(check, issue_level::error, fmt::format("{}: filter \"{}\" is not in \"filters\"", label, made.pickup.filter));
    if (made.pickup.scenes.empty())
      add_cai(check, issue_level::warning, label + ": no scenes (a plain pick-up, no 3D objects)");
    for (const auto& scene : made.pickup.scenes)
    {
      scenes_used.insert(scene);
      if (data.scenes.find(scene) == data.scenes.end())
        add_cai(check, issue_level::error, fmt::format("{}: scene \"{}\" is not in \"scenes\"", label, scene));
    }
  }
  auto lmbda_pools = [&](const std::vector<scene_variant>& variants, const std::string& where) {
    for (const auto& variant : variants)
      for (const auto& object : variant)
      {
        pools_used.insert(object.pool);
        if (data.pools.find(object.pool) == data.pools.end())
          add_cai(check, issue_level::error, fmt::format("{}: object \"{}\": pool \"{}\" is not in \"pools\"", where, object.name, object.pool));
      }
  };
  for (const auto& [name, variants] : data.scenes)
    lmbda_pools(variants, fmt::format("scene \"{}\"", name));
  lmbda_pools(data.hospital_scene, "hospital_scene");
  for (const auto& [name, variants] : data.scenes)
    if (scenes_used.count(name) == 0)
      add_cai(check, issue_level::warning, fmt::format("scene \"{}\" is not used by any scenario", name));
  for (const auto& [name, files] : data.pools)
    if (pools_used.count(name) == 0)
      add_cai(check, issue_level::warning, fmt::format("pool \"{}\" is not used by any scene", name));
  int total_weight = 0;
  for (const auto& made : data.scenarios)
    total_weight += std::max(0, made.weight);
  if (total_weight == 0)
    add_cai(check, issue_level::warning, "every weight is 0: \"Any\" picks nothing by weight");
}

} // namespace

// ---------------------------------------------------------------- X-Plane folders

bool is_xplane_folder_cai(const std::filesystem::path& folder)
{
  std::error_code error;
  return std::filesystem::is_directory(folder / "Resources", error) && std::filesystem::is_directory(folder / "Custom Scenery", error);
}

std::vector<std::filesystem::path> xplane_installs_cai(const std::optional<std::filesystem::path>& install_file)
{
  std::vector<std::filesystem::path> files;
  if (install_file)
    files.push_back(*install_file);
  else
  {
#if defined(_WIN32)
    if (const char* local = std::getenv("LOCALAPPDATA"))
      files.push_back(util::from_utf8_cai(local) / k_xplane_install_file);
#elif defined(__APPLE__)
    if (const char* home = std::getenv("HOME"))
      files.push_back(util::from_utf8_cai(home) / "Library" / "Preferences" / k_xplane_install_file);
#else
    if (const char* home = std::getenv("HOME"))
      files.push_back(util::from_utf8_cai(home) / ".x-plane" / k_xplane_install_file);
#endif
  }
  std::vector<std::filesystem::path> found;
  for (const auto& file : files)
  {
    bool       ok   = false;
    const auto text = read_text_cai(file, ok);
    std::istringstream lines(text);
    std::string        line;
    while (std::getline(lines, line))
    {
      line = trim_cai(line);
      if (line.empty())
        continue;
      const auto folder = util::from_utf8_cai(line);
      if (is_xplane_folder_cai(folder) && std::find(found.begin(), found.end(), folder) == found.end())
        found.push_back(folder);
    }
  }
  return found;
}

// ---------------------------------------------------------------- the library

void parse_library_txt_cai(std::string_view text, const std::string& pack, const std::filesystem::path& pack_folder, library_index& index)
{
  std::istringstream lines{ std::string(text) };
  std::string        line;
  std::string        region     = k_region_all;
  bool               is_private = false;
  int                number     = 0;
  while (std::getline(lines, line))
  {
    ++number;
    std::string rest    = trim_cai(line);
    if (rest.empty() || rest[0] == '#')
      continue;
    const std::string word = next_word_cai(rest);
    if (word == "REGION")
    {
      region = next_word_cai(rest);
      if (region.empty())
        region = k_region_all;
      continue;
    }
    if (word == "PRIVATE" || word == "PUBLIC")
    {
      is_private = word == "PRIVATE";
      continue;
    }
    // EXPORT_EXCLUDE exports too, and the packs below this one (read later) no longer give the path
    const bool is_export = word == "EXPORT" || word == "EXPORT_EXTEND" || word == "EXPORT_BACKUP" || word == "EXPORT_EXCLUDE";
    const bool is_ratio  = word == "EXPORT_RATIO" || word == "EXPORT_SEASON";
    if (!is_export && !is_ratio)
      continue;   // A, 800, LIBRARY, REGION_DEFINE, REGION_RECT, ...
    if (is_ratio)
      (void)next_word_cai(rest);   // the ratio, or the seasons
    const std::string virtual_path = slashes_cai(next_word_cai(rest));
    const std::string real_path    = slashes_cai(trim_cai(rest));
    if (virtual_path.empty() || real_path.empty())
    {
      index.problems.push_back(fmt::format("{}: line {}: \"{}\" has no path", pack, number, word));
      continue;
    }
    if (const auto excluded = index.excluded.find(virtual_path); excluded != index.excluded.end() && excluded->second != pack)
      continue;
    if (word == "EXPORT_EXCLUDE")
      index.excluded.emplace(virtual_path, pack);
    library_entry entry;
    entry.pack       = pack;
    entry.real_file  = pack_folder / util::from_utf8_cai(real_path);
    entry.kind       = word;
    entry.region     = region;
    entry.is_private = is_private;
    std::error_code error;
    entry.file_exists = std::filesystem::is_regular_file(entry.real_file, error);
    index.paths[virtual_path].push_back(std::move(entry));
  }
}

std::vector<std::filesystem::path> read_scenery_packs_cai(const std::filesystem::path& xplane_folder, std::vector<std::string>& problems,
                                                          std::vector<std::string>* disabled)
{
  std::vector<std::filesystem::path> packs;
  bool                               ok   = false;
  const auto                         text = read_text_cai(xplane_folder / k_scenery_packs_file, ok);
  if (!ok)
  {
    problems.push_back(fmt::format("cannot read {}", k_scenery_packs_file));
    return packs;
  }
  std::istringstream lines(text);
  std::string        line;
  while (std::getline(lines, line))
  {
    std::string       rest = trim_cai(line);
    const std::string word  = next_word_cai(rest);
    const std::string where = slashes_cai(trim_cai(rest));
    if (word == "SCENERY_PACK_DISABLED" && disabled != nullptr && !where.empty())
    {
      auto folder = util::from_utf8_cai(where);
      disabled->push_back(util::to_utf8_cai(folder.filename().empty() ? folder.parent_path().filename() : folder.filename()));
    }
    if (word != "SCENERY_PACK")
      continue;   // SCENERY_PACK_DISABLED, the header lines
    if (where.empty() || where.front() == '*')
      continue;   // *GLOBAL_AIRPORTS*
    auto folder = util::from_utf8_cai(where);
    if (folder.is_relative())
      folder = xplane_folder / folder;
    std::error_code error;
    if (std::filesystem::is_directory(folder, error))
      packs.push_back(folder.lexically_normal());
    else
      problems.push_back(fmt::format("scenery_packs.ini: {} is not a folder", where));
  }
  return packs;
}

library_index build_library_cai(const std::filesystem::path& xplane_folder)
{
  library_index index;
  index.xplane_folder = xplane_folder;
  auto lmbda_pack = [&index](const std::filesystem::path& folder, const std::string& name) {
    bool       ok   = false;
    const auto text = read_text_cai(folder / k_library_file_name, ok);
    if (!ok)
      return;
    parse_library_txt_cai(text, name, folder, index);
    index.packs_read.push_back(name);
  };
  auto lmbda_name = [](const std::filesystem::path& folder) {
    auto name = folder.filename();
    if (name.empty())
      name = folder.parent_path().filename();
    return util::to_utf8_cai(name);
  };

  // Custom Scenery first, in scenery_packs.ini's order (the top wins), then X-Plane's own
  const auto packs = read_scenery_packs_cai(xplane_folder, index.problems, &index.packs_disabled);
  for (const auto& folder : packs)
    lmbda_pack(folder, lmbda_name(folder));

  // a folder that is not in the file yet: X-Plane adds it on its next start (enabled)
  std::error_code error;
  std::set<std::string> listed;
  for (const auto& folder : packs)
    listed.insert(lmbda_name(folder));
  listed.insert(index.packs_disabled.begin(), index.packs_disabled.end());
  for (const auto& item : std::filesystem::directory_iterator(xplane_folder / "Custom Scenery", error))
    if (item.is_directory(error) && listed.count(lmbda_name(item.path())) == 0)
    {
      index.packs_not_listed.push_back(lmbda_name(item.path()));
      lmbda_pack(item.path(), lmbda_name(item.path()));
    }

  std::vector<std::filesystem::path> own;
  for (const auto& item : std::filesystem::directory_iterator(xplane_folder / "Resources" / "default scenery", error))
    if (item.is_directory(error))
      own.push_back(item.path());
  std::sort(own.begin(), own.end());
  for (const auto& folder : own)
    lmbda_pack(folder, "X-Plane: " + lmbda_name(folder));
  return index;
}

const char* object_state_text_cai(object_state state)
{
  switch (state)
  {
    case object_state::found: return "found";
    case object_state::region_only: return "found in some regions only";
    case object_state::private_only: return "private (a plugin cannot use it)";
    case object_state::missing: break;
  }
  return "missing";
}

object_status object_status_cai(const library_index& library, const std::string& file)
{
  object_status status;
  const std::string path = slashes_cai(file);
  if (path.rfind(mission::io::k_random_folder_token, 0) == 0)
  {
    const auto real = library.xplane_folder / "Custom Scenery" / info::k_plugin_id / mission::io::k_random_pack_name
                      / util::from_utf8_cai(path.substr(std::string_view(mission::io::k_random_folder_token).size()));
    std::error_code error;
    status.where = util::to_utf8_cai(real);
    status.state = std::filesystem::is_regular_file(real, error) ? object_state::found : object_state::missing;
    return status;
  }
  const auto found = library.paths.find(path);
  if (found == library.paths.end() || found->second.empty())
    return status;
  bool                     everywhere = false;
  bool                     somewhere  = false;
  std::vector<std::string> packs;
  for (const auto& entry : found->second)
  {
    if (entry.is_private || !entry.file_exists)
      continue;
    (entry.region == k_region_all ? everywhere : somewhere) = true;
    if (std::find(packs.begin(), packs.end(), entry.pack) == packs.end())
      packs.push_back(entry.pack);
  }
  for (std::size_t i = 0; i < packs.size(); ++i)
    status.where += (i == 0 ? "" : ", ") + packs[i];
  if (everywhere)
    status.state = object_state::found;
  else if (somewhere)
    status.state = object_state::region_only;
  else
  {
    const bool any_private = std::any_of(found->second.begin(), found->second.end(), [](const library_entry& e) { return e.is_private; });
    status.state           = any_private ? object_state::private_only : object_state::missing;
    if (!any_private)
      status.where = "in library.txt, but the file is not there";
  }
  return status;
}

// ---------------------------------------------------------------- the JSON check

int template_check::count_cai(issue_level level) const
{
  return static_cast<int>(std::count_if(issues.begin(), issues.end(), [level](const check_issue& issue) { return issue.level == level; }));
}

const char* issue_level_text_cai(issue_level level)
{
  switch (level)
  {
    case issue_level::error: return "error";
    case issue_level::warning: return "warning";
    case issue_level::note: break;
  }
  return "note";
}

template_check check_template_text_cai(std::string_view json_text)
{
  template_check check;
  nlohmann::json doc;
  try
  {
    doc = nlohmann::json::parse(json_text.begin(), json_text.end());
  }
  catch (const nlohmann::json::parse_error& failure)
  {
    // the line and column of the byte where it failed
    const std::size_t at     = std::min<std::size_t>(failure.byte == 0 ? 0 : failure.byte - 1, json_text.size());
    const auto        before = json_text.substr(0, at);
    const auto        line   = std::count(before.begin(), before.end(), '\n') + 1;
    const auto        last   = before.rfind('\n');
    const auto        column = at - (last == std::string_view::npos ? 0 : last + 1) + 1;
    std::string       why    = failure.what();
    if (const auto colon = why.rfind(": "); colon != std::string::npos)
      why = why.substr(colon + 2);
    add_cai(check, issue_level::error, fmt::format("not valid JSON: line {}, column {}: {}", line, column, why));
    return check;
  }
  if (!doc.is_object())
  {
    add_cai(check, issue_level::error, "not valid JSON for a template: the top is not an object");
    return check;
  }
  check_raw_cai(doc, check);
  std::string error;
  check.data = parse_scenario_data_cai(json_text, error);
  if (!check.data)
  {
    add_cai(check, issue_level::error, "the plugin cannot read it: " + error);
    return check;
  }
  check_references_cai(*check.data, check);
  add_cai(check, issue_level::note,
          fmt::format("{} scenarios, {} scenes, {} pools, {} filters{}", check.data->scenarios.size(), check.data->scenes.size(), check.data->pools.size(),
                      check.data->filters.size(), check.data->hospital_scene.empty() ? "" : ", a hospital scene"));
  return check;
}

template_check check_template_file_cai(const std::filesystem::path& file)
{
  bool       ok   = false;
  const auto text = read_text_cai(file, ok);
  if (!ok)
  {
    template_check check;
    add_cai(check, issue_level::error, fmt::format("cannot read {}", util::to_utf8_cai(file)));
    return check;
  }
  auto check = check_template_text_cai(text);
  if (check.data)
    check.data->source_name = util::to_utf8_cai(file.filename());
  return check;
}

// ---------------------------------------------------------------- the 3D objects

std::vector<pool_report> objects_report_cai(const scenario_data& data, const library_index& library)
{
  std::set<std::string> used;
  auto lmbda_used = [&used](const std::vector<scene_variant>& variants) {
    for (const auto& variant : variants)
      for (const auto& object : variant)
        used.insert(object.pool);
  };
  for (const auto& [name, variants] : data.scenes)
    lmbda_used(variants);
  lmbda_used(data.hospital_scene);

  std::vector<pool_report> reports;
  for (const auto& [name, files] : data.pools)
  {
    pool_report report;
    report.pool = name;
    report.used = used.count(name) > 0;
    for (const auto& file : files)
    {
      pool_file_report line{ file, object_status_cai(library, file) };
      if (line.status.state == object_state::found || line.status.state == object_state::region_only)
        ++report.found;
      report.files.push_back(std::move(line));
    }
    reports.push_back(std::move(report));
  }
  return reports;
}

// ---------------------------------------------------------------- the scene sets

scene_set make_scene_set_cai(const scenario_data& data, const set_choice& choice, unsigned int seed, const library_index& library,
                             bool as_in_xplane)
{
  scene_set set;
  set.seed = seed;
  std::mt19937                     rng(seed);
  std::uniform_real_distribution<double> bearing(0.0, 360.0);
  const object_exists_fn           exists = as_in_xplane ? object_exists_fn([&library](const std::string& file) {
    const auto state = object_status_cai(library, file).state;
    return state == object_state::found || state == object_state::region_only;
  })
                                                         : object_exists_fn{};
  const engine::geo_point spot{ k_set_spot_lat, k_set_spot_lon };
  const scenario*         used = nullptr;
  if (choice.source == set_source::hospital)
  {
    set.scene_name = "hospital_scene";
    set.objects    = place_scene_cai(data.hospital_scene, data, spot.lat, spot.lon, std::nullopt, rng, exists);
    return set;
  }
  set.road_bearing_deg = bearing(rng);
  if (choice.source == set_source::scene)
    set.scene_name = choice.name;
  else
  {
    for (const auto& made : data.scenarios)
      if (made.id == choice.name)
        used = &made;
    if (used == nullptr || used->pickup.scenes.empty())
      return set;
    std::uniform_int_distribution<std::size_t> pick_name(0, used->pickup.scenes.size() - 1);
    set.scene_name = used->pickup.scenes[pick_name(rng)];
  }
  const auto found = data.scenes.find(set.scene_name);
  if (found == data.scenes.end())
    return set;
  set.objects = place_scene_cai(found->second, data, spot.lat, spot.lon, set.road_bearing_deg, rng, exists);
  // as Generate: the scene stays near its spot; the hover spot beside it
  const bool wild = used != nullptr && (used->pickup.way == "trail" || used->pickup.way == "piste");
  if (as_in_xplane)
    set.note = cap_scene_cai(set.objects, spot, wild, nullptr);
  bool hovers = wild;
  if (used != nullptr && used->pickup.task == k_pickup_task_land)
    hovers = false;
  if (used != nullptr && used->pickup.task == k_pickup_task_land_hover)
    hovers = true;
  if (hovers)
  {
    const auto at  = hover_spot_cai(spot, set.objects, set.road_bearing_deg);
    set.hover_spot = geo_point_ll{ at.lat, at.lon };
  }
  return set;
}

local_xy local_xy_m_cai(double spot_lat, double spot_lon, double lat, double lon)
{
  return { (lon - spot_lon) * k_metres_per_deg_lon * std::cos(spot_lat * k_deg_to_rad), (lat - spot_lat) * k_metres_per_deg_lat };
}

pool_kind pool_kind_cai(std::string_view pool_name)
{
  std::string name(pool_name);
  std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  auto lmbda_has = [&name](std::initializer_list<const char*> words) {
    return std::any_of(words.begin(), words.end(), [&name](const char* word) { return name.find(word) != std::string::npos; });
  };
  if (lmbda_has({ "truck", "trailer", "semi", "bus", "lifter" }))
    return pool_kind::big_vehicle;
  if (lmbda_has({ "car", "ambulance", "van", "vehicle", "civil" }))
    return pool_kind::car;
  if (lmbda_has({ "debris", "stretcher", "medevac", "equipment", "backpack", "cpr" }))
    return pool_kind::small_item;
  if (lmbda_has({ "police", "man", "women", "woman", "kid", "crew", "paramedic", "onlooker", "casualty", "rescue", "traveler", "mechanic",
                  "people", "teen", "gesture" }))
    return pool_kind::person;
  return pool_kind::other;
}

double pool_kind_radius_m_cai(pool_kind kind)
{
  switch (kind)
  {
    case pool_kind::person: return 1.0;
    case pool_kind::small_item: return 0.8;
    case pool_kind::car: return 2.4;
    case pool_kind::big_vehicle: return 5.0;
    case pool_kind::other: break;
  }
  return 1.5;
}

} // namespace mx::generate
