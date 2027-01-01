// =====================================================================================
// core/mission/io/json_read.cpp
// Developer: Snagar.Dev
//
// Role:
//   Reads every part of a mission file into the model structs (see json_read.hpp).
//
// Flow inside this file:
//   read_mission_cai()
//     -> read_info / read_start / read_briefer / read_variables / read_scoring
//     -> read_flight_plan -> read_leg -> read_target / read_markers / read_instances
//                                        read_task -> read_area, read_success
//                                        read_actions -> read_action
//     -> read_triggers / read_messages / read_objects / read_end_mission
//
//   Every read_* helper gets the JSON node and its JSON path, and reports problems
//   with that path. A node with a wrong type is skipped, never thrown.
// =====================================================================================

#include "core/mission/io/json_read.hpp"

#include <cmath>
#include <string>
#include <string_view>

namespace mx::mission::io
{
namespace
{

using json = nlohmann::ordered_json;

// -------------------------------------------------------------------------------------
// Small helpers
// -------------------------------------------------------------------------------------

// True when a key is a comment key ("//", "//2", "//slope", ...).
bool is_comment_key_cai(std::string_view key)
{
  return key.size() >= 2 && key[0] == '/' && key[1] == '/';
}

// Builds a child JSON path. Escapes "~" and "/" as JSON Pointer needs.
std::string child_path_cai(const std::string& path, std::string_view key)
{
  std::string out = path;
  out += '/';
  for (char c : key)
  {
    if (c == '~')
      out += "~0";
    else if (c == '/')
      out += "~1";
    else
      out += c;
  }
  return out;
}

// Builds a child JSON path for an array index.
std::string child_path_cai(const std::string& path, std::size_t index)
{
  return path + "/" + std::to_string(index);
}

// Name of a JSON type, for error texts.
std::string type_name_cai(const json& j)
{
  return std::string(j.type_name());
}

// Collects the "//" keys of an object. "before_key" is the next normal key.
comment_list read_comments_cai(const json& j)
{
  comment_list out;
  if (!j.is_object())
    return out;

  // step 1: collect comments; remember which ones still wait for their next key
  std::size_t waiting_from = 0;
  for (const auto& item : j.items())
  {
    if (is_comment_key_cai(item.key()))
    {
      comment c;
      c.key  = item.key();
      c.text = item.value().is_string() ? item.value().get<std::string>() : item.value().dump();
      out.push_back(std::move(c));
      continue;
    }

    // step 2: a normal key closes all waiting comments
    for (std::size_t i = waiting_from; i < out.size(); ++i)
      out[i].before_key = item.key();
    waiting_from = out.size();
  }

  // step 3: comments after the last normal key keep an empty before_key (end of object)
  return out;
}

// Reports a wrong type.
void report_type_cai(load_report& rep, const std::string& path, std::string_view expected, const json& got)
{
  rep.add_error(path, "wrong type: expected " + std::string(expected) + ", got " + type_name_cai(got));
}

// Reads an optional string key.
std::optional<std::string> opt_string_cai(const json& j, std::string_view key, const std::string& path, load_report& rep)
{
  auto it = j.find(key);
  if (it == j.end())
    return std::nullopt;
  if (!it->is_string())
  {
    report_type_cai(rep, child_path_cai(path, key), "text", *it);
    return std::nullopt;
  }
  return it->get<std::string>();
}

// Reads a required string key.
std::string req_string_cai(const json& j, std::string_view key, const std::string& path, load_report& rep)
{
  if (j.find(key) == j.end())
  {
    rep.add_error(path, "missing required key '" + std::string(key) + "'");
    return {};
  }
  return opt_string_cai(j, key, path, rep).value_or(std::string{});
}

// Reads an optional number key (integer or floating point).
std::optional<double> opt_number_cai(const json& j, std::string_view key, const std::string& path, load_report& rep)
{
  auto it = j.find(key);
  if (it == j.end())
    return std::nullopt;
  if (!it->is_number())
  {
    report_type_cai(rep, child_path_cai(path, key), "number", *it);
    return std::nullopt;
  }
  return it->get<double>();
}

// Reads a required number key.
double req_number_cai(const json& j, std::string_view key, const std::string& path, load_report& rep)
{
  if (j.find(key) == j.end())
  {
    rep.add_error(path, "missing required key '" + std::string(key) + "'");
    return 0.0;
  }
  return opt_number_cai(j, key, path, rep).value_or(0.0);
}

// Reads a required whole number key. Accepts 4 and 4.0, refuses 4.5.
int req_int_cai(const json& j, std::string_view key, const std::string& path, load_report& rep)
{
  const double v = req_number_cai(j, key, path, rep);
  if (std::floor(v) != v)
  {
    rep.add_error(child_path_cai(path, key), "expected a whole number");
    return 0;
  }
  return static_cast<int>(v);
}

// Reads an optional bool key.
std::optional<bool> opt_bool_cai(const json& j, std::string_view key, const std::string& path, load_report& rep)
{
  auto it = j.find(key);
  if (it == j.end())
    return std::nullopt;
  if (!it->is_boolean())
  {
    report_type_cai(rep, child_path_cai(path, key), "true or false", *it);
    return std::nullopt;
  }
  return it->get<bool>();
}

// Reads an optional array of strings (ids).
std::vector<std::string> opt_string_list_cai(const json& j, std::string_view key, const std::string& path, load_report& rep)
{
  std::vector<std::string> out;
  auto it = j.find(key);
  if (it == j.end())
    return out;

  const std::string p = child_path_cai(path, key);
  if (!it->is_array())
  {
    report_type_cai(rep, p, "array", *it);
    return out;
  }
  for (std::size_t i = 0; i < it->size(); ++i)
  {
    const auto& e = (*it)[i];
    if (e.is_string())
      out.push_back(e.get<std::string>());
    else
      report_type_cai(rep, child_path_cai(p, i), "text", e);
  }
  return out;
}

// Checks that a node is an object, and reports it when not.
bool expect_object_cai(const json& j, const std::string& path, load_report& rep)
{
  if (j.is_object())
    return true;
  report_type_cai(rep, path, "object", j);
  return false;
}

// Reads a JSON scalar into a mission value.
std::optional<value> read_value_cai(const json& j, const std::string& path, load_report& rep)
{
  if (j.is_boolean())
    return value::make_bool(j.get<bool>());
  if (j.is_number_integer())
    return value::make_int(j.get<std::int64_t>());
  if (j.is_number_float())
    return value::make_number(j.get<double>());
  if (j.is_string())
    return value::make_text(j.get<std::string>());
  report_type_cai(rep, path, "true/false, number or text", j);
  return std::nullopt;
}

// -------------------------------------------------------------------------------------
// Basic parts
// -------------------------------------------------------------------------------------

// Reads {"min": .., "max": ..}.
std::optional<value_range> read_range_cai(const json& j, const std::string& path, load_report& rep)
{
  if (!expect_object_cai(j, path, rep))
    return std::nullopt;
  value_range r;
  r.low      = req_number_cai(j, "min", path, rep);
  r.high     = req_number_cai(j, "max", path, rep);
  r.comments = read_comments_cai(j);
  return r;
}

// Reads an optional range key.
std::optional<value_range> opt_range_cai(const json& j, std::string_view key, const std::string& path, load_report& rep)
{
  auto it = j.find(key);
  if (it == j.end())
    return std::nullopt;
  return read_range_cai(*it, child_path_cai(path, key), rep);
}

// Reads text: a string, an array of lines, or {"file": ...}.
std::optional<text_block> read_text_cai(const json& j, const std::string& path, load_report& rep)
{
  text_block t;
  if (j.is_string())
  {
    t.how = text_block::form::single;
    t.lines.push_back(j.get<std::string>());
    return t;
  }
  if (j.is_array())
  {
    t.how = text_block::form::lines;
    for (std::size_t i = 0; i < j.size(); ++i)
    {
      if (j[i].is_string())
        t.lines.push_back(j[i].get<std::string>());
      else
        report_type_cai(rep, child_path_cai(path, i), "text", j[i]);
    }
    return t;
  }
  if (j.is_object())
  {
    t.how      = text_block::form::file;
    t.file     = req_string_cai(j, "file", path, rep);
    t.comments = read_comments_cai(j);
    return t;
  }
  report_type_cai(rep, path, "text, array of lines or {\"file\": ...}", j);
  return std::nullopt;
}

// Reads an optional text key.
std::optional<text_block> opt_text_cai(const json& j, std::string_view key, const std::string& path, load_report& rep)
{
  auto it = j.find(key);
  if (it == j.end())
    return std::nullopt;
  return read_text_cai(*it, child_path_cai(path, key), rep);
}

// Reads a point.
std::optional<point> read_point_cai(const json& j, const std::string& path, load_report& rep)
{
  if (!expect_object_cai(j, path, rep))
    return std::nullopt;
  point p;
  p.lat      = req_number_cai(j, "lat", path, rep);
  p.lon      = req_number_cai(j, "lon", path, rep);
  p.elev_ft  = opt_number_cai(j, "elev_ft", path, rep);
  p.comments = read_comments_cai(j);
  return p;
}

// Reads "north" | "plane_heading".
std::optional<bearing_ref> opt_bearing_ref_cai(const json& j, std::string_view key, const std::string& path, load_report& rep)
{
  auto s = opt_string_cai(j, key, path, rep);
  if (!s)
    return std::nullopt;
  if (*s == "north")
    return bearing_ref::north;
  if (*s == "plane_heading")
    return bearing_ref::plane_heading;
  rep.add_error(child_path_cai(path, key), "expected \"north\" or \"plane_heading\"");
  return std::nullopt;
}

// build 89: "keep": "mission" or "leg"
std::optional<item_keep> opt_keep_cai(const json& j, const std::string& path, load_report& rep)
{
  auto s = opt_string_cai(j, "keep", path, rep);
  if (!s)
    return std::nullopt;
  if (*s == "mission")
    return item_keep::mission;
  if (*s == "leg")
    return item_keep::leg;
  rep.add_error(child_path_cai(path, "keep"), "expected \"mission\" or \"leg\"");
  return std::nullopt;
}

// Reads an "offset" block.
std::optional<position_offset> read_offset_cai(const json& j, const std::string& path, load_report& rep)
{
  if (!expect_object_cai(j, path, rep))
    return std::nullopt;
  position_offset o;
  o.bearing_deg    = opt_number_cai(j, "bearing_deg", path, rep);
  o.bearing_from   = opt_bearing_ref_cai(j, "bearing_from", path, rep);
  o.distance_m     = opt_number_cai(j, "distance_m", path, rep);
  o.plus_wing_span = opt_number_cai(j, "plus_wing_span", path, rep);
  o.comments       = read_comments_cai(j);
  return o;
}

// Reads a position: a point, {"leg_target"}, {"leg", "task"}, {"trigger"} or
// {"plane": true}, each with an optional "offset".
std::optional<center_ref> read_center_cai(const json& j, const std::string& path, load_report& rep)
{
  if (!expect_object_cai(j, path, rep))
    return std::nullopt;

  center_ref c;
  if (auto it = j.find("offset"); it != j.end())
    c.offset = read_offset_cai(*it, child_path_cai(path, "offset"), rep);

  if (j.contains("plane"))
  {
    c.plane    = opt_bool_cai(j, "plane", path, rep).value_or(false);
    c.comments = read_comments_cai(j);
  }
  else if (j.contains("leg_target"))
  {
    c.leg_target = req_string_cai(j, "leg_target", path, rep);
    c.comments   = read_comments_cai(j);
  }
  else if (j.contains("task") || j.contains("leg"))
  {
    task_ref t;
    t.leg      = req_string_cai(j, "leg", path, rep);
    t.task     = req_string_cai(j, "task", path, rep);
    c.task     = std::move(t);
    c.comments = read_comments_cai(j);
  }
  else if (j.contains("trigger"))
  {
    c.trigger  = req_string_cai(j, "trigger", path, rep);
    c.comments = read_comments_cai(j);
  }
  else
  {
    c.at = read_point_cai(j, path, rep);
  }
  return c;
}

// Reads "at": "target" (returns an empty center_ref) or a position.
center_ref read_at_cai(const json& j, const std::string& path, load_report& rep)
{
  if (j.is_string())
  {
    if (j.get<std::string>() != "target")
      rep.add_error(path, "expected \"target\" or a position");
    return center_ref{};
  }
  return read_center_cai(j, path, rep).value_or(center_ref{});
}

// Reads an area (circle or polygon, chosen by "shape").
std::optional<area> read_area_cai(const json& j, const std::string& path, load_report& rep)
{
  if (!expect_object_cai(j, path, rep))
    return std::nullopt;

  area a;
  const std::string shape = req_string_cai(j, "shape", path, rep);
  if (shape == "circle")
  {
    area_circle c;
    if (auto it = j.find("center"); it != j.end())
      c.center = read_center_cai(*it, child_path_cai(path, "center"), rep);
    c.radius_m  = opt_number_cai(j, "radius_m", path, rep);
    c.radius_nm = opt_number_cai(j, "radius_nm", path, rep);
    a.shape     = std::move(c);
  }
  else if (shape == "polygon")
  {
    area_polygon poly;
    if (auto it = j.find("points"); it != j.end() && it->is_array())
    {
      const std::string pp = child_path_cai(path, "points");
      for (std::size_t i = 0; i < it->size(); ++i)
        if (auto p = read_point_cai((*it)[i], child_path_cai(pp, i), rep))
          poly.points.push_back(std::move(*p));
    }
    else
    {
      rep.add_error(path, "missing required key 'points'");
    }
    a.shape = std::move(poly);
  }
  else
  {
    rep.add_error(child_path_cai(path, "shape"), "unknown shape '" + shape + "'");
    return std::nullopt;
  }

  a.agl_ft   = opt_range_cai(j, "agl_ft", path, rep);
  a.elev_ft  = opt_range_cai(j, "elev_ft", path, rep);
  a.comments = read_comments_cai(j);
  return a;
}

// Reads "subject": "plane" | "camera".
std::optional<subject_type> opt_subject_cai(const json& j, const std::string& path, load_report& rep)
{
  auto s = opt_string_cai(j, "subject", path, rep);
  if (!s)
    return std::nullopt;
  if (*s == "plane")
    return subject_type::plane;
  if (*s == "camera")
    return subject_type::camera;
  rep.add_error(child_path_cai(path, "subject"), "unknown subject '" + *s + "'");
  return std::nullopt;
}

// -------------------------------------------------------------------------------------
// Target, markers, instances
// -------------------------------------------------------------------------------------

// Reads a leg target.
target_info read_target_cai(const json& j, const std::string& path, load_report& rep)
{
  target_info t;
  if (!expect_object_cai(j, path, rep))
    return t;
  t.task     = opt_string_cai(j, "task", path, rep).value_or("");
  t.name     = opt_string_cai(j, "name", path, rep);
  t.icao     = icao_upper_cai(opt_string_cai(j, "icao", path, rep));   // FIXES D61
  t.no_help_within_nm = opt_number_cai(j, "no_help_within_nm", path, rep);   // 102 fix12
  // build 92: the ramp to park at
  if (const auto it = j.find("park"); it != j.end())
  {
    const std::string park_path = child_path_cai(path, "park");
    if (expect_object_cai(*it, park_path, rep))
    {
      park_spot park;
      park.lat         = req_number_cai(*it, "lat", park_path, rep);
      park.lon         = req_number_cai(*it, "lon", park_path, rep);
      park.heading_deg = opt_number_cai(*it, "heading_deg", park_path, rep);
      park.name        = opt_string_cai(*it, "name", park_path, rep);
      park.comments    = read_comments_cai(*it);
      t.park           = park;
    }
  }
  t.comments = read_comments_cai(j);
  return t;
}

// Reads one marker (single or ring).
std::optional<marker> read_marker_cai(const json& j, const std::string& path, load_report& rep)
{
  if (!expect_object_cai(j, path, rep))
    return std::nullopt;

  marker m;
  if (auto rit = j.find("ring"); rit != j.end())
  {
    marker_ring r;
    const std::string rp = child_path_cai(path, "ring");
    r.object = req_string_cai(j, "object", path, rep);
    if (auto cit = j.find("center"); cit != j.end())
      r.center = read_center_cai(*cit, child_path_cai(path, "center"), rep);
    if (expect_object_cai(*rit, rp, rep))
    {
      r.radius_m        = req_number_cai(*rit, "radius_m", rp, rep);
      r.count           = req_int_cai(*rit, "count", rp, rep);
      r.above_ground_ft = opt_number_cai(*rit, "above_ground_ft", rp, rep);
    }
    m.kind = std::move(r);
  }
  else
  {
    marker_single s;
    s.object = req_string_cai(j, "object", path, rep);
    if (auto ait = j.find("at"); ait != j.end())
      s.at = read_at_cai(*ait, child_path_cai(path, "at"), rep);
    else
      rep.add_error(path, "missing required key 'at'");
    s.above_ground_ft = opt_number_cai(j, "above_ground_ft", path, rep);
    m.kind = std::move(s);
  }
  m.keep     = opt_keep_cai(j, path, rep);   // build 89
  m.comments = read_comments_cai(j);
  return m;
}

// Reads one instance.
std::optional<instance> read_instance_cai(const json& j, const std::string& path, load_report& rep)
{
  if (!expect_object_cai(j, path, rep))
    return std::nullopt;

  instance in;
  in.id     = req_string_cai(j, "id", path, rep);
  in.object = req_string_cai(j, "object", path, rep);
  if (auto ait = j.find("at"); ait != j.end())
    in.at = read_at_cai(*ait, child_path_cai(path, "at"), rep);
  else
    rep.add_error(path, "missing required key 'at'");
  in.heading_deg     = opt_number_cai(j, "heading_deg", path, rep);
  in.heading_from    = opt_bearing_ref_cai(j, "heading_from", path, rep);
  in.pitch_deg       = opt_number_cai(j, "pitch_deg", path, rep);
  in.roll_deg        = opt_number_cai(j, "roll_deg", path, rep);
  in.above_ground_ft = opt_number_cai(j, "above_ground_ft", path, rep);
  in.show_distance_m = opt_number_cai(j, "show_distance_m", path, rep);
  in.keep            = opt_keep_cai(j, path, rep);   // build 89
  in.comments        = read_comments_cai(j);
  return in;
}

// Reads an array key with a per-item reader. Wrong items are skipped.
template <class T, class Fn>
std::vector<T> read_list_cai(const json& j, std::string_view key, const std::string& path, load_report& rep, Fn lmbda_read_item)
{
  std::vector<T> out;
  auto it = j.find(key);
  if (it == j.end())
    return out;

  const std::string p = child_path_cai(path, key);
  if (!it->is_array())
  {
    report_type_cai(rep, p, "array", *it);
    return out;
  }
  for (std::size_t i = 0; i < it->size(); ++i)
    if (auto item = lmbda_read_item((*it)[i], child_path_cai(p, i), rep))
      out.push_back(std::move(*item));
  return out;
}

// -------------------------------------------------------------------------------------
// Tasks, success, actions
// -------------------------------------------------------------------------------------

// Reads an optional land_hover rule part ("hover" or "land").
std::optional<hover_rule> read_hover_cai(const json& j, const std::string& path, load_report& rep)
{
  if (!expect_object_cai(j, path, rep))
    return std::nullopt;
  hover_rule h;
  h.allowed  = opt_bool_cai(j, "allowed", path, rep);   // 102 fix7
  h.radius_m = opt_number_cai(j, "radius_m", path, rep);
  h.agl_ft   = opt_range_cai(j, "agl_ft", path, rep);
  h.hold_sec = opt_number_cai(j, "hold_sec", path, rep);
  h.comments = read_comments_cai(j);
  return h;
}

// Reads the "land" part of a land_hover task.
std::optional<land_rule> read_land_cai(const json& j, const std::string& path, load_report& rep)
{
  if (!expect_object_cai(j, path, rep))
    return std::nullopt;
  land_rule l;
  l.radius_m = opt_number_cai(j, "radius_m", path, rep);
  l.hold_sec = opt_number_cai(j, "hold_sec", path, rep);
  l.comments = read_comments_cai(j);
  return l;
}

// Reads one task (chosen by "type").
std::optional<task> read_task_cai(const json& j, const std::string& path, load_report& rep)
{
  if (!expect_object_cai(j, path, rep))
    return std::nullopt;

  task t;
  t.id         = req_string_cai(j, "id", path, rep);
  t.mandatory  = opt_bool_cai(j, "mandatory", path, rep);
  t.depends_on = opt_string_list_cai(j, "depends_on", path, rep);
  t.comments   = read_comments_cai(j);

  const std::string type = req_string_cai(j, "type", path, rep);
  if (type == "location")
  {
    task_location loc;
    loc.subject = opt_subject_cai(j, path, rep);
    if (auto it = j.find("area"); it != j.end())
    {
      if (auto a = read_area_cai(*it, child_path_cai(path, "area"), rep))
        loc.where = std::move(*a);
    }
    else
    {
      rep.add_error(path, "missing required key 'area'");
    }
    loc.on_ground = opt_bool_cai(j, "on_ground", path, rep);
    loc.hold_sec  = opt_number_cai(j, "hold_sec", path, rep);
    t.kind        = std::move(loc);
  }
  else if (type == "land_hover")
  {
    task_land_hover lh;
    if (auto it = j.find("at"); it != j.end())
    {
      if (auto c = read_center_cai(*it, child_path_cai(path, "at"), rep))
        lh.at = std::move(*c);
    }
    else
      rep.add_error(path, "missing required key 'at' (where to land or hover)");
    if (auto it = j.find("hover"); it != j.end())
      lh.hover = read_hover_cai(*it, child_path_cai(path, "hover"), rep);
    if (auto it = j.find("land"); it != j.end())
      lh.land = read_land_cai(*it, child_path_cai(path, "land"), rep);
    lh.rings = opt_bool_cai(j, "rings", path, rep);   // build 47
    t.kind     = std::move(lh);
  }
  else
  {
    if (!type.empty())
      rep.add_error(child_path_cai(path, "type"), "unknown task type '" + type + "'");
    return std::nullopt;
  }
  return t;
}

// Reads a success rule: a task id, or {"all_of"|"any_of": [..]}, or {"not": ..}.
std::optional<success_expr> read_success_cai(const json& j, const std::string& path, load_report& rep)
{
  success_expr s;
  if (j.is_string())
  {
    s.op      = success_expr::op_type::task;
    s.task_id = j.get<std::string>();
    return s;
  }
  if (!expect_object_cai(j, path, rep))
    return std::nullopt;

  s.comments = read_comments_cai(j);

  // step 1: find which group key is used
  const char* group_key = nullptr;
  if (j.contains("all_of"))
  {
    s.op      = success_expr::op_type::all_of;
    group_key = "all_of";
  }
  else if (j.contains("any_of"))
  {
    s.op      = success_expr::op_type::any_of;
    group_key = "any_of";
  }
  else if (j.contains("not"))
  {
    s.op = success_expr::op_type::not_op;
    if (auto child = read_success_cai(j["not"], child_path_cai(path, "not"), rep))
      s.children.push_back(std::move(*child));
    return s;
  }
  else
  {
    rep.add_error(path, "expected a task id, or a group with 'all_of', 'any_of' or 'not'");
    return std::nullopt;
  }

  // step 2: read the group's children
  const auto&       arr = j[group_key];
  const std::string gp  = child_path_cai(path, group_key);
  if (!arr.is_array())
  {
    report_type_cai(rep, gp, "array", arr);
    return s;
  }
  for (std::size_t i = 0; i < arr.size(); ++i)
    if (auto child = read_success_cai(arr[i], child_path_cai(gp, i), rep))
      s.children.push_back(std::move(*child));
  return s;
}

// Reads one action (chosen by "action").
std::optional<action> read_action_cai(const json& j, const std::string& path, load_report& rep)
{
  if (!expect_object_cai(j, path, rep))
    return std::nullopt;

  action a;
  a.comments = read_comments_cai(j);

  const std::string name = req_string_cai(j, "action", path, rep);
  if (name == "play_message")
    a.kind = action_play_message{ req_string_cai(j, "message", path, rep) };
  else if (name == "start_leg")
    a.kind = action_start_leg{ req_string_cai(j, "leg", path, rep) };
  else if (name == "reveal_leg")
    a.kind = action_reveal_leg{ req_string_cai(j, "leg", path, rep) };
  else if (name == "set_variable")
  {
    action_set_variable sv;
    sv.name = req_string_cai(j, "name", path, rep);
    if (auto it = j.find("value"); it != j.end())
    {
      if (auto v = read_value_cai(*it, child_path_cai(path, "value"), rep))
        sv.val = std::move(*v);
    }
    else
    {
      rep.add_error(path, "missing required key 'value'");
    }
    a.kind = std::move(sv);
  }
  else if (name == "end_mission")
  {
    action_end_mission em;
    const std::string result = req_string_cai(j, "result", path, rep);
    if (result == "success")
      em.result = action_end_mission::result_type::success;
    else if (result == "fail")
      em.result = action_end_mission::result_type::fail;
    else
      rep.add_error(child_path_cai(path, "result"), "expected \"success\" or \"fail\"");
    a.kind = em;
  }
  else
  {
    if (!name.empty())
      rep.add_error(child_path_cai(path, "action"), "unknown action '" + name + "'");
    return std::nullopt;
  }
  return a;
}

// Reads an action list key.
action_list read_actions_cai(const json& j, std::string_view key, const std::string& path, load_report& rep)
{
  return read_list_cai<action>(j, key, path, rep, read_action_cai);
}

// -------------------------------------------------------------------------------------
// Legs, triggers, messages, objects
// -------------------------------------------------------------------------------------

// Reads one leg.
std::optional<leg> read_leg_cai(const json& j, const std::string& path, load_report& rep)
{
  if (!expect_object_cai(j, path, rep))
    return std::nullopt;

  leg l;
  l.id          = req_string_cai(j, "id", path, rep);
  l.title       = opt_string_cai(j, "title", path, rep);
  l.description = opt_text_cai(j, "description", path, rep);
  l.hidden      = opt_bool_cai(j, "hidden", path, rep);

  if (auto it = j.find("target"); it != j.end())
    l.target = read_target_cai(*it, child_path_cai(path, "target"), rep);
  // build 96: the pause before the next leg
  if (auto it = j.find("wait_after"); it != j.end())
  {
    const std::string wait_path = child_path_cai(path, "wait_after");
    if (expect_object_cai(*it, wait_path, rep))
    {
      leg_wait wait;
      wait.sec      = req_number_cai(*it, "sec", wait_path, rep);
      wait.text     = opt_string_cai(*it, "text", wait_path, rep).value_or("");
      wait.comments = read_comments_cai(*it);
      l.wait_after  = wait;
    }
  }
  // build 95: the exact spot is not known: the search marker
  if (auto it = j.find("unknown_location"); it != j.end())
  {
    const std::string unknown_path = child_path_cai(path, "unknown_location");
    if (expect_object_cai(*it, unknown_path, rep))
    {
      unknown_location unknown;
      unknown.lat      = req_number_cai(*it, "lat", unknown_path, rep);
      unknown.lon      = req_number_cai(*it, "lon", unknown_path, rep);
      unknown.comments = read_comments_cai(*it);
      l.unknown        = unknown;
    }
  }

  l.markers        = read_list_cai<marker>(j, "markers", path, rep, read_marker_cai);
  l.instances      = read_list_cai<instance>(j, "instances", path, rep, read_instance_cai);
  l.time_limit_sec = opt_number_cai(j, "time_limit_sec", path, rep);
  l.tasks          = read_list_cai<task>(j, "tasks", path, rep, read_task_cai);

  if (auto it = j.find("success"); it != j.end())
    l.success = read_success_cai(*it, child_path_cai(path, "success"), rep);

  l.on_start   = read_actions_cai(j, "on_start", path, rep);
  l.on_success = read_actions_cai(j, "on_success", path, rep);
  l.on_fail    = read_actions_cai(j, "on_fail", path, rep);
  l.comments   = read_comments_cai(j);
  return l;
}

// Reads one standalone trigger.
std::optional<trigger> read_trigger_cai(const json& j, const std::string& path, load_report& rep)
{
  if (!expect_object_cai(j, path, rep))
    return std::nullopt;

  trigger t;
  t.id = req_string_cai(j, "id", path, rep);

  if (auto it = j.find("when"); it != j.end() && expect_object_cai(*it, child_path_cai(path, "when"), rep))
  {
    const std::string wp = child_path_cai(path, "when");
    const std::string type = req_string_cai(*it, "type", wp, rep);
    if (type != "location" && !type.empty())
      rep.add_error(child_path_cai(wp, "type"), "unknown trigger type '" + type + "'");

    t.when.subject = opt_subject_cai(*it, wp, rep);
    if (auto ait = it->find("area"); ait != it->end())
    {
      if (auto a = read_area_cai(*ait, child_path_cai(wp, "area"), rep))
        t.when.where = std::move(*a);
    }
    else
    {
      rep.add_error(wp, "missing required key 'area'");
    }
    t.when.on_ground = opt_bool_cai(*it, "on_ground", wp, rep);
    t.when.comments  = read_comments_cai(*it);
  }
  else if (it == j.end())
  {
    rep.add_error(path, "missing required key 'when'");
  }

  t.active_in_legs = opt_string_list_cai(j, "active_in_legs", path, rep);
  t.repeat         = opt_bool_cai(j, "repeat", path, rep);
  t.actions        = read_actions_cai(j, "actions", path, rep);
  t.comments       = read_comments_cai(j);
  return t;
}

// Reads the "messages" map.
void read_messages_cai(const json& j, const std::string& path, mission& out, load_report& rep)
{
  if (!expect_object_cai(j, path, rep))
    return;
  out.messages_comments = read_comments_cai(j);

  for (const auto& item : j.items())
  {
    if (is_comment_key_cai(item.key()))
      continue;

    const std::string mp = child_path_cai(path, item.key());
    const json&       mj = item.value();
    if (!expect_object_cai(mj, mp, rep))
      continue;

    message m;
    m.id = item.key();
    if (auto it = mj.find("text"); it != mj.end())
    {
      if (auto t = read_text_cai(*it, child_path_cai(mp, "text"), rep))
        m.text = std::move(*t);
    }
    else
    {
      rep.add_error(mp, "missing required key 'text'");
    }
    m.sound       = opt_string_cai(mj, "sound", mp, rep);
    m.label       = opt_string_cai(mj, "label", mp, rep);
    m.label_color = opt_string_cai(mj, "label_color", mp, rep);
    m.text_only   = opt_bool_cai(mj, "text_only", mp, rep);   // build 97
    m.on_end      = read_actions_cai(mj, "on_end", mp, rep);
    m.comments    = read_comments_cai(mj);
    out.messages.push_back(std::move(m));
  }
}

// Reads the "objects" map (3D object files).
void read_objects_cai(const json& j, const std::string& path, mission& out, load_report& rep)
{
  if (!expect_object_cai(j, path, rep))
    return;
  out.objects_comments = read_comments_cai(j);

  for (const auto& item : j.items())
  {
    if (is_comment_key_cai(item.key()))
      continue;

    const std::string op = child_path_cai(path, item.key());
    if (!expect_object_cai(item.value(), op, rep))
      continue;

    object_file o;
    o.id       = item.key();
    o.file     = req_string_cai(item.value(), "file", op, rep);
    o.show_distance_m = opt_number_cai(item.value(), "show_distance_m", op, rep);
    o.comments = read_comments_cai(item.value());
    out.objects.push_back(std::move(o));
  }
}

// Reads the "variables" map.
void read_variables_cai(const json& j, const std::string& path, mission& out, load_report& rep)
{
  if (!expect_object_cai(j, path, rep))
    return;
  out.variables_comments = read_comments_cai(j);

  for (const auto& item : j.items())
  {
    if (is_comment_key_cai(item.key()))
      continue;
    if (auto v = read_value_cai(item.value(), child_path_cai(path, item.key()), rep))
      out.variables.push_back({ item.key(), std::move(*v) });
  }
}

// -------------------------------------------------------------------------------------
// Mission level parts
// -------------------------------------------------------------------------------------

// Reads "mission" (info).
void read_info_cai(const json& j, const std::string& path, mission_info& info, load_report& rep)
{
  if (!expect_object_cai(j, path, rep))
    return;
  info.id            = req_string_cai(j, "id", path, rep);
  info.title         = req_string_cai(j, "title", path, rep);
  info.written_by    = opt_string_cai(j, "written_by", path, rep);
  info.plane_type    = opt_string_cai(j, "plane_type", path, rep);
  info.difficulty    = opt_string_cai(j, "difficulty", path, rep);
  info.estimate_time = opt_string_cai(j, "estimate_time", path, rep);
  info.image         = opt_string_cai(j, "image", path, rep);
  info.based_on      = opt_string_cai(j, "based_on", path, rep);
  info.made_with     = opt_string_cai(j, "made_with", path, rep);   // 102 fix10

  if (auto it = j.find("start_time"); it != j.end())
  {
    const std::string sp = child_path_cai(path, "start_time");
    if (expect_object_cai(*it, sp, rep))
    {
      mission_info::start_time_info st;
      st.day_of_year = req_int_cai(*it, "day_of_year", sp, rep);
      st.hour        = req_int_cai(*it, "hour", sp, rep);
      st.minute      = req_int_cai(*it, "minute", sp, rep);
      st.zulu        = opt_bool_cai(*it, "zulu", sp, rep);   // 111 fix3
      st.comments    = read_comments_cai(*it);
      info.start_time = st;
    }
  }

  // 114: the weather ("values": dataref name -> value text)
  if (auto it = j.find("weather"); it != j.end())
  {
    const std::string wp = child_path_cai(path, "weather");
    if (expect_object_cai(*it, wp, rep))
    {
      mission_info::weather_info wx;
      wx.name        = opt_string_cai(*it, "name", wp, rep).value_or(std::string{});
      wx.change_mode = it->value("change_mode", 3);
      if (const auto values = it->find("values"); values != it->end() && values->is_object())
        for (const auto& [name, value] : values->items())
          if (value.is_string())
            wx.values.emplace_back(name, value.get<std::string>());
      wx.comments  = read_comments_cai(*it);
      info.weather = std::move(wx);
    }
  }

  info.weather_notes = opt_string_cai(j, "weather_notes", path, rep);
  info.scenery_notes = opt_string_cai(j, "scenery_notes", path, rep);
  info.comments      = read_comments_cai(j);
}

// Reads "start".
void read_start_cai(const json& j, const std::string& path, start_location& s, load_report& rep)
{
  if (!expect_object_cai(j, path, rep))
    return;
  s.icao          = icao_upper_cai(opt_string_cai(j, "icao", path, rep));   // FIXES D61
  s.name          = opt_string_cai(j, "name", path, rep);
  s.lat           = req_number_cai(j, "lat", path, rep);
  s.lon           = req_number_cai(j, "lon", path, rep);
  s.elev_ft       = opt_number_cai(j, "elev_ft", path, rep);
  s.heading_deg   = opt_number_cai(j, "heading_deg", path, rep);
  s.cold_and_dark = opt_bool_cai(j, "cold_and_dark", path, rep);
  s.payload_kg    = opt_number_cai(j, "payload_kg", path, rep);   // build 109
  s.fuel_kg       = opt_number_cai(j, "fuel_kg", path, rep);      // build 109
  s.comments      = read_comments_cai(j);
}

// Reads one score band.
std::optional<score_band> read_band_cai(const json& j, std::string_view key, const std::string& path, load_report& rep)
{
  auto it = j.find(key);
  if (it == j.end())
    return std::nullopt;
  const std::string bp = child_path_cai(path, key);
  if (!expect_object_cai(*it, bp, rep))
    return std::nullopt;

  score_band b;
  b.low      = req_number_cai(*it, "min", bp, rep);
  b.high     = req_number_cai(*it, "max", bp, rep);
  b.weight   = req_number_cai(*it, "weight", bp, rep);
  b.comments = read_comments_cai(*it);
  return b;
}

// Reads one score rule (best / good / average).
std::optional<score_rule> read_score_cai(const json& j, std::string_view key, const std::string& path, load_report& rep)
{
  auto it = j.find(key);
  if (it == j.end())
    return std::nullopt;
  const std::string sp = child_path_cai(path, key);
  if (!expect_object_cai(*it, sp, rep))
    return std::nullopt;

  score_rule r;
  r.best     = read_band_cai(*it, "best", sp, rep);
  r.good     = read_band_cai(*it, "good", sp, rep);
  r.average  = read_band_cai(*it, "average", sp, rep);
  r.comments = read_comments_cai(*it);
  return r;
}

// Reads one end screen (success or fail).
std::optional<end_screen> read_end_screen_cai(const json& j, std::string_view key, const std::string& path, load_report& rep)
{
  auto it = j.find(key);
  if (it == j.end())
    return std::nullopt;
  const std::string ep = child_path_cai(path, key);
  if (!expect_object_cai(*it, ep, rep))
    return std::nullopt;

  end_screen e;
  e.image    = opt_string_cai(*it, "image", ep, rep);
  e.text     = opt_text_cai(*it, "text", ep, rep);
  e.comments = read_comments_cai(*it);
  return e;
}

} // namespace


// Fills "out" from "root". See json_read.hpp.
bool read_mission_cai(const nlohmann::ordered_json& root, mission& out, load_report& report)
{
  const std::string root_path; // "" = the root object; children become "/key"

  if (!root.is_object())
  {
    report.add_error("/", "the mission file must be a JSON object");
    return false;
  }

  // step 1: format number
  if (auto it = root.find("format"); it != root.end() && it->is_number_integer() && it->get<std::int64_t>() > 0)
    out.format = static_cast<std::uint32_t>(it->get<std::int64_t>());
  else if (it != root.end())
    report_type_cai(report, "/format", "number (YYYYMMDD)", *it);
  else
    report.add_error("/", "missing required key 'format'");

  // step 2: mission level parts
  if (auto it = root.find("mission"); it != root.end())
    read_info_cai(*it, "/mission", out.info, report);
  else
    report.add_error("/", "missing required key 'mission'");

  if (auto it = root.find("start"); it != root.end())
    read_start_cai(*it, "/start", out.start, report);
  else
    report.add_error("/", "missing required key 'start'");

  if (auto it = root.find("briefer"); it != root.end() && expect_object_cai(*it, "/briefer", report))
  {
    briefer_info b;
    if (auto t = opt_text_cai(*it, "text", "/briefer", report))
      b.text = std::move(*t);
    b.comments  = read_comments_cai(*it);
    out.briefer = std::move(b);
  }

  if (auto it = root.find("variables"); it != root.end())
    read_variables_cai(*it, "/variables", out, report);

  if (auto it = root.find("scoring"); it != root.end() && expect_object_cai(*it, "/scoring", report))
  {
    scoring_info s;
    s.pitch_deg     = read_score_cai(*it, "pitch_deg", "/scoring", report);
    s.roll_deg      = read_score_cai(*it, "roll_deg", "/scoring", report);
    s.g_force       = read_score_cai(*it, "g_force", "/scoring", report);
    s.center_line_m = read_score_cai(*it, "center_line_m", "/scoring", report);
    s.comments      = read_comments_cai(*it);
    out.scoring     = std::move(s);
  }

  // step 3: flight plan and legs
  if (auto it = root.find("flight_plan"); it != root.end() && expect_object_cai(*it, "/flight_plan", report))
  {
    if (auto git = it->find("gps"); git != it->end() && expect_object_cai(*git, "/flight_plan/gps", report))
    {
      gps_options g;
      g.add_waypoints    = opt_bool_cai(*git, "add_waypoints", "/flight_plan/gps", report);
      g.auto_load_to_fms = opt_bool_cai(*git, "auto_load_to_fms", "/flight_plan/gps", report);
      g.fms_file         = opt_string_cai(*git, "fms_file", "/flight_plan/gps", report);   // 108
      g.comments         = read_comments_cai(*git);
      out.flight_plan.gps = std::move(g);
    }
    out.flight_plan.legs_shown = opt_string_cai(*it, "legs_shown", "/flight_plan", report);   // 102 fix2 (the schema checks the value)
    // 108: the alternate (landing there: "diverted")
    if (auto ait = it->find("alternate"); ait != it->end() && expect_object_cai(*ait, "/flight_plan/alternate", report))
    {
      alternate_end alt;
      alt.icao = opt_string_cai(*ait, "icao", "/flight_plan/alternate", report).value_or("");
      alt.name = opt_string_cai(*ait, "name", "/flight_plan/alternate", report);
      if (auto area_it = ait->find("area"); area_it != ait->end())
        if (auto a = read_area_cai(*area_it, "/flight_plan/alternate/area", report))
          alt.where = std::move(*a);
      alt.comments = read_comments_cai(*ait);
      if (alt.icao.empty())
        report.add_error("/flight_plan/alternate", "missing required key 'icao'");
      else
        out.flight_plan.alternate = std::move(alt);
    }
    out.flight_plan.legs     = read_list_cai<leg>(*it, "legs", "/flight_plan", report, read_leg_cai);
    out.flight_plan.comments = read_comments_cai(*it);
  }
  else if (it == root.end())
  {
    report.add_error("/", "missing required key 'flight_plan'");
  }

  // step 4: triggers, messages, objects, instances
  out.triggers = read_list_cai<trigger>(root, "triggers", root_path, report, read_trigger_cai);

  if (auto it = root.find("messages"); it != root.end())
    read_messages_cai(*it, "/messages", out, report);

  if (auto it = root.find("objects"); it != root.end())
    read_objects_cai(*it, "/objects", out, report);

  out.instances = read_list_cai<instance>(root, "instances", root_path, report, read_instance_cai);

  // step 5: end screens
  if (auto it = root.find("end_mission"); it != root.end() && expect_object_cai(*it, "/end_mission", report))
  {
    end_mission_info e;
    e.success  = read_end_screen_cai(*it, "success", "/end_mission", report);
    e.fail     = read_end_screen_cai(*it, "fail", "/end_mission", report);
    e.comments = read_comments_cai(*it);
    out.end_mission = std::move(e);
  }

  out.comments = read_comments_cai(root);
  return true;
}

} // namespace mx::mission::io
