// =====================================================================================
// core/mission/io/json_write.cpp
// Developer: Snagar.Dev
//
// Role:
//   Writes every part of the mission model back to JSON (see json_write.hpp).
//
// Flow inside this file:
//   write_mission_cai()
//     -> each write_* helper fills an object_writer in the fixed key order
//     -> object_writer::finish_cai() puts the "//" comments back before their keys
//
//   Key order follows the example missions, so a hand-written file that already uses
//   this order comes back unchanged.
// =====================================================================================

#include "core/mission/io/json_write.hpp"

#include <cmath>

#include "core/info.hpp"
#include "core/mission/defaults.hpp"
#include <string>
#include <utility>
#include <vector>

namespace mx::mission::io
{
namespace
{

using json = nlohmann::ordered_json;

// object_writer_cai
// Role: collects the normal keys of one JSON object in order, then builds the object
//       with each comment placed right before the key it belongs to.
// Functions:
//   put_cai()    - adds a normal key.
//   finish_cai() - builds the object, adding the comments.
// Flow:
//   write_* helper -> put_cai() (many) -> finish_cai(comments) -> parent object
class object_writer_cai
{
public:
  // Adds a normal key with its value.
  void put_cai(std::string key, json val)
  {
    m_items.emplace_back(std::move(key), std::move(val));
  }

