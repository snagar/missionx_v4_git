// =====================================================================================
// core/designer/edit_ops.cpp
// Developer: Snagar.Dev
//
// Role:
//   The Designer's edits (see edit_ops.hpp).
// =====================================================================================

#include "core/mission/io/random_pack.hpp"
#include "core/mission/defaults.hpp"
#include "core/designer/edit_ops.hpp"

#include <cmath>

#include <algorithm>
#include <cctype>
#include <utility>

#include "core/mission/defaults.hpp"

namespace mx::designer::ops
{
namespace
{

namespace mm = mx::mission;

// The leg with this id, or nullptr.
mm::leg* find_leg_cai(mm::mission& m, const std::string& id)
{
  for (auto& l : m.flight_plan.legs)
    if (l.id == id)
      return &l;
  return nullptr;
}

// Moves the item for which "lmbda_is_it" is true one place up / down in "list".
template <class T, class Fn>
bool move_in_cai(std::vector<T>& list, Fn lmbda_is_it, int direction)
{
  auto it = std::find_if(list.begin(), list.end(), lmbda_is_it);
  if (it == list.end())
    return false;
  const auto index  = static_cast<long>(it - list.begin());
  const auto target = index + (direction < 0 ? -1 : 1);
  if (target < 0 || target >= static_cast<long>(list.size()))
    return false;
  std::swap(list[static_cast<std::size_t>(index)], list[static_cast<std::size_t>(target)]);
  return true;
}

// Removes the items for which "lmbda_is_it" is true. True when one was removed.
template <class T, class Fn>
bool erase_from_cai(std::vector<T>& list, Fn lmbda_is_it)
{
  const auto before = list.size();
  list.erase(std::remove_if(list.begin(), list.end(), lmbda_is_it), list.end());
  return list.size() != before;
}

// A point at the plane (6 decimals: about 0.1 m).
mm::center_ref plane_point_cai(const mx::sim::plane_state& plane)
{
  mm::center_ref c;
  mm::point      p;
  p.lat = std::round(plane.lat * 1e6) / 1e6;
  p.lon = std::round(plane.lon * 1e6) / 1e6;
  c.at  = p;
  return c;
}

// A landing task: a 50 m circle around the plane, on the ground (it has its own center:
// the leg target comes from a task, FIXES D30).
mm::task landing_task_cai(const std::string& id, const mx::sim::plane_state& plane)
{
  mm::task          t;
  mm::task_location loc;
  mm::area_circle   circle;
  t.id            = id;
  circle.center   = plane_point_cai(plane);
  circle.radius_m = 50.0;
  loc.where.shape = circle;
  loc.on_ground   = true;
  t.kind          = std::move(loc);
  return t;
}

// The ids of all instances (mission level and every leg): instance ids are unique in the
// whole mission.
std::set<std::string> instance_ids_cai(const mm::mission& m)
{
  std::set<std::string> out;
  for (const auto& in : m.instances)
    out.insert(in.id);
  for (const auto& l : m.flight_plan.legs)
    for (const auto& in : l.instances)
      out.insert(in.id);
  return out;
}

} // namespace


// "prefix_N" not in "used". See edit_ops.hpp.
std::string unique_id_cai(const std::string& prefix, const std::set<std::string>& used)
{
  for (int n = 1;; ++n)
  {
    std::string id = prefix + "_" + std::to_string(n);
    if (used.count(id) == 0)
      return id;
  }
}

// The ids of the legs.
std::set<std::string> leg_ids_cai(const mm::mission& m)
{
  std::set<std::string> out;
  for (const auto& l : m.flight_plan.legs)
    out.insert(l.id);
  return out;
}

// Adds a leg. See edit_ops.hpp.
std::string add_leg_cai(mm::mission& m, const mx::sim::plane_state& plane)
{
  mm::leg l;
  l.id         = unique_id_cai("leg", leg_ids_cai(m));
  l.tasks.push_back(landing_task_cai("land", plane));
  l.target.task = "land";
  m.flight_plan.legs.push_back(std::move(l));
  return m.flight_plan.legs.back().id;
}

// Deletes a leg.
bool delete_leg_cai(mm::mission& m, const std::string& leg_id)
{
  return erase_from_cai(m.flight_plan.legs, [&](const mm::leg& l) { return l.id == leg_id; });
}

// Moves a leg.
bool move_leg_cai(mm::mission& m, const std::string& leg_id, int direction)
{
  return move_in_cai(m.flight_plan.legs, [&](const mm::leg& l) { return l.id == leg_id; }, direction);
}

// Adds a task. See edit_ops.hpp.
std::string add_task_cai(mm::mission& m, const std::string& leg_id, new_task_kind kind, const mx::sim::plane_state& plane)
{
  mm::leg* l = find_leg_cai(m, leg_id);
  if (l == nullptr)
    return {};

  std::set<std::string> used;
  for (const auto& t : l->tasks)
    used.insert(t.id);

  if (kind == new_task_kind::location)
  {
    l->tasks.push_back(landing_task_cai(unique_id_cai("task", used), plane));
  }
  else
  {
    mm::task t;
    t.id   = unique_id_cai("land_hover", used);
    mm::task_land_hover lh;
    lh.at  = plane_point_cai(plane);
    t.kind = lh;
    l->tasks.push_back(std::move(t));
    ensure_marker_object_cai(m);   // land / hover markers use it (build 32)
  }
  if (!l->target.has_task())
    l->target.task = l->tasks.back().id;   // the first task becomes the leg's target
  return l->tasks.back().id;
}

// Deletes a task.
bool delete_task_cai(mm::mission& m, const std::string& leg_id, const std::string& task_id)
{
  mm::leg* l = find_leg_cai(m, leg_id);
  if (l == nullptr || !erase_from_cai(l->tasks, [&](const mm::task& t) { return t.id == task_id; }))
    return false;
  if (l->target.task == task_id)   // the target task went: the next task (or none) is the target
    l->target.task = l->tasks.empty() ? std::string{} : l->tasks.front().id;
  return true;
}

// Moves a task.
bool move_task_cai(mm::mission& m, const std::string& leg_id, const std::string& task_id, int direction)
{
  mm::leg* l = find_leg_cai(m, leg_id);
  return l != nullptr && move_in_cai(l->tasks, [&](const mm::task& t) { return t.id == task_id; }, direction);
}

// Adds a marker at the leg target.
bool add_marker_cai(mm::mission& m, const std::string& leg_id, const std::string& object_id)
{
  mm::leg* l = find_leg_cai(m, leg_id);
  if (l == nullptr)
    return false;
  mm::marker        mk;
  mm::marker_single single;
  single.object = object_id;   // "at" left empty = the leg target
  mk.kind       = std::move(single);
  l->markers.push_back(std::move(mk));
  return true;
}

// Can the leg get a marker at its target? See edit_ops.hpp.
std::string target_marker_problem_cai(const mm::mission& m, const std::string& leg_id)
{
  const mm::leg* l = nullptr;
  for (const auto& x : m.flight_plan.legs)
    if (x.id == leg_id)
      l = &x;
  if (l == nullptr)
    return "unknown leg";
  if (!l->target.has_task())
    return "the leg has no target task";
  bool location = false;
  for (const auto& t : l->tasks)
    if (t.id == l->target.task)
      location = std::holds_alternative<mm::task_location>(t.kind);
  if (!location)
    return "the target task is not a location task (land / hover tasks get their markers automatically)";
  for (const auto& mk : l->markers)
    if (const auto* s = std::get_if<mm::marker_single>(&mk.kind); s != nullptr && s->at.is_own_target())
      return "the leg already has a marker at its target";
  return {};   // build 36: the "marker" object is added when missing (ensure_marker_object_cai)
}

bool add_target_marker_cai(mm::mission& m, const std::string& leg_id)
{
  if (!target_marker_problem_cai(m, leg_id).empty())
    return false;
  return add_marker_cai(m, leg_id, ensure_marker_object_cai(m));   // build 32: v3's marker from the random pack
}

// A marker at a location task (build 36). See edit_ops.hpp.
task_marker_state task_marker_state_cai(const mm::mission& m, const std::string& leg_id, const std::string& task_id)
{
  const mm::leg* l = nullptr;
  for (const auto& x : m.flight_plan.legs)
    if (x.id == leg_id)
      l = &x;
  if (l == nullptr)
    return task_marker_state::not_location;
  bool location = false;
  for (const auto& t : l->tasks)
    if (t.id == task_id)
      location = std::holds_alternative<mm::task_location>(t.kind);
  if (!location)
    return task_marker_state::not_location;
  const bool is_target = l->target.task == task_id;
  for (const auto& mk : l->markers)
  {
    const auto* s = std::get_if<mm::marker_single>(&mk.kind);
    if (s == nullptr)
      continue;
    const bool here = (is_target && s->at.is_own_target()) || (s->at.task && s->at.task->task == task_id && !s->at.offset);
    if (here)
      return task_marker_state::already_here;
  }
  for (const auto& mk : l->markers)
    if (std::holds_alternative<mm::marker_single>(mk.kind))
      return task_marker_state::can_move;
  return task_marker_state::can_add;
}

bool place_task_marker_cai(mm::mission& m, const std::string& leg_id, const std::string& task_id)
{
  const auto state = task_marker_state_cai(m, leg_id, task_id);
  if (state == task_marker_state::not_location || state == task_marker_state::already_here)
    return false;
  mm::leg* l = find_leg_cai(m, leg_id);
  if (l == nullptr)
    return false;
  mm::center_ref at;   // the leg's target task: empty = "the leg target"; else the task itself
  if (l->target.task != task_id)
    at.task = mm::task_ref{ leg_id, task_id };
  if (state == task_marker_state::can_move)
  {
    for (auto& mk : l->markers)   // the first single marker moves; its object and height stay
      if (auto* s = std::get_if<mm::marker_single>(&mk.kind))
      {
        s->at = at;
        return true;
      }
    return false;
  }
  mm::marker        mk;
  mm::marker_single single;
  single.object = ensure_marker_object_cai(m);
  single.at     = at;
  mk.kind       = std::move(single);
  l = find_leg_cai(m, leg_id);   // ensure_marker_object_cai may grow m.objects only; the leg pointer stays valid, re-read anyway
  l->markers.push_back(std::move(mk));
  return true;
}

// The "marker" object: added (v3's land_hover01.obj from the random pack) when missing.
std::string ensure_marker_object_cai(mm::mission& m)
{
  for (const auto& o : m.objects)
    if (o.id == mm::k_default_marker_object)
      return o.id;
  mm::object_file f;
  f.id   = mm::k_default_marker_object;
  f.file = mx::mission::io::k_default_marker_file;
  m.objects.push_back(std::move(f));
  return mm::k_default_marker_object;
}

// Deletes a marker.
bool delete_marker_cai(mm::mission& m, const std::string& leg_id, std::size_t index)
{
  mm::leg* l = find_leg_cai(m, leg_id);
  if (l == nullptr || index >= l->markers.size())
    return false;
  l->markers.erase(l->markers.begin() + static_cast<long>(index));
  return true;
}

// Adds an instance. See edit_ops.hpp.
std::string add_instance_cai(mm::mission& m, const std::string& leg_id, const std::string& object_id,
                             const mx::sim::plane_state& plane)
{
  mm::instance in;
  in.id     = unique_id_cai("instance", instance_ids_cai(m));
  in.object = object_id;

  if (leg_id.empty())
  {
    // Mission level: "target" does not work there, so it stands at the plane.
    mm::point p;
    p.lat    = plane.lat;
    p.lon    = plane.lon;
    in.at.at = p;
    m.instances.push_back(std::move(in));
    return m.instances.back().id;
  }

  mm::leg* l = find_leg_cai(m, leg_id);
  if (l == nullptr)
    return {};
  l->instances.push_back(std::move(in));   // "at" empty = the leg target
  return l->instances.back().id;
}

// Deletes an instance.
bool delete_instance_cai(mm::mission& m, const std::string& leg_id, const std::string& instance_id)
{
  auto lmbda_is_it = [&](const mm::instance& in) { return in.id == instance_id; };
  if (leg_id.empty())
    return erase_from_cai(m.instances, lmbda_is_it);
  mm::leg* l = find_leg_cai(m, leg_id);
  return l != nullptr && erase_from_cai(l->instances, lmbda_is_it);
}

// Adds a trigger. See edit_ops.hpp.
std::string add_trigger_cai(mm::mission& m, const mx::sim::plane_state& plane)
{
  std::set<std::string> used;
  for (const auto& t : m.triggers)
    used.insert(t.id);

  mm::trigger    t;
  mm::area_circle circle;
  mm::center_ref center;
  mm::point      p;
  p.lat            = plane.lat;
  p.lon            = plane.lon;
  center.at        = p;
  circle.center    = center;
  circle.radius_m  = 50.0;
  t.id             = unique_id_cai("trigger", used);
  t.when.where.shape = circle;
  m.triggers.push_back(std::move(t));
  return m.triggers.back().id;
}

// Deletes a trigger.
bool delete_trigger_cai(mm::mission& m, const std::string& trigger_id)
{
  return erase_from_cai(m.triggers, [&](const mm::trigger& t) { return t.id == trigger_id; });
}

// Moves a trigger.
bool move_trigger_cai(mm::mission& m, const std::string& trigger_id, int direction)
{
  return move_in_cai(m.triggers, [&](const mm::trigger& t) { return t.id == trigger_id; }, direction);
}

// Adds a message. See edit_ops.hpp.
std::string add_message_cai(mm::mission& m)
{
  std::set<std::string> used;
  for (const auto& msg : m.messages)
    used.insert(msg.id);

  mm::message msg;
  msg.id       = unique_id_cai("message", used);
  msg.text.how = mm::text_block::form::single;
  msg.text.lines.push_back("New message.");
  m.messages.push_back(std::move(msg));
  return m.messages.back().id;
}

// Deletes a message.
bool delete_message_cai(mm::mission& m, const std::string& message_id)
{
  return erase_from_cai(m.messages, [&](const mm::message& msg) { return msg.id == message_id; });
}

// Adds a 3D object entry. See edit_ops.hpp.
std::string add_object_cai(mm::mission& m)
{
  std::set<std::string> used;
  for (const auto& o : m.objects)
    used.insert(o.id);

  mm::object_file o;
  o.id   = unique_id_cai("object", used);
  o.file = "new_object.obj";
  m.objects.push_back(std::move(o));
  return m.objects.back().id;
}

// Deletes a 3D object entry.
bool delete_object_cai(mm::mission& m, const std::string& object_id)
{
  return erase_from_cai(m.objects, [&](const mm::object_file& o) { return o.id == object_id; });
}

// The outline's search. See edit_ops.hpp.
bool matches_filter_cai(const std::string& text, const std::string& filter)
{
  if (filter.empty())
    return true;
  auto lmbda_lower = [](unsigned char c) { return static_cast<char>(std::tolower(c)); };
  std::string t = text;
  std::string f = filter;
  std::transform(t.begin(), t.end(), t.begin(), lmbda_lower);
  std::transform(f.begin(), f.end(), f.begin(), lmbda_lower);
  return t.find(f) != std::string::npos;
}

} // namespace mx::designer::ops
