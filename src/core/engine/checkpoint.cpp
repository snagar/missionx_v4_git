// =====================================================================================
// core/engine/checkpoint.cpp
// Developer: Snagar.Dev
//
// Role:
//   Checkpoint files (see checkpoint.hpp). JSON with nlohmann::ordered_json; unknown
//   keys are ignored, missing keys keep their defaults (a newer file still loads).
// =====================================================================================

#include "core/engine/checkpoint.hpp"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <fstream>

#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include "core/util/utf8_path.hpp"

namespace mx::engine
{
namespace
{

using json   = nlohmann::ordered_json;
namespace mm = mx::mission;

json value_to_json_cai(const mm::value& v)
{
  switch (v.type)
  {
    case mm::value::kind::boolean: return v.b;
    case mm::value::kind::integer: return v.i;
    case mm::value::kind::number:  return v.d;
    case mm::value::kind::text:    return v.s;
  }
  return nullptr;
}

mm::value value_from_json_cai(const json& j)
{
  if (j.is_boolean())
    return mm::value::make_bool(j.get<bool>());
  if (j.is_number_integer())
    return mm::value::make_int(j.get<std::int64_t>());
  if (j.is_number())
    return mm::value::make_number(j.get<double>());
  return mm::value::make_text(j.is_string() ? j.get<std::string>() : std::string{});
}

template <class T>
void get_cai(const json& j, const char* key, T& out)
{
  if (j.contains(key) && !j.at(key).is_null())
    out = j.at(key).get<T>();
}

json opt_cai(const std::optional<double>& v)
{
  return v ? json(*v) : json(nullptr);
}

std::optional<double> opt_from_cai(const json& j, const char* key)
{
  if (!j.contains(key) || !j.at(key).is_number())
    return std::nullopt;
  return j.at(key).get<double>();
}

} // namespace

std::string now_text_cai()
{
  const auto t  = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
  std::tm    tm{};
#ifdef _WIN32
  localtime_s(&tm, &t);
#else
  localtime_r(&t, &tm);
#endif
  return fmt::format("{:04}-{:02}-{:02} {:02}:{:02}:{:02}", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
}

std::string checkpoint_name_cai(const std::string& mission_id)
{
  std::string t = now_text_cai();
  std::replace(t.begin(), t.end(), ' ', '_');
  t.erase(std::remove(t.begin(), t.end(), '-'), t.end());
  t.erase(std::remove(t.begin(), t.end(), ':'), t.end());
  return (mission_id.empty() ? std::string("mission") : mission_id) + "_" + t + ".json";
}

bool save_checkpoint_cai(const std::filesystem::path& file, const checkpoint_file& c, std::string& error)
{
  json j;
  j["format"]        = c.format;
  j["mission_id"]    = c.mission_id;
  j["mission_title"] = c.mission_title;
  j["mission_file"]  = c.mission_file;
  j["saved_at"]      = c.saved_at;
  j["plane"]         = { { "lat", c.plane.lat }, { "lon", c.plane.lon }, { "elev_m", c.plane.elev_m }, { "agl_m", c.plane.agl_m },
                         { "heading_deg", c.plane.heading_deg }, { "ground_speed_mps", c.plane.ground_speed_mps }, { "on_ground", c.plane.on_ground } };
  j["datarefs"]      = c.datarefs;

  const auto& r = c.runner;
  json        rj;
  rj["state"]       = static_cast<int>(r.state);
  rj["elapsed_sec"] = r.elapsed_sec;
  rj["active_leg"]  = r.active_leg;
  rj["plane_at_start"] = { { "lat", r.plane_at_start.lat }, { "lon", r.plane_at_start.lon }, { "heading_deg", r.plane_heading_at_start } };
  rj["legs"] = json::array();
  for (const auto& ls : r.legs)
  {
    json lj = { { "id", ls.id }, { "state", static_cast<int>(ls.state) }, { "revealed", ls.revealed }, { "start_sec", ls.start_time },
                { "end_sec", ls.end_time }, { "plane_lat", ls.plane_at_start.lat }, { "plane_lon", ls.plane_at_start.lon },
                { "plane_heading_deg", ls.plane_heading_at_start }, { "tasks", json::array() } };
    for (const auto& ts : ls.tasks)
      lj["tasks"].push_back({ { "id", ts.id }, { "state", static_cast<int>(ts.state) }, { "hold_start_sec", opt_cai(ts.hold_start) },
                              { "land_start_sec", opt_cai(ts.land_start) }, { "done_sec", ts.done_at } });
    rj["legs"].push_back(lj);
  }
  rj["triggers"] = json::array();
  for (const auto& t : r.triggers)
    rj["triggers"].push_back({ { "id", t.id }, { "inside", t.inside }, { "fire_count", t.fire_count } });
  rj["variables"] = json::object();
  for (const auto& [k, v] : r.variables)
    rj["variables"][k] = value_to_json_cai(v);
  rj["messages"] = r.messages;
  rj["scores"]   = json::object();
  for (const auto& [k, v] : r.scores)
    rj["scores"][k] = { v[0], v[1], v[2] };
  rj["legs_ended_here"] = r.legs_ended_here;   // build 92
  rj["events"] = json::array();
  for (const auto& e : r.events)
    rj["events"].push_back({ e.time_sec, e.text });
  j["runner"] = rj;

  std::error_code ec;
  std::filesystem::create_directories(file.parent_path(), ec);
  const auto tmp = file.string() + ".tmp";
  {
    std::ofstream out(mx::util::from_utf8_cai(tmp), std::ios::binary);
    if (!out)
    {
      error = "cannot write " + mx::util::to_utf8_cai(file);
      return false;
    }
    out << j.dump(2);
  }
  std::filesystem::rename(mx::util::from_utf8_cai(tmp), file, ec);
  if (ec)
  {
    error = ec.message();
    return false;
  }
  return true;
}

bool load_checkpoint_cai(const std::filesystem::path& file, checkpoint_file& c, std::string& error)
{
  std::ifstream in(file, std::ios::binary);
  if (!in)
  {
    error = "cannot open " + mx::util::to_utf8_cai(file);
    return false;
  }
  json j = json::parse(in, nullptr, false);
  if (j.is_discarded() || !j.is_object())
  {
    error = "not a checkpoint file (not JSON)";
    return false;
  }
  get_cai(j, "format", c.format);
  if (c.format > k_checkpoint_format)
  {
    error = "the checkpoint was written by a newer Mission-X";
    return false;
  }
  get_cai(j, "mission_id", c.mission_id);
  get_cai(j, "mission_title", c.mission_title);
  get_cai(j, "mission_file", c.mission_file);
  get_cai(j, "saved_at", c.saved_at);
  if (j.contains("plane"))
  {
    const auto& p = j["plane"];
    get_cai(p, "lat", c.plane.lat);
    get_cai(p, "lon", c.plane.lon);
    get_cai(p, "elev_m", c.plane.elev_m);
    get_cai(p, "agl_m", c.plane.agl_m);
    get_cai(p, "heading_deg", c.plane.heading_deg);
    get_cai(p, "ground_speed_mps", c.plane.ground_speed_mps);
    get_cai(p, "on_ground", c.plane.on_ground);
  }
  if (j.contains("datarefs") && j["datarefs"].is_object())
    for (const auto& [k, v] : j["datarefs"].items())
      if (v.is_array())
        c.datarefs[k] = v.get<std::vector<double>>();

  if (!j.contains("runner") || !j["runner"].is_object())
  {
    error = "the checkpoint has no mission state";
    return false;
  }
  const auto& rj = j["runner"];
  auto&       r  = c.runner;
  int         st = 1;
  get_cai(rj, "state", st);
  r.state = static_cast<run_state>(std::clamp(st, 0, static_cast<int>(run_state::ended_early)));   // build 86: ended_early
  get_cai(rj, "elapsed_sec", r.elapsed_sec);
  get_cai(rj, "legs_ended_here", r.legs_ended_here);   // build 92
  get_cai(rj, "active_leg", r.active_leg);
  if (rj.contains("plane_at_start"))
  {
    get_cai(rj["plane_at_start"], "lat", r.plane_at_start.lat);
    get_cai(rj["plane_at_start"], "lon", r.plane_at_start.lon);
    get_cai(rj["plane_at_start"], "heading_deg", r.plane_heading_at_start);
  }
  for (const auto& lj : rj.value("legs", json::array()))
  {
    leg_status ls;
    int        s = 0;
    get_cai(lj, "id", ls.id);
    get_cai(lj, "state", s);
    ls.state = static_cast<leg_state>(std::clamp(s, 0, 4));
    get_cai(lj, "revealed", ls.revealed);
    get_cai(lj, "start_sec", ls.start_time);
    get_cai(lj, "end_sec", ls.end_time);
    get_cai(lj, "plane_lat", ls.plane_at_start.lat);
    get_cai(lj, "plane_lon", ls.plane_at_start.lon);
    get_cai(lj, "plane_heading_deg", ls.plane_heading_at_start);
    for (const auto& tj : lj.value("tasks", json::array()))
    {
      task_status ts;
      int         ts_state = 0;
      get_cai(tj, "id", ts.id);
      get_cai(tj, "state", ts_state);
      ts.state      = static_cast<task_state>(std::clamp(ts_state, 0, 3));
      ts.hold_start = opt_from_cai(tj, "hold_start_sec");
      ts.land_start = opt_from_cai(tj, "land_start_sec");
      get_cai(tj, "done_sec", ts.done_at);
      ls.tasks.push_back(ts);
    }
    r.legs.push_back(ls);
  }
  for (const auto& tj : rj.value("triggers", json::array()))
  {
    trigger_status t;
    get_cai(tj, "id", t.id);
    get_cai(tj, "inside", t.inside);
    get_cai(tj, "fire_count", t.fire_count);
    r.triggers.push_back(t);
  }
  if (rj.contains("variables") && rj["variables"].is_object())
    for (const auto& [k, v] : rj["variables"].items())
      r.variables[k] = value_from_json_cai(v);
  get_cai(rj, "messages", r.messages);
  if (rj.contains("scores") && rj["scores"].is_object())
    for (const auto& [k, v] : rj["scores"].items())
      if (v.is_array() && v.size() == 3)
        r.scores[k] = { v[0].get<double>(), v[1].get<double>(), v[2].get<double>() };
  for (const auto& ej : rj.value("events", json::array()))
    if (ej.is_array() && ej.size() == 2)
      r.events.push_back({ ej[0].get<double>(), ej[1].get<std::string>() });
  return true;
}

std::string checkpoint_folder_name_cai(const std::string& mission_id)
{
  std::string name = mission_id.empty() ? std::string("mission") : mission_id;
  for (auto& letter : name)
    if (!std::isalnum(static_cast<unsigned char>(letter)) && letter != '_' && letter != '-' && letter != '.')
      letter = '_';
  return name;
}

std::filesystem::path checkpoint_slot_file_cai(const std::filesystem::path& saves_folder, const std::string& mission_id, int slot)
{
  return saves_folder / checkpoint_folder_name_cai(mission_id) / fmt::format("slot{}.json", slot);
}

namespace
{
// the slot of "slot<N>.json" (0: not a slot file)
int slot_of_cai(const std::filesystem::path& file)
{
  const std::string stem = file.stem().string();
  if (file.extension() != ".json" || stem.size() != 5 || stem.rfind("slot", 0) != 0)
    return 0;
  const int slot = stem[4] - '0';
  return slot >= 1 && slot <= k_checkpoint_slots ? slot : 0;
}

void list_folder_cai(const std::filesystem::path& folder, std::vector<checkpoint_entry>& out)
{
  std::error_code ec;
  for (const auto& f : std::filesystem::directory_iterator(folder, ec))
  {
    const int slot = slot_of_cai(f.path());
    if (!f.is_regular_file() || slot == 0)
      continue;
    checkpoint_file c;
    std::string     error;
    if (!load_checkpoint_cai(f.path(), c, error))
      continue;
    out.push_back({ f.path(), c.mission_id, c.mission_title, c.saved_at, c.runner.elapsed_sec, c.runner.active_leg, slot });
  }
}
} // namespace

std::string save_slot_mark_cai(int last_slot)
{
  return last_slot >= 1 && last_slot <= k_checkpoint_slots ? fmt::format("[{}]", last_slot) : std::string("[ ]");
}

int next_checkpoint_slot_cai(const std::filesystem::path& saves_folder, const std::string& mission_id)
{
  // an empty slot first, else the oldest one
  int         oldest_slot = 1;
  std::string oldest_at;
  for (int slot = 1; slot <= k_checkpoint_slots; ++slot)
  {
    const auto      file = checkpoint_slot_file_cai(saves_folder, mission_id, slot);
    std::error_code ec;
    if (!std::filesystem::is_regular_file(file, ec))
      return slot;
    checkpoint_file c;
    std::string     error;
    if (!load_checkpoint_cai(file, c, error))
      return slot;   // unreadable: use it
    if (oldest_at.empty() || c.saved_at < oldest_at)
    {
      oldest_at   = c.saved_at;
      oldest_slot = slot;
    }
  }
  return oldest_slot;
}

std::vector<checkpoint_entry> list_checkpoints_cai(const std::filesystem::path& folder, const std::string& mission_id)
{
  std::vector<checkpoint_entry> out;
  if (!mission_id.empty())
    list_folder_cai(folder / checkpoint_folder_name_cai(mission_id), out);
  else
  {
    std::error_code ec;
    for (const auto& f : std::filesystem::directory_iterator(folder, ec))
      if (f.is_directory())
        list_folder_cai(f.path(), out);
  }
  std::sort(out.begin(), out.end(), [](const checkpoint_entry& a, const checkpoint_entry& b) { return a.saved_at > b.saved_at; });
  return out;
}

} // namespace mx::engine