  // Builds the object. Comments go before their key; comments whose key is gone (or
  // that were at the end) go at the end.
  json finish_cai(const comment_list& comments)
  {
    json out = json::object();
    std::vector<bool> written(comments.size(), false);

    // step 1: normal keys, each one after its own comments
    for (auto& item : m_items)
    {
      for (std::size_t i = 0; i < comments.size(); ++i)
      {
        if (!written[i] && comments[i].before_key == item.first)
        {
          out[comments[i].key] = comments[i].text;
          written[i]           = true;
        }
      }
      out[item.first] = std::move(item.second);
    }

    // step 2: comments that were not placed yet
    for (std::size_t i = 0; i < comments.size(); ++i)
      if (!written[i])
        out[comments[i].key] = comments[i].text;

    return out;
  }

private:
  std::vector<std::pair<std::string, json>> m_items;
};

// Writes a number. Whole numbers are written without ".0" (683, not 683.0).
json num_cai(double v)
{
  if (std::floor(v) == v && std::fabs(v) < 1e15)
    return json(static_cast<std::int64_t>(v));
  return json(v);
}

// Adds an optional string key.
void put_opt_cai(object_writer_cai& w, const char* key, const std::optional<std::string>& v)
{
  if (v)
    w.put_cai(key, *v);
}

// Adds an optional number key.
// build 48: headings are written with at most 2 decimals.
std::optional<double> heading_2dp_cai(const std::optional<double>& v)
{
  return v ? std::optional<double>(mx::mission::round_heading_cai(*v)) : std::nullopt;
}

void put_opt_cai(object_writer_cai& w, const char* key, const std::optional<double>& v)
{
  if (v)
    w.put_cai(key, num_cai(*v));
}

// Adds an optional bool key.
void put_opt_cai(object_writer_cai& w, const char* key, const std::optional<bool>& v)
{
  if (v)
    w.put_cai(key, *v);
}

// Adds a string list key, only when not empty.
void put_list_cai(object_writer_cai& w, const char* key, const std::vector<std::string>& v)
{
  if (!v.empty())
    w.put_cai(key, v);
}

// Writes a mission value.
json value_cai(const value& v)
{
  switch (v.type)
  {
    case value::kind::boolean: return json(v.b);
    case value::kind::integer: return json(v.i);
    case value::kind::number:  return json(v.d);
    case value::kind::text:    return json(v.s);
  }
  return json();
}

// Writes {"min": .., "max": ..}.
json range_cai(const value_range& r)
{
  object_writer_cai w;
  w.put_cai("min", num_cai(r.low));
  w.put_cai("max", num_cai(r.high));
  return w.finish_cai(r.comments);
}

// Adds an optional range key.
void put_opt_cai(object_writer_cai& w, const char* key, const std::optional<value_range>& v)
{
  if (v)
    w.put_cai(key, range_cai(*v));
}

// Writes text in the same form it was read.
json text_cai(const text_block& t)
{
  switch (t.how)
  {
    case text_block::form::single:
      return json(t.lines.empty() ? std::string{} : t.lines.front());
    case text_block::form::lines:
      return json(t.lines);
    case text_block::form::file:
    {
      object_writer_cai w;
      w.put_cai("file", t.file);
      return w.finish_cai(t.comments);
    }
  }
  return json();
}

// Writes a point.
json point_cai(const point& p)
{
  object_writer_cai w;
  w.put_cai("lat", num_cai(p.lat));
  w.put_cai("lon", num_cai(p.lon));
  put_opt_cai(w, "elev_ft", p.elev_ft);
  return w.finish_cai(p.comments);
}

// Writes "north" | "plane_heading".
const char* bearing_ref_name_cai(bearing_ref b)
{
  return b == bearing_ref::plane_heading ? "plane_heading" : "north";
}

// Writes an "offset" block.
json offset_cai(const position_offset& o)
{
  object_writer_cai w;
  put_opt_cai(w, "bearing_deg", o.bearing_deg);
  if (o.bearing_from)
    w.put_cai("bearing_from", bearing_ref_name_cai(*o.bearing_from));
  put_opt_cai(w, "distance_m", o.distance_m);
  put_opt_cai(w, "plus_wing_span", o.plus_wing_span);
  return w.finish_cai(o.comments);
}

// Writes a position: a point, {"leg_target"}, {"leg", "task"}, {"trigger"} or
// {"plane": true}, each with its optional "offset".
json center_cai(const center_ref& c)
{
  object_writer_cai w;
  const comment_list* comments = &c.comments;

  // step 1: the source
  if (c.plane)
    w.put_cai("plane", true);
  else if (c.leg_target)
    w.put_cai("leg_target", *c.leg_target);
  else if (c.task)
  {
    w.put_cai("leg", c.task->leg);
    w.put_cai("task", c.task->task);
  }
  else if (c.trigger)
    w.put_cai("trigger", *c.trigger);
  else if (c.at)
  {
    w.put_cai("lat", num_cai(c.at->lat));
    w.put_cai("lon", num_cai(c.at->lon));
    put_opt_cai(w, "elev_ft", c.at->elev_ft);
    comments = &c.at->comments;   // a point keeps its comments in the point
  }

  // step 2: the offset
  if (c.offset)
    w.put_cai("offset", offset_cai(*c.offset));
  return w.finish_cai(*comments);
}

// Writes "at": "target" (own leg target) or a position.
json at_cai(const center_ref& at)
{
  return at.is_own_target() ? json("target") : center_cai(at);
}

// Writes an area.
json area_cai(const area& a)
{
  object_writer_cai w;
  if (const auto* c = std::get_if<area_circle>(&a.shape))
  {
    w.put_cai("shape", "circle");
    if (c->center)
      w.put_cai("center", center_cai(*c->center));
    put_opt_cai(w, "radius_m", c->radius_m);
    put_opt_cai(w, "radius_nm", c->radius_nm);
  }
  else if (const auto* p = std::get_if<area_polygon>(&a.shape))
  {
    w.put_cai("shape", "polygon");
    json pts = json::array();
    for (const auto& pt : p->points)
      pts.push_back(point_cai(pt));
    w.put_cai("points", std::move(pts));
  }
  put_opt_cai(w, "agl_ft", a.agl_ft);
  put_opt_cai(w, "elev_ft", a.elev_ft);
  return w.finish_cai(a.comments);
}

// Adds an optional subject key.
void put_subject_cai(object_writer_cai& w, const std::optional<subject_type>& s)
{
  if (s)
    w.put_cai("subject", *s == subject_type::camera ? "camera" : "plane");
}

// Writes a list of items with a per-item writer.
template <class T, class Fn>
json list_cai(const std::vector<T>& items, Fn lmbda_write_item)
{
  json out = json::array();
  for (const auto& item : items)
    out.push_back(lmbda_write_item(item));
  return out;
}

// -------------------------------------------------------------------------------------
// Target, markers, instances
// -------------------------------------------------------------------------------------

// Writes a leg target.
json target_cai(const target_info& t)
{
  object_writer_cai w;
  if (t.has_task())
    w.put_cai("task", t.task);
  put_opt_cai(w, "name", t.name);
  put_opt_cai(w, "icao", t.icao);
  if (t.park)   // build 92
  {
    object_writer_cai park;
    park.put_cai("lat", num_cai(t.park->lat));
    park.put_cai("lon", num_cai(t.park->lon));
    put_opt_cai(park, "heading_deg", t.park->heading_deg);
    put_opt_cai(park, "name", t.park->name);
    w.put_cai("park", park.finish_cai(t.park->comments));
  }
  put_opt_cai(w, "no_help_within_nm", t.no_help_within_nm);   // 102 fix12
  return w.finish_cai(t.comments);
}

// Writes one marker.
json marker_cai(const marker& m)
{
  object_writer_cai w;
  if (const auto* s = std::get_if<marker_single>(&m.kind))
  {
    w.put_cai("object", s->object);
    w.put_cai("at", at_cai(s->at));
    put_opt_cai(w, "above_ground_ft", s->above_ground_ft);
  }
  else if (const auto* r = std::get_if<marker_ring>(&m.kind))
  {
    w.put_cai("object", r->object);
    if (r->center)
      w.put_cai("center", center_cai(*r->center));

    object_writer_cai rw;
    rw.put_cai("radius_m", num_cai(r->radius_m));
    rw.put_cai("count", r->count);
    put_opt_cai(rw, "above_ground_ft", r->above_ground_ft);
    w.put_cai("ring", rw.finish_cai({}));
  }
  if (m.keep)   // build 89
    w.put_cai("keep", *m.keep == item_keep::leg ? "leg" : "mission");
  return w.finish_cai(m.comments);
}

// Writes one instance.
json instance_cai(const instance& in)
{
  object_writer_cai w;
  w.put_cai("id", in.id);
  w.put_cai("object", in.object);
  w.put_cai("at", at_cai(in.at));
  put_opt_cai(w, "heading_deg", heading_2dp_cai(in.heading_deg));   // build 48
  if (in.heading_from)
    w.put_cai("heading_from", bearing_ref_name_cai(*in.heading_from));
  put_opt_cai(w, "pitch_deg", in.pitch_deg);
  put_opt_cai(w, "roll_deg", in.roll_deg);
  put_opt_cai(w, "above_ground_ft", in.above_ground_ft);
  put_opt_cai(w, "show_distance_m", in.show_distance_m);
  if (in.keep)   // build 89
    w.put_cai("keep", *in.keep == item_keep::leg ? "leg" : "mission");
  return w.finish_cai(in.comments);
}

// -------------------------------------------------------------------------------------
// Tasks, success, actions
// -------------------------------------------------------------------------------------

// Writes one task.
json task_cai(const task& t)
{
  object_writer_cai w;
  w.put_cai("id", t.id);

  if (const auto* loc = std::get_if<task_location>(&t.kind))
  {
    w.put_cai("type", "location");
    put_subject_cai(w, loc->subject);
    put_list_cai(w, "depends_on", t.depends_on);
    w.put_cai("area", area_cai(loc->where));
    put_opt_cai(w, "on_ground", loc->on_ground);
    put_opt_cai(w, "hold_sec", loc->hold_sec);
  }
  else if (const auto* lh = std::get_if<task_land_hover>(&t.kind))
  {
    w.put_cai("type", "land_hover");
    put_list_cai(w, "depends_on", t.depends_on);
    w.put_cai("at", center_cai(lh->at));
    if (lh->hover)
    {
      object_writer_cai hw;
      put_opt_cai(hw, "allowed", lh->hover->allowed);   // 102 fix7
      put_opt_cai(hw, "radius_m", lh->hover->radius_m);
      put_opt_cai(hw, "agl_ft", lh->hover->agl_ft);
      put_opt_cai(hw, "hold_sec", lh->hover->hold_sec);
      w.put_cai("hover", hw.finish_cai(lh->hover->comments));
    }
    if (lh->land)
    {
      object_writer_cai lw;
      put_opt_cai(lw, "radius_m", lh->land->radius_m);
      put_opt_cai(lw, "hold_sec", lh->land->hold_sec);
      w.put_cai("land", lw.finish_cai(lh->land->comments));
    }
    put_opt_cai(w, "rings", lh->rings);   // build 47
  }

  put_opt_cai(w, "mandatory", t.mandatory);
  return w.finish_cai(t.comments);
}

// Writes a success rule.
json success_cai(const success_expr& s)
{
  if (s.op == success_expr::op_type::task)
    return json(s.task_id);

  object_writer_cai w;
  if (s.op == success_expr::op_type::not_op)
  {
    w.put_cai("not", s.children.empty() ? json() : success_cai(s.children.front()));
  }
  else
  {
    json arr = json::array();
    for (const auto& c : s.children)
      arr.push_back(success_cai(c));
    w.put_cai(s.op == success_expr::op_type::all_of ? "all_of" : "any_of", std::move(arr));
  }
  return w.finish_cai(s.comments);
}

// Writes one action.
json action_cai(const action& a)
{
  object_writer_cai w;
  if (const auto* pm = std::get_if<action_play_message>(&a.kind))
  {
    w.put_cai("action", "play_message");
    w.put_cai("message", pm->message);
  }
  else if (const auto* sl = std::get_if<action_start_leg>(&a.kind))
  {
    w.put_cai("action", "start_leg");
    w.put_cai("leg", sl->leg);
  }
  else if (const auto* rl = std::get_if<action_reveal_leg>(&a.kind))
  {
    w.put_cai("action", "reveal_leg");
    w.put_cai("leg", rl->leg);
  }
  else if (const auto* sv = std::get_if<action_set_variable>(&a.kind))
  {
    w.put_cai("action", "set_variable");
    w.put_cai("name", sv->name);
    w.put_cai("value", value_cai(sv->val));
  }
  else if (const auto* em = std::get_if<action_end_mission>(&a.kind))
  {
    w.put_cai("action", "end_mission");
    w.put_cai("result", em->result == action_end_mission::result_type::fail ? "fail" : "success");
  }
  return w.finish_cai(a.comments);
}

// Adds an action list key, only when not empty.
void put_actions_cai(object_writer_cai& w, const char* key, const action_list& actions)
{
  if (!actions.empty())
    w.put_cai(key, list_cai(actions, action_cai));
}

// -------------------------------------------------------------------------------------
// Legs, triggers, messages
// -------------------------------------------------------------------------------------

// Writes one leg.
json leg_cai(const leg& l)
{
  object_writer_cai w;
  w.put_cai("id", l.id);
  put_opt_cai(w, "title", l.title);
  if (l.description)
    w.put_cai("description", text_cai(*l.description));
  put_opt_cai(w, "hidden", l.hidden);
  if (l.target.has_task() || l.target.name || l.target.icao || !l.target.comments.empty())
    w.put_cai("target", target_cai(l.target));
  if (l.wait_after)   // build 96
  {
    object_writer_cai wait;
    wait.put_cai("sec", num_cai(l.wait_after->sec));
    if (!l.wait_after->text.empty())
      wait.put_cai("text", json(l.wait_after->text));
    w.put_cai("wait_after", wait.finish_cai(l.wait_after->comments));
  }
  if (l.unknown)   // build 95
  {
    object_writer_cai unknown;
    unknown.put_cai("lat", num_cai(l.unknown->lat));
    unknown.put_cai("lon", num_cai(l.unknown->lon));
    w.put_cai("unknown_location", unknown.finish_cai(l.unknown->comments));
  }
  if (!l.markers.empty())
    w.put_cai("markers", list_cai(l.markers, marker_cai));
  if (!l.instances.empty())
    w.put_cai("instances", list_cai(l.instances, instance_cai));
  put_opt_cai(w, "time_limit_sec", l.time_limit_sec);
  put_actions_cai(w, "on_start", l.on_start);
  w.put_cai("tasks", list_cai(l.tasks, task_cai));
  if (l.success)
    w.put_cai("success", success_cai(*l.success));
  put_actions_cai(w, "on_success", l.on_success);
  put_actions_cai(w, "on_fail", l.on_fail);
  return w.finish_cai(l.comments);
}

// Writes one trigger.
json trigger_cai(const trigger& t)
{
  object_writer_cai ww;
  ww.put_cai("type", "location");
  put_subject_cai(ww, t.when.subject);
  ww.put_cai("area", area_cai(t.when.where));
  put_opt_cai(ww, "on_ground", t.when.on_ground);

  object_writer_cai w;
  w.put_cai("id", t.id);
  w.put_cai("when", ww.finish_cai(t.when.comments));
  put_list_cai(w, "active_in_legs", t.active_in_legs);
  put_opt_cai(w, "repeat", t.repeat);
  w.put_cai("actions", list_cai(t.actions, action_cai));   // required by the schema, even when empty
  return w.finish_cai(t.comments);
}

// Writes one message (the id is the map key, not written inside).
json message_cai(const message& m)
{
  object_writer_cai w;
  put_opt_cai(w, "label", m.label);
  put_opt_cai(w, "label_color", m.label_color);
  w.put_cai("text", text_cai(m.text));
  put_opt_cai(w, "sound", m.sound);
  put_opt_cai(w, "text_only", m.text_only);   // build 97
  put_actions_cai(w, "on_end", m.on_end);
  return w.finish_cai(m.comments);
}

// -------------------------------------------------------------------------------------
// Mission level parts
// -------------------------------------------------------------------------------------

// Writes "mission" (info).
json info_cai(const mission_info& i)
{
  object_writer_cai w;
  w.put_cai("id", i.id);
  w.put_cai("title", i.title);
  put_opt_cai(w, "written_by", i.written_by);
  put_opt_cai(w, "plane_type", i.plane_type);
  put_opt_cai(w, "difficulty", i.difficulty);
  put_opt_cai(w, "estimate_time", i.estimate_time);
  put_opt_cai(w, "image", i.image);
  put_opt_cai(w, "based_on", i.based_on);
  w.put_cai("made_with", mx::info::short_version_text_cai());   // 102 fix10: this build wrote it (Designer and Generate)
  if (i.start_time)
  {
    object_writer_cai sw;
    sw.put_cai("day_of_year", i.start_time->day_of_year);
    sw.put_cai("hour", i.start_time->hour);
    sw.put_cai("minute", i.start_time->minute);
    put_opt_cai(sw, "zulu", i.start_time->zulu);   // 111 fix3
    w.put_cai("start_time", sw.finish_cai(i.start_time->comments));
  }
  if (i.weather)   // 114
  {
    object_writer_cai ww;
    ww.put_cai("name", i.weather->name);
    ww.put_cai("change_mode", i.weather->change_mode);
    json values = json::object();
    for (const auto& [name, value] : i.weather->values)
      values[name] = value;
    ww.put_cai("values", values);
    w.put_cai("weather", ww.finish_cai(i.weather->comments));
  }
  put_opt_cai(w, "weather_notes", i.weather_notes);
  put_opt_cai(w, "scenery_notes", i.scenery_notes);
  return w.finish_cai(i.comments);
}

// Writes "start".
json start_cai(const start_location& s)
{
  object_writer_cai w;
  put_opt_cai(w, "icao", s.icao);
  put_opt_cai(w, "name", s.name);
  w.put_cai("lat", num_cai(s.lat));
  w.put_cai("lon", num_cai(s.lon));
  put_opt_cai(w, "elev_ft", s.elev_ft);
  put_opt_cai(w, "heading_deg", heading_2dp_cai(s.heading_deg));   // build 48
  put_opt_cai(w, "cold_and_dark", s.cold_and_dark);
  put_opt_cai(w, "payload_kg", s.payload_kg);   // build 109
  put_opt_cai(w, "fuel_kg", s.fuel_kg);         // build 109
  return w.finish_cai(s.comments);
}

// Adds an optional score band key.
void put_band_cai(object_writer_cai& w, const char* key, const std::optional<score_band>& b)
{
  if (!b)
    return;
  object_writer_cai bw;
  bw.put_cai("min", num_cai(b->low));
  bw.put_cai("max", num_cai(b->high));
  bw.put_cai("weight", num_cai(b->weight));
  w.put_cai(key, bw.finish_cai(b->comments));
}

// Adds an optional score rule key.
void put_score_cai(object_writer_cai& w, const char* key, const std::optional<score_rule>& r)
{
  if (!r)
    return;
  object_writer_cai rw;
  put_band_cai(rw, "best", r->best);
  put_band_cai(rw, "good", r->good);
  put_band_cai(rw, "average", r->average);
  w.put_cai(key, rw.finish_cai(r->comments));
}

// Adds an optional end screen key.
void put_end_screen_cai(object_writer_cai& w, const char* key, const std::optional<end_screen>& e)
{
  if (!e)
    return;
  object_writer_cai ew;
  put_opt_cai(ew, "image", e->image);
  if (e->text)
    ew.put_cai("text", text_cai(*e->text));
  w.put_cai(key, ew.finish_cai(e->comments));
}

} // namespace


// Builds the JSON for a whole mission. See json_write.hpp.
nlohmann::ordered_json write_mission_cai(const mission& m)
{
  object_writer_cai w;

  // step 1: header and mission level parts
  w.put_cai("format", m.format);
  w.put_cai("mission", info_cai(m.info));
  w.put_cai("start", start_cai(m.start));

  if (m.briefer)
  {
    object_writer_cai bw;
    bw.put_cai("text", text_cai(m.briefer->text));
    w.put_cai("briefer", bw.finish_cai(m.briefer->comments));
  }

  if (!m.variables.empty() || !m.variables_comments.empty())
  {
    object_writer_cai vw;
    for (const auto& v : m.variables)
      vw.put_cai(v.id, value_cai(v.val));
    w.put_cai("variables", vw.finish_cai(m.variables_comments));
  }

  if (m.scoring)
  {
    object_writer_cai sw;
    put_score_cai(sw, "pitch_deg", m.scoring->pitch_deg);
    put_score_cai(sw, "roll_deg", m.scoring->roll_deg);
    put_score_cai(sw, "g_force", m.scoring->g_force);
    put_score_cai(sw, "center_line_m", m.scoring->center_line_m);
    w.put_cai("scoring", sw.finish_cai(m.scoring->comments));
  }

  // step 2: flight plan
  {
    object_writer_cai fw;
    if (m.flight_plan.gps)
    {
      object_writer_cai gw;
      put_opt_cai(gw, "add_waypoints", m.flight_plan.gps->add_waypoints);
      put_opt_cai(gw, "auto_load_to_fms", m.flight_plan.gps->auto_load_to_fms);
      put_opt_cai(gw, "fms_file", m.flight_plan.gps->fms_file);   // 108
      fw.put_cai("gps", gw.finish_cai(m.flight_plan.gps->comments));
    }
    put_opt_cai(fw, "legs_shown", m.flight_plan.legs_shown);   // 102 fix2
    if (m.flight_plan.alternate)   // 108
    {
      object_writer_cai aw;
      aw.put_cai("icao", m.flight_plan.alternate->icao);
      put_opt_cai(aw, "name", m.flight_plan.alternate->name);
      aw.put_cai("area", area_cai(m.flight_plan.alternate->where));
      fw.put_cai("alternate", aw.finish_cai(m.flight_plan.alternate->comments));
    }
    fw.put_cai("legs", list_cai(m.flight_plan.legs, leg_cai));
    w.put_cai("flight_plan", fw.finish_cai(m.flight_plan.comments));
  }

  // step 3: triggers, messages, objects, instances
  if (!m.triggers.empty())
    w.put_cai("triggers", list_cai(m.triggers, trigger_cai));

  if (!m.messages.empty() || !m.messages_comments.empty())
  {
    object_writer_cai mw;
    for (const auto& msg : m.messages)
      mw.put_cai(msg.id, message_cai(msg));
    w.put_cai("messages", mw.finish_cai(m.messages_comments));
  }

  if (!m.objects.empty() || !m.objects_comments.empty())
  {
    object_writer_cai ow;
    for (const auto& o : m.objects)
    {
      object_writer_cai one;
      one.put_cai("file", o.file);
      put_opt_cai(one, "show_distance_m", o.show_distance_m);
      ow.put_cai(o.id, one.finish_cai(o.comments));
    }
    w.put_cai("objects", ow.finish_cai(m.objects_comments));
  }

  if (!m.instances.empty())
    w.put_cai("instances", list_cai(m.instances, instance_cai));

  // step 4: end screens
  if (m.end_mission)
  {
    object_writer_cai ew;
    put_end_screen_cai(ew, "success", m.end_mission->success);
    put_end_screen_cai(ew, "fail", m.end_mission->fail);
    w.put_cai("end_mission", ew.finish_cai(m.end_mission->comments));
  }

  return w.finish_cai(m.comments);
}

} // namespace mx::mission::io
