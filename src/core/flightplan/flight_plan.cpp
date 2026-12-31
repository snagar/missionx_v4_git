// =====================================================================================
// src/core/flightplan/flight_plan.cpp
// Developer: Snagar.Dev
//
// Role: see flight_plan.hpp (build 103).
// =====================================================================================

#include "core/flightplan/flight_plan.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <fstream>
#include <sstream>

#include <fmt/format.h>

#include "core/info.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::flightplan
{

namespace
{

nlohmann::json airport_json_cai(const plan_airport& airport)
{
  return { { "icao", airport.icao }, { "runway", airport.runway } };
}

plan_airport airport_from_json_cai(const nlohmann::json& doc, const char* key)
{
  plan_airport airport;
  if (doc.contains(key) && doc[key].is_object())
  {
    airport.icao   = doc[key].value("icao", std::string{});
    airport.runway = doc[key].value("runway", std::string{});
  }
  return airport;
}

std::string stage_notes_cai(const nlohmann::json& stages, const char* key)
{
  if (stages.is_object() && stages.contains(key) && stages[key].is_object())
    return stages[key].value("notes", std::string{});
  return {};
}

std::int64_t file_time_unix_cai(const std::filesystem::path& file)
{
  std::error_code error;
  const auto      written = std::filesystem::last_write_time(file, error);
  if (error)
    return 0;
  const auto system = std::chrono::time_point_cast<std::chrono::seconds>(written - std::filesystem::file_time_type::clock::now()
                                                                         + std::chrono::system_clock::now());
  return static_cast<std::int64_t>(system.time_since_epoch().count());
}

} // namespace

nlohmann::json plan_to_json_cai(const flight_plan& plan)
{
  nlohmann::json doc;
  doc["format"]      = k_plan_format;
  doc["made_with"]   = plan.made_with.empty() ? mx::info::short_version_text_cai() : plan.made_with;
  doc["source"]      = plan.source;
  doc["airac"]       = plan.airac;
  doc["from"]        = airport_json_cai(plan.from);
  doc["to"]          = airport_json_cai(plan.to);
  doc["alternate"]   = airport_json_cai(plan.alternate);
  doc["kind"]        = plan.kind;
  doc["route"]       = plan.route;
  doc["cruise_ft"]   = plan.cruise_ft;
  doc["departure_z"] = plan.departure_z;
  doc["stages"]      = { { "takeoff", { { "notes", plan.takeoff.notes } } },
                         { "cruise", { { "notes", plan.cruise.notes } } },
                         { "descent", { { "notes", plan.descent.notes } } } };
  doc["simbrief"]    = plan.simbrief.is_object() ? plan.simbrief : nlohmann::json::object();
  return doc;
}

std::optional<flight_plan> plan_from_json_cai(const nlohmann::json& doc, std::string& error)
{
  if (!doc.is_object())
  {
    error = "not a flight plan (the top is not an object)";
    return std::nullopt;
  }
  if (!doc.contains("format") || !doc["format"].is_number_integer() || doc["format"].get<int>() != k_plan_format)
  {
    error = fmt::format("not a flight plan of format {}", k_plan_format);
    return std::nullopt;
  }
  flight_plan plan;
  plan.made_with   = doc.value("made_with", std::string{});
  plan.source      = doc.value("source", std::string(k_source_user));
  plan.airac       = doc.value("airac", std::string{});
  plan.from        = airport_from_json_cai(doc, "from");
  plan.to          = airport_from_json_cai(doc, "to");
  plan.alternate   = airport_from_json_cai(doc, "alternate");
  plan.kind        = doc.value("kind", std::string{});
  plan.route       = doc.value("route", std::string{});
  plan.cruise_ft   = doc.contains("cruise_ft") && doc["cruise_ft"].is_number() ? doc["cruise_ft"].get<int>() : 0;
  plan.departure_z = doc.value("departure_z", std::string{});
  const auto stages = doc.contains("stages") ? doc["stages"] : nlohmann::json::object();
  plan.takeoff.notes = stage_notes_cai(stages, "takeoff");
  plan.cruise.notes  = stage_notes_cai(stages, "cruise");
  plan.descent.notes = stage_notes_cai(stages, "descent");
  if (doc.contains("simbrief") && doc["simbrief"].is_object())
    plan.simbrief = doc["simbrief"];
  return plan;
}

bool save_plan_cai(const std::filesystem::path& file, const flight_plan& plan, std::string& error)
{
  std::error_code fs_error;
  std::filesystem::create_directories(file.parent_path(), fs_error);
  // write next to it, then replace: a crash never leaves half a file
  const auto    temp = std::filesystem::path(file).concat(".tmp");
  {
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    if (!out)
    {
      error = fmt::format("cannot write {}", mx::util::to_utf8_cai(temp));
      return false;
    }
    out << plan_to_json_cai(plan).dump(2) << '\n';
    if (!out)
    {
      error = fmt::format("cannot write {}", mx::util::to_utf8_cai(temp));
      return false;
    }
  }
  std::filesystem::rename(temp, file, fs_error);
  if (fs_error)
  {
    error = fmt::format("cannot replace {}: {}", mx::util::to_utf8_cai(file), fs_error.message());
    return false;
  }
  return true;
}

std::optional<flight_plan> load_plan_cai(const std::filesystem::path& file, std::string& error)
{
  std::ifstream in(file, std::ios::binary);
  if (!in)
  {
    error = fmt::format("cannot read {}", mx::util::to_utf8_cai(file));
    return std::nullopt;
  }
  const auto doc = nlohmann::json::parse(in, nullptr, false);
  if (doc.is_discarded())
  {
    error = fmt::format("{} is not valid JSON", mx::util::to_utf8_cai(file.filename()));
    return std::nullopt;
  }
  return plan_from_json_cai(doc, error);
}

bool plan_file_name_ok_cai(const std::string& name)
{
  if (name.empty() || name.size() > k_plan_name_max || name.front() == '.' || name.front() == ' ' || name.back() == ' ')
    return false;
  std::string lower = name;
  std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  if (lower == k_current_plan_name)
    return false;
  return std::all_of(name.begin(), name.end(), [](unsigned char c) {
    return std::isalnum(c) != 0 || c == ' ' || c == '-' || c == '_' || c == '.' || c >= 0x80;   // letters of any language (UTF-8)
  });
}

std::filesystem::path plans_folder_cai(const std::filesystem::path& missions_folder)
{
  return missions_folder / k_plans_folder_name;
}

std::filesystem::path plan_file_cai(const std::filesystem::path& plans_folder, const std::string& name)
{
  return plans_folder / mx::util::from_utf8_cai(name + k_plan_extension);
}

std::vector<plan_summary> list_plans_cai(const std::filesystem::path& plans_folder)
{
  std::vector<plan_summary> plans;
  std::error_code           error;
  for (const auto& item : std::filesystem::directory_iterator(plans_folder, error))
  {
    if (!item.is_regular_file(error) || item.path().extension() != k_plan_extension)
      continue;
    const std::string name = mx::util::to_utf8_cai(item.path().stem());
    if (name == k_current_plan_name)
      continue;
    plan_summary summary;
    summary.name       = name;
    summary.file       = item.path();
    summary.saved_unix = file_time_unix_cai(item.path());
    std::string load_error;
    if (const auto plan = load_plan_cai(item.path(), load_error))
    {
      summary.from   = plan->from.icao;
      summary.to     = plan->to.icao;
      summary.kind   = plan->kind;
      summary.source = plan->source;
    }
    else
      summary.readable = false;
    plans.push_back(std::move(summary));
  }
  std::sort(plans.begin(), plans.end(), [](const plan_summary& a, const plan_summary& b) {
    return a.saved_unix != b.saved_unix ? a.saved_unix > b.saved_unix : a.name < b.name;
  });
  return plans;
}

bool delete_plan_cai(const std::filesystem::path& plans_folder, const std::string& name, std::string& error)
{
  if (name.empty() || name == k_current_plan_name || name.find_first_of("/\\") != std::string::npos)
  {
    error = "not a saved plan's name";
    return false;
  }
  std::error_code fs_error;
  if (!std::filesystem::remove(plan_file_cai(plans_folder, name), fs_error))
  {
    error = fs_error ? fs_error.message() : std::string("no such plan");
    return false;
  }
  return true;
}

void put_metar_in_notes_cai(std::string& notes, const std::string& metar)
{
  auto lmbda_words = [](const std::string& line) {
    std::istringstream in(line);
    std::string        first, second;
    in >> first >> second;
    return std::pair<std::string, std::string>(first, second);
  };
  auto lmbda_is_time = [](const std::string& word) {   // "301853Z"
    return word.size() == 7 && word.back() == 'Z'
           && std::all_of(word.begin(), word.end() - 1, [](unsigned char ch) { return std::isdigit(ch) != 0; });
  };
  // 108 fix5: one line: SimBrief's METARs have line breaks inside; spaces squeezed
  std::string one_line;
  for (const char ch : metar)
  {
    const char c = (ch == '\n' || ch == '\r' || ch == '\t') ? ' ' : ch;
    if (c != ' ' || (!one_line.empty() && one_line.back() != ' '))
      one_line += c;
  }
  while (!one_line.empty() && one_line.back() == ' ')
    one_line.pop_back();
  const auto [icao, time] = lmbda_words(one_line);
  if (icao.empty() || !lmbda_is_time(time))
    return;   // not a METAR
  std::string        kept;
  std::istringstream lines(notes);
  std::string        line;
  while (std::getline(lines, line))
  {
    const auto [first, second] = lmbda_words(line);
    if (first == icao && lmbda_is_time(second))
      continue;   // the older METAR of this airport
    kept += line + "\n";
  }
  while (!kept.empty() && (kept.back() == '\n' || kept.back() == ' '))
    kept.pop_back();
  notes = kept.empty() ? one_line : kept + "\n" + one_line;
}

} // namespace mx::flightplan
