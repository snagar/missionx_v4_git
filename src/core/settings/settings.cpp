// =====================================================================================
// core/settings/settings.cpp
// Developer: Snagar.Dev
//
// Role:
//   Reads and writes the settings JSON (see settings.hpp).
// =====================================================================================

#include "core/settings/settings.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <system_error>

#include "core/log/log.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::settings
{
namespace
{

using json = nlohmann::ordered_json;

// The keys this version knows (everything else is kept in "extra").
const char* const k_known_keys[] = { "designer_mode", "units",         "missions_folder", "last_mission",
                                     "recent_missions", "windows",     "log_to_xplane", "large_text", "text_size", "outline_sections", "designer_suggest_names", "designer_auto_markers", "designer_problems_size", "show_windows_on_start", "map_cues_designer", "map_cues_flight", "map_cue_show", "designer_preview_open", "map_show_plane", "map_follow_plane", "map_show_markers", "map_show_labels", "map_show_airports", "map_show_strips", "map_show_heliports", "map_show_navaids", "map_show_airways", "map_airways_levels", "map_airways_for_ifr", "map_navaids_detail", "map_show_status_bar", "map_show_ils", "map_show_weather", "forced_plane_type", "nav_data_source", "plate_mode", "plate_paper", "plate_opacity", "plate_cards_scale", "plate_auto_zoom", "plate_tags", "metar_internet", "metar_opt_in", "simbrief_on", "simbrief_pilot_id", "theme", "main_window_size", "deck_auto_hide", "deck_opacity", "deck_folded_opacity", "settle_after_load_sec", "pause_at_mission_end", "generate_route_shape", "generate_route_weights", "generate_last_choices", "generate_step_nm", "plan_route_size", "plan_route_lines", "plan_advanced", "generate_advanced", "plan_map", "plan_map_mode", "plan_on_map_page", "tooltip_style", "tooltip_time", "focus_follows_mouse", "map_flight_targets", "map_targets_visible", "map_move_plane", "move_approach_agl_ft_plane", "move_approach_agl_ft_helo", "overpass_servers", "overpass_only_first", "overpass_tries", "overpass_retry_wait_sec", "overpass_search_limit_sec", "overpass_v3_import_asked", "notes_views", "notes_sync_scroll", "map_show_procedures", "map_procedures_single", "map_airports_detail", "map_small_detail", "map_layer_opacity", "map_layer_order", "log_level", "trace_categories",
                                     "sound_backend", "sound_on_com", "sound_volume", "read_messages_aloud", "marker_show_nm", "nav_bar_folded", "nav_arrow_turn", "nav_chip_folded", "header_show_fps", "header_show_pc_time", "header_show_sim_time", "designer_email", "designer_code" };

// True when "key" is one this version reads.
bool is_known_cai(const std::string& key)
{
  for (const char* k : k_known_keys)
    if (key == k)
      return true;
  return false;
}

// Reads a value of type T when the key is there with the right type.
template <class T>
void read_if_cai(const json& j, const char* key, T& out)
{
  auto it = j.find(key);
  if (it == j.end())
    return;
  if constexpr (std::is_same_v<T, bool>)
  {
    if (it->is_boolean())
      out = it->get<bool>();
  }
  else if constexpr (std::is_same_v<T, int>)
  {
    if (it->is_number_integer())
      out = it->get<int>();
  }
  else if constexpr (std::is_same_v<T, std::string>)
  {
    if (it->is_string())
      out = it->get<std::string>();
  }
  else if constexpr (std::is_floating_point_v<T>)   // build 55: plate_opacity was not read back (no float case)
  {
    if (it->is_number())
      out = it->get<T>();
  }
  else if constexpr (std::is_same_v<T, std::vector<int>>)   // build 93
  {
    if (it->is_array())
    {
      std::vector<int> numbers;
      for (const auto& item : *it)
        if (item.is_number_integer())
          numbers.push_back(item.get<int>());
      out = numbers;
    }
  }
  else
    static_assert(sizeof(T) == 0, "read_if_cai: add this type");
}

// map_cue_show <-> JSON (FIXES M3). Missing keys keep the defaults.
void read_cue_show_cai(const json& j, map_cue_show& s)
{
  if (!j.is_object())
    return;
  read_if_cai(j, "targets", s.targets);
  read_if_cai(j, "mandatory_tasks", s.mandatory_tasks);
  read_if_cai(j, "optional_tasks", s.optional_tasks);
  read_if_cai(j, "rings", s.rings);
  read_if_cai(j, "markers", s.markers);
  read_if_cai(j, "instances", s.instances);
  read_if_cai(j, "triggers", s.triggers);
  read_if_cai(j, "task_lines", s.task_lines);
  read_if_cai(j, "route", s.route);
  read_if_cai(j, "line_px", s.line_px);
  s.line_px = std::clamp(s.line_px, k_map_cue_line_px_min, k_map_cue_line_px_max);
}

json write_cue_show_cai(const map_cue_show& s)
{
  json j          = json::object();
  j["targets"]         = s.targets;
  j["mandatory_tasks"] = s.mandatory_tasks;
  j["optional_tasks"]  = s.optional_tasks;
  j["rings"]           = s.rings;
  j["markers"]         = s.markers;
  j["instances"]       = s.instances;
  j["triggers"]        = s.triggers;
  j["task_lines"]      = s.task_lines;
  j["route"]           = s.route;
  j["line_px"]         = s.line_px;
  return j;
}

} // namespace


// Reads the file. See settings.hpp.
bool settings_data::load_cai(const std::filesystem::path& from, std::string& error)
{
  file = from;

  std::error_code ec;
  if (!std::filesystem::exists(from, ec))
    return true;   // first start: defaults

  try
  {
    // step 1: read and parse
    std::ifstream      in(from, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    const json root = json::parse(ss.str(), nullptr, true, true);
    if (!root.is_object())
    {
      error = "settings: the file is not a JSON object";
      return false;
    }

    // step 2: the known keys
    read_if_cai(root, "designer_mode", designer_mode);
    std::string units_text;
    read_if_cai(root, "units", units_text);
    units = units_text == "imperial" ? unit_system::imperial : unit_system::metric;
    read_if_cai(root, "missions_folder", missions_folder);
    read_if_cai(root, "last_mission", last_mission);
    read_if_cai(root, "log_to_xplane", log_to_xplane);
    // "text_size" (build 12); older files had "large_text": true = Large
    bool large_text = false;
    read_if_cai(root, "large_text", large_text);
    text_size = large_text ? 2 : 1;
    read_if_cai(root, "text_size", text_size);
    if (text_size < 0 || text_size > 3)
      text_size = 1;
    outline_sections.clear();
    if (auto it = root.find("outline_sections"); it != root.end() && it->is_object())
      for (const auto& item : it->items())
        if (item.value().is_boolean())
          outline_sections[item.key()] = item.value().get<bool>();
    read_if_cai(root, "designer_suggest_names", designer_suggest_names);
    read_if_cai(root, "designer_auto_markers", designer_auto_markers);
    read_if_cai(root, "designer_problems_size", designer_problems_size);
    read_if_cai(root, "show_windows_on_start", show_windows_on_start);
    read_if_cai(root, "map_cues_designer", map_cues_designer);
    read_if_cai(root, "map_cues_flight", map_cues_flight);
    read_if_cai(root, "designer_preview_open", designer_preview_open);
    read_if_cai(root, "map_show_plane", map_show_plane);
    read_if_cai(root, "map_follow_plane", map_follow_plane);
    read_if_cai(root, "map_show_markers", map_show_markers);
    read_if_cai(root, "map_show_labels", map_show_labels);
    read_if_cai(root, "map_show_airports", map_show_airports);
    read_if_cai(root, "map_show_strips", map_show_strips);
    read_if_cai(root, "map_show_heliports", map_show_heliports);
    read_if_cai(root, "map_show_navaids", map_show_navaids);
    read_if_cai(root, "map_show_airways", map_show_airways);         // 116 fix5
    read_if_cai(root, "map_airways_levels", map_airways_levels);
    map_airways_levels = std::clamp(map_airways_levels, 1, 3);
    read_if_cai(root, "map_airways_for_ifr", map_airways_for_ifr);
    read_if_cai(root, "map_show_status_bar", map_show_status_bar);
    read_if_cai(root, "map_show_ils", map_show_ils);
    read_if_cai(root, "map_show_weather", map_show_weather);
    read_if_cai(root, "map_navaids_detail", map_navaids_detail);
    read_if_cai(root, "forced_plane_type", forced_plane_type);
    read_if_cai(root, "nav_data_source", nav_data_source);
    read_if_cai(root, "plate_mode", plate_mode);
    read_if_cai(root, "plate_paper", plate_paper);
    read_if_cai(root, "plate_opacity", plate_opacity);
    read_if_cai(root, "plate_cards_scale", plate_cards_scale);
    read_if_cai(root, "plate_auto_zoom", plate_auto_zoom);   // 102 fix15
    read_if_cai(root, "plate_tags", plate_tags);
    read_if_cai(root, "metar_internet", metar_internet);
    // 116 fix3: the internet METAR became opt-in: a setting saved before (the old default, on)
    // is turned off once; the pilot turns it on again if wanted
    if (root.find("metar_opt_in") == root.end())
      metar_internet = false;
    read_if_cai(root, "simbrief_on", simbrief_on);
    read_if_cai(root, "simbrief_pilot_id", simbrief_pilot_id);
    read_if_cai(root, "theme", theme);
    // 102 fix12: read again (X-Plane brings the window back at its last size); the header's button
    // also follows the window's real width
    read_if_cai(root, "main_window_size", main_window_size);
    if (main_window_size != "smaller")
      main_window_size = "normal";
    read_if_cai(root, "deck_auto_hide", deck_auto_hide);
    read_if_cai(root, "deck_opacity", deck_opacity);   // build 88
    read_if_cai(root, "deck_folded_opacity", deck_folded_opacity);   // 112 fix2
    read_if_cai(root, "settle_after_load_sec", settle_after_load_sec);   // 113
    read_if_cai(root, "pause_at_mission_end", pause_at_mission_end);   // build 91
    read_if_cai(root, "generate_route_shape", generate_route_shape);   // build 93
    read_if_cai(root, "generate_last_choices", generate_last_choices);   // 102 fix10
    read_if_cai(root, "generate_step_nm", generate_step_nm);             // 102 fix11
    if (std::find(std::begin(k_generate_step_choices_nm), std::end(k_generate_step_choices_nm), generate_step_nm) == std::end(k_generate_step_choices_nm))
      generate_step_nm = k_default_generate_step_nm;
    read_if_cai(root, "plan_route_size", plan_route_size);   // 103
    plan_route_size = std::clamp(plan_route_size, k_plan_route_size_min, k_plan_route_size_max);
    read_if_cai(root, "plan_route_lines", plan_route_lines);
    read_if_cai(root, "plan_advanced", plan_advanced);   // 109
    read_if_cai(root, "generate_advanced", generate_advanced);   // 110
    // 105: "plan_map_mode"; before it the "plan_map" on / off
    bool old_plan_map = false;
    read_if_cai(root, "plan_map", old_plan_map);
    plan_map_mode = old_plan_map ? k_plan_map_beside : k_plan_map_off;
    read_if_cai(root, "plan_map_mode", plan_map_mode);
    plan_map_mode = std::clamp(plan_map_mode, k_plan_map_off, k_plan_map_full);
    read_if_cai(root, "plan_on_map_page", plan_on_map_page);
    read_if_cai(root, "generate_route_weights", generate_route_weights);
    if (generate_route_weights.size() != 3)
      generate_route_weights = { 25, 70, 5 };
    for (int& weight : generate_route_weights)
      weight = std::clamp(weight, 0, 100);
    deck_opacity = std::clamp(deck_opacity, k_min_deck_opacity, k_max_deck_opacity);
    deck_folded_opacity = std::clamp(deck_folded_opacity, k_min_folded_opacity, k_max_deck_opacity);
    settle_after_load_sec = std::clamp(settle_after_load_sec, 0.0, 20.0);
    read_if_cai(root, "tooltip_style", tooltip_style);
    read_if_cai(root, "tooltip_time", tooltip_time);
    read_if_cai(root, "focus_follows_mouse", focus_follows_mouse);
    read_if_cai(root, "map_flight_targets", map_flight_targets);   // build 87
    read_if_cai(root, "map_targets_visible", map_targets_visible);
    read_if_cai(root, "map_move_plane", map_move_plane);
    read_if_cai(root, "move_approach_agl_ft_plane", move_approach_agl_ft_plane);
    read_if_cai(root, "move_approach_agl_ft_helo", move_approach_agl_ft_helo);
    // build 88: Overpass
    if (auto it = root.find("overpass_servers"); it != root.end() && it->is_array())
    {
      overpass_servers.clear();
      for (const auto& item : *it)
        if (item.is_object() && item.value("url", std::string{}).size() > 0)
          overpass_servers.push_back({ item.value("url", std::string{}), item.value("use", true) });
    }
    read_if_cai(root, "overpass_only_first", overpass_only_first);
    read_if_cai(root, "overpass_tries", overpass_tries);
    read_if_cai(root, "overpass_retry_wait_sec", overpass_retry_wait_sec);
    read_if_cai(root, "overpass_search_limit_sec", overpass_search_limit_sec);
    read_if_cai(root, "overpass_v3_import_asked", overpass_v3_import_asked);
    overpass_tries            = overpass_tries < 1 ? 1 : (overpass_tries > 5 ? 5 : overpass_tries);
    overpass_retry_wait_sec   = overpass_retry_wait_sec < 0 ? 0 : (overpass_retry_wait_sec > 60 ? 60 : overpass_retry_wait_sec);
    overpass_search_limit_sec = overpass_search_limit_sec < 5 ? 5 : (overpass_search_limit_sec > 300 ? 300 : overpass_search_limit_sec);
    read_if_cai(root, "notes_views", notes_views);
    read_if_cai(root, "notes_sync_scroll", notes_sync_scroll);
    read_if_cai(root, "map_show_procedures", map_show_procedures);   // build 55: layers
    read_if_cai(root, "map_procedures_single", map_procedures_single);
    read_if_cai(root, "map_airports_detail", map_airports_detail);
    read_if_cai(root, "map_small_detail", map_small_detail);
    if (auto it = root.find("map_layer_opacity"); it != root.end() && it->is_object())
    {
      map_layer_opacity.clear();
      for (auto o = it->begin(); o != it->end(); ++o)
        if (o.value().is_number())
          map_layer_opacity[o.key()] = o.value().get<float>();
    }
    if (auto it = root.find("map_layer_order"); it != root.end() && it->is_array())
    {
      map_layer_order.clear();
      for (const auto& x : *it)
        if (x.is_string())
          map_layer_order.push_back(x.get<std::string>());
    }
    read_if_cai(root, "log_level", log_level);
    if (auto it = root.find("trace_categories"); it != root.end() && it->is_array())
    {
      trace_categories.clear();
      for (const auto& c : *it)
        if (c.is_string())
          trace_categories.push_back(c.get<std::string>());
    }
    if (auto it = root.find("map_cue_show"); it != root.end() && it->is_object())
    {
      if (auto d = it->find("designer"); d != it->end())
        read_cue_show_cai(*d, map_cue_designer);
      if (auto p = it->find("pilot"); p != it->end())
        read_cue_show_cai(*p, map_cue_pilot);
    }
    if (designer_problems_size < 0 || designer_problems_size > 2)
      designer_problems_size = k_default_designer_problems_size;
    read_if_cai(root, "sound_backend", sound_backend);
    read_if_cai(root, "sound_on_com", sound_on_com);
    read_if_cai(root, "sound_volume", sound_volume);
    read_if_cai(root, "read_messages_aloud", read_messages_aloud);   // build 97
    read_if_cai(root, "marker_show_nm", marker_show_nm);             // build 98
    read_if_cai(root, "nav_bar_folded", nav_bar_folded);             // 98 fix2
    read_if_cai(root, "nav_arrow_turn", nav_arrow_turn);             // 111 fix3
    read_if_cai(root, "nav_chip_folded", nav_chip_folded);
    read_if_cai(root, "header_show_fps", header_show_fps);             // 100 fix1
    read_if_cai(root, "header_show_pc_time", header_show_pc_time);
    read_if_cai(root, "header_show_sim_time", header_show_sim_time);
    read_if_cai(root, "designer_email", designer_email);   // build 100
    read_if_cai(root, "designer_code", designer_code);
    if (std::find(std::begin(k_marker_show_choices_nm), std::end(k_marker_show_choices_nm), marker_show_nm) == std::end(k_marker_show_choices_nm))
      marker_show_nm = k_default_marker_show_nm;
    if (sound_backend != "xplane" && sound_backend != "miniaudio")
      sound_backend = "xplane";
    sound_volume = sound_volume < 0.0 ? 0.0 : (sound_volume > 1.0 ? 1.0 : sound_volume);

    recent_missions.clear();
    if (auto it = root.find("recent_missions"); it != root.end() && it->is_array())
      for (const auto& r : *it)
        if (r.is_string() && recent_missions.size() < k_recent_limit)
          recent_missions.push_back(r.get<std::string>());

    windows.clear();
    if (auto it = root.find("windows"); it != root.end() && it->is_object())
    {
      for (const auto& item : it->items())
      {
        if (!item.value().is_object())
          continue;
        window_geometry g;
        read_if_cai(item.value(), "left", g.left);
        read_if_cai(item.value(), "top", g.top);
        read_if_cai(item.value(), "width", g.width);
        read_if_cai(item.value(), "height", g.height);
        read_if_cai(item.value(), "minimized", g.minimized);
        read_if_cai(item.value(), "maximized", g.maximized);
        read_if_cai(item.value(), "open", g.open);
        windows[item.key()] = g;
      }
    }

    // step 3: keep what this version does not know
    extra = json::object();
    for (const auto& item : root.items())
      if (!is_known_cai(item.key()))
        extra[item.key()] = item.value();
    return true;
  }
  catch (const std::exception& ex)
  {
    error = std::string("settings: cannot read ") + mx::util::to_utf8_cai(from) + ": " + ex.what();
    return false;
  }
}

// Writes the file. See settings.hpp.
bool settings_data::save_cai(std::string& error) const
{
  if (file.empty())
  {
    error = "settings: no file to save to";
    return false;
  }

  try
  {
    // step 1: build the JSON
    json root = json::object();
    root["designer_mode"]   = designer_mode;
    root["units"]           = units == unit_system::imperial ? "imperial" : "metric";
    root["missions_folder"] = missions_folder;
    root["last_mission"]    = last_mission;
    root["recent_missions"] = recent_missions;
    json win = json::object();
    for (const auto& [id, g] : windows)
      win[id] = { { "left", g.left }, { "top", g.top },           { "width", g.width },
                  { "height", g.height }, { "minimized", g.minimized }, { "open", g.open },
                  { "maximized", g.maximized } };
    root["windows"]       = win;
    root["log_to_xplane"] = log_to_xplane;
    root["text_size"]     = text_size;
    root["outline_sections"] = outline_sections;
    root["designer_suggest_names"] = designer_suggest_names;
    root["designer_auto_markers"]  = designer_auto_markers;
    root["designer_problems_size"] = designer_problems_size;
    root["show_windows_on_start"]  = show_windows_on_start;
    root["map_cues_designer"]      = map_cues_designer;
    root["map_cues_flight"]        = map_cues_flight;
    root["designer_preview_open"]  = designer_preview_open;
    root["map_show_plane"]         = map_show_plane;
    root["map_follow_plane"]       = map_follow_plane;
    root["map_show_markers"]       = map_show_markers;
    root["map_show_labels"]        = map_show_labels;
    root["map_show_airports"]      = map_show_airports;
    root["map_show_strips"]        = map_show_strips;
    root["map_show_heliports"]     = map_show_heliports;
    root["map_show_navaids"]       = map_show_navaids;
    root["map_show_airways"]       = map_show_airways;      // 116 fix5
    root["map_airways_levels"]     = map_airways_levels;
    root["map_airways_for_ifr"]    = map_airways_for_ifr;
    root["map_show_status_bar"]    = map_show_status_bar;
    root["map_show_ils"]           = map_show_ils;
    root["map_show_weather"]       = map_show_weather;
    root["map_navaids_detail"]     = map_navaids_detail;
    root["forced_plane_type"]      = forced_plane_type;
    root["nav_data_source"]        = nav_data_source;
    root["plate_mode"]             = plate_mode;
    root["plate_paper"]            = plate_paper;
    root["plate_opacity"]          = plate_opacity;
    root["plate_cards_scale"]      = plate_cards_scale;
    root["plate_auto_zoom"]        = plate_auto_zoom;   // 102 fix15
    root["plate_tags"]             = plate_tags;
    root["metar_internet"]         = metar_internet;
    root["metar_opt_in"]           = true;   // 116 fix3: the opt-in question is settled
    root["simbrief_on"]            = simbrief_on;
    root["simbrief_pilot_id"]      = simbrief_pilot_id;   // the user's own file; never in the log
    root["theme"]                  = theme;
    root["main_window_size"]       = main_window_size;
    root["deck_auto_hide"]         = deck_auto_hide;
    root["deck_opacity"]           = deck_opacity;
    root["deck_folded_opacity"]    = deck_folded_opacity;   // 112 fix2
    root["settle_after_load_sec"]  = settle_after_load_sec; // 113
    root["pause_at_mission_end"]   = pause_at_mission_end;   // build 91
    root["generate_route_shape"]   = generate_route_shape;   // build 93
    root["generate_last_choices"]  = generate_last_choices;  // 102 fix10
    root["generate_step_nm"]       = generate_step_nm;       // 102 fix11
    root["plan_route_size"]        = plan_route_size;        // 103
    root["plan_route_lines"]       = plan_route_lines;
    root["plan_advanced"]          = plan_advanced;      // 109
    root["generate_advanced"]      = generate_advanced;  // 110
    root["plan_map_mode"]          = plan_map_mode;
    root["plan_on_map_page"]       = plan_on_map_page;
    root["generate_route_weights"] = generate_route_weights;
    root["tooltip_style"]          = tooltip_style;
    root["tooltip_time"] = tooltip_time;
    root["focus_follows_mouse"] = focus_follows_mouse;
    root["map_flight_targets"]  = map_flight_targets;   // build 87
    root["map_targets_visible"] = map_targets_visible;
    root["map_move_plane"]      = map_move_plane;
    root["move_approach_agl_ft_plane"] = move_approach_agl_ft_plane;
    root["move_approach_agl_ft_helo"]  = move_approach_agl_ft_helo;
    {   // build 88: Overpass
      json servers = json::array();
      for (const auto& server : overpass_servers)
        servers.push_back({ { "url", server.url }, { "use", server.use } });
      root["overpass_servers"]          = servers;
      root["overpass_only_first"]       = overpass_only_first;
      root["overpass_tries"]            = overpass_tries;
      root["overpass_retry_wait_sec"]   = overpass_retry_wait_sec;
      root["overpass_search_limit_sec"] = overpass_search_limit_sec;
      root["overpass_v3_import_asked"]  = overpass_v3_import_asked;
    }
    root["notes_views"] = notes_views;
    root["notes_sync_scroll"] = notes_sync_scroll;
    root["map_show_procedures"]    = map_show_procedures;
    root["map_procedures_single"]  = map_procedures_single;
    root["map_airports_detail"]    = map_airports_detail;
    root["map_small_detail"]       = map_small_detail;
    root["map_layer_opacity"]      = map_layer_opacity;
    root["map_layer_order"]        = map_layer_order;
    root["log_level"]              = log_level;
    root["trace_categories"]       = trace_categories;
    root["map_cue_show"]           = { { "designer", write_cue_show_cai(map_cue_designer) }, { "pilot", write_cue_show_cai(map_cue_pilot) } };
    root["sound_backend"] = sound_backend;
    root["sound_on_com"]  = sound_on_com;
    root["sound_volume"]  = sound_volume;
    root["read_messages_aloud"] = read_messages_aloud;   // build 97
    root["marker_show_nm"]      = marker_show_nm;        // build 98
    root["nav_bar_folded"]      = nav_bar_folded;        // 98 fix2
    root["nav_arrow_turn"]      = nav_arrow_turn;        // 111 fix3
    root["nav_chip_folded"]     = nav_chip_folded;
    root["header_show_fps"]      = header_show_fps;       // 100 fix1
    root["header_show_pc_time"]  = header_show_pc_time;
    root["header_show_sim_time"] = header_show_sim_time;
    if (!designer_code.empty())   // build 100: only when there is one
    {
      root["designer_email"] = designer_email;
      root["designer_code"]  = designer_code;
    }
    for (const auto& item : extra.items())
      root[item.key()] = item.value();

    // step 2: temp file, then rename
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    std::filesystem::path tmp = file;
    tmp += ".tmp";
    {
      std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
      if (!out)
      {
        error = "settings: cannot write " + mx::util::to_utf8_cai(tmp);
        return false;
      }
      out << root.dump(2, ' ', false, json::error_handler_t::replace) << "\n";
    }
    std::filesystem::rename(tmp, file, ec);
    if (ec)
    {
      std::filesystem::remove(file, ec);
      std::filesystem::rename(tmp, file, ec);
      if (ec)
      {
        error = "settings: cannot replace " + mx::util::to_utf8_cai(file) + ": " + ec.message();
        return false;
      }
    }
    return true;
  }
  catch (const std::exception& ex)
  {
    error = std::string("settings: cannot save: ") + ex.what();
    return false;
  }
}

// Puts a mission file first in the recent list. See settings.hpp.
void settings_data::add_recent_cai(const std::string& mission_file)
{
  std::erase(recent_missions, mission_file);
  recent_missions.insert(recent_missions.begin(), mission_file);
  if (recent_missions.size() > k_recent_limit)
    recent_missions.resize(k_recent_limit);
  last_mission = mission_file;
}

void apply_log_cai(const settings_data& s)
{
  auto lvl = mx::log::level_from_key_cai(s.log_level);
  if (static_cast<int>(lvl) < static_cast<int>(mx::log::default_level_cai()))
    lvl = mx::log::default_level_cai();   // a Debug build keeps "debug"
  mx::log::set_level_cai(lvl);
  unsigned mask = 0;
  for (const auto& key : s.trace_categories)
    for (const auto cat : mx::log::k_trace_cats)
      if (key == mx::log::trace_cat_key_cai(cat))
        mask |= static_cast<unsigned>(cat);
  mx::log::set_trace_categories_cai(mask);
}

} // namespace mx::settings
