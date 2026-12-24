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

namespace
{
// "land" -> "land_2", "land_2" -> "land_3": the base without a _N ending, then the next free N
std::string copy_id_cai(const std::string& id, const std::set<std::string>& used)
{
  std::string base = id;
  const auto  us   = base.rfind('_');
  if (us != std::string::npos && us + 1 < base.size() && base.find_first_not_of("0123456789", us + 1) == std::string::npos)
    base = base.substr(0, us);
  for (int n = 2;; ++n)
  {
    std::string candidate = base + "_" + std::to_string(n);
    if (used.count(candidate) == 0)
      return candidate;
  }
}

void repoint_leg_cai(mm::center_ref& c, const std::string& from, const std::string& to)
{
  if (c.leg_target && *c.leg_target == from)
    c.leg_target = to;
  if (c.task && c.task->leg == from)
    c.task->leg = to;
}
} // namespace

std::string duplicate_leg_cai(mm::mission& m, const std::string& leg_id)
{
  auto& legs = m.flight_plan.legs;
  for (std::size_t i = 0; i < legs.size(); ++i)
  {
    if (legs[i].id != leg_id)
      continue;
    std::set<std::string> used;
    for (const auto& l : legs)
      used.insert(l.id);
    mm::leg copy = legs[i];
    copy.id      = copy_id_cai(leg_id, used);
    // what pointed at the original leg inside it now points at the copy
    for (auto& t : copy.tasks)
    {
      if (auto* lh = std::get_if<mm::task_land_hover>(&t.kind))
        repoint_leg_cai(lh->at, leg_id, copy.id);
      if (auto* loc = std::get_if<mm::task_location>(&t.kind))
        if (auto* c = std::get_if<mm::area_circle>(&loc->where.shape); c != nullptr && c->center)
          repoint_leg_cai(*c->center, leg_id, copy.id);
    }
    for (auto& in : copy.instances)
      repoint_leg_cai(in.at, leg_id, copy.id);
    const std::string id = copy.id;
    legs.insert(legs.begin() + static_cast<std::ptrdiff_t>(i) + 1, std::move(copy));
    return id;
  }
  return {};
}

std::string duplicate_task_cai(mm::mission& m, const std::string& leg_id, const std::string& task_id)
{
  mm::leg* l = find_leg_cai(m, leg_id);
  if (l == nullptr)
    return {};
  std::set<std::string> used;
  for (const auto& t : l->tasks)
    used.insert(t.id);
  for (std::size_t i = 0; i < l->tasks.size(); ++i)
    if (l->tasks[i].id == task_id)
    {
      mm::task copy = l->tasks[i];
      copy.id       = copy_id_cai(task_id, used);
      const std::string id = copy.id;
      l->tasks.insert(l->tasks.begin() + static_cast<std::ptrdiff_t>(i) + 1, std::move(copy));
      return id;
    }
  return {};
}

std::string duplicate_marker_cai(mm::mission& m, const std::string& leg_id, std::size_t index)
{
  mm::leg* l = find_leg_cai(m, leg_id);
  if (l == nullptr || index >= l->markers.size())
    return {};
  mm::marker copy = l->markers[index];
  l->markers.insert(l->markers.begin() + static_cast<std::ptrdiff_t>(index) + 1, std::move(copy));
  return std::to_string(index + 1);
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

namespace
{

double target_meters_cai(double lat1, double lon1, double lat2, double lon2)
{
  constexpr double k_rad = 3.14159265358979323846 / 180.0;
  const double     dlat  = (lat2 - lat1) * k_rad;
  const double     dlon  = (lon2 - lon1) * k_rad;
  const double     a     = std::sin(dlat / 2) * std::sin(dlat / 2) + std::cos(lat1 * k_rad) * std::cos(lat2 * k_rad) * std::sin(dlon / 2) * std::sin(dlon / 2);
  return 2.0 * 6371000.0 * std::asin(std::min(1.0, std::sqrt(a)));
}

} // namespace

std::string add_area_task_cai(mm::mission& m, const std::string& leg_id, const target_area& area, bool on_ground, const std::string& prefix)
{
  mm::leg* leg = find_leg_cai(m, leg_id);
  if (leg == nullptr)
    return {};
  std::set<std::string> used;
  for (const auto& task : leg->tasks)
    used.insert(task.id);
  auto lmbda_round = [](double value) { return std::round(value * 1e8) / 1e8; };
  mm::task          task;
  mm::task_location location;
  task.id = unique_id_cai(prefix, used);
  if (area.polygon.size() >= 3)
  {
    mm::area_polygon poly;
    for (const auto& [lat, lon] : area.polygon)
      poly.points.push_back(mm::point{ lmbda_round(lat), lmbda_round(lon), std::nullopt, {} });
    location.where.shape = std::move(poly);
  }
  else
  {
    mm::area_circle circle;
    mm::center_ref center;
    center.at            = mm::point{ lmbda_round(area.center_lat), lmbda_round(area.center_lon), std::nullopt, {} };
    circle.center        = center;
    circle.radius_m      = std::ceil(area.radius_m);
    location.where.shape = std::move(circle);
  }
  if (on_ground)
    location.on_ground = true;
  task.kind = std::move(location);
  leg->tasks.push_back(std::move(task));
  if (!leg->target.has_task())
    leg->target.task = leg->tasks.back().id;
  return leg->tasks.back().id;
}

std::string set_leg_target_area_cai(mm::mission& m, const std::string& leg_id, const target_area& area, const std::string& icao, const std::string& name)
{
  mm::leg* l = find_leg_cai(m, leg_id);
  if (l == nullptr)
    return "the leg was not found";
  if (!l->target.has_task())
    return "this leg has no target task";
  mm::task* t = nullptr;
  for (auto& x : l->tasks)
    if (x.id == l->target.task)
      t = &x;
  if (t == nullptr)
    return "the target task was not found";

  const bool is_polygon = area.polygon.size() >= 3;
  double     clat       = area.center_lat;
  double     clon       = area.center_lon;
  double     radius     = area.radius_m;
  if (is_polygon)
  {
    clat = 0.0;
    clon = 0.0;
    for (const auto& [la, lo] : area.polygon)
    {
      clat += la;
      clon += lo;
    }
    clat /= static_cast<double>(area.polygon.size());
    clon /= static_cast<double>(area.polygon.size());
    radius = 0.0;
    for (const auto& [la, lo] : area.polygon)
      radius = std::max(radius, target_meters_cai(clat, clon, la, lo));
  }
  auto lmbda_round = [](double v) { return std::round(v * 1e8) / 1e8; };
  mm::center_ref center;
  center.at = mm::point{ lmbda_round(clat), lmbda_round(clon), std::nullopt, {} };

  if (auto* lh = std::get_if<mm::task_land_hover>(&t->kind))
  {
    lh->at = center;
    if (!lh->land)
      lh->land = mm::land_rule{};
    lh->land->radius_m = std::ceil(radius);
  }
  else if (auto* loc = std::get_if<mm::task_location>(&t->kind))
  {
    if (is_polygon)
    {
      mm::area_polygon poly;
      for (const auto& [la, lo] : area.polygon)
        poly.points.push_back(mm::point{ lmbda_round(la), lmbda_round(lo), std::nullopt, {} });
      loc->where.shape = std::move(poly);
    }
    else
    {
      mm::area_circle c;
      c.center   = center;
      c.radius_m = radius;
      loc->where.shape = std::move(c);
    }
    loc->on_ground = true;
  }
  else
    return "the target task has no position";

  if (!icao.empty())
    l->target.icao = icao;
  if (!name.empty() && (!l->target.name || l->target.name->empty()))
    l->target.name = name;
  return {};
}

namespace
{

using pos = std::optional<std::pair<double, double>>;

pos center_ref_pos_cai(const mm::mission& m, const std::string& leg_id, const mm::center_ref& c, int depth);

const mm::leg* find_leg_const_cai(const mm::mission& m, const std::string& id)
{
  for (const auto& l : m.flight_plan.legs)
    if (l.id == id)
      return &l;
  return nullptr;
}

pos area_pos_cai(const mm::mission& m, const std::string& leg_id, const mm::area& a, int depth)
{
  if (const auto* c = std::get_if<mm::area_circle>(&a.shape))
    return c->center ? center_ref_pos_cai(m, leg_id, *c->center, depth + 1) : center_ref_pos_cai(m, leg_id, mm::center_ref{}, depth + 1);
  if (const auto* poly = std::get_if<mm::area_polygon>(&a.shape); poly != nullptr && !poly->points.empty())
  {
    double la = 0.0;
    double lo = 0.0;
    for (const auto& p : poly->points)
    {
      la += p.lat;
      lo += p.lon;
    }
    const double n = static_cast<double>(poly->points.size());
    return std::make_pair(la / n, lo / n);
  }
  return std::nullopt;
}

pos task_pos_cai(const mm::mission& m, const std::string& leg_id, const std::string& task_id, int depth)
{
  const mm::leg* l = find_leg_const_cai(m, leg_id);
  if (l == nullptr || depth > 8)
    return std::nullopt;
  for (const auto& t : l->tasks)
    if (t.id == task_id)
    {
      if (const auto* lh = std::get_if<mm::task_land_hover>(&t.kind))
        return center_ref_pos_cai(m, leg_id, lh->at, depth + 1);
      if (const auto* loc = std::get_if<mm::task_location>(&t.kind))
        return area_pos_cai(m, leg_id, loc->where, depth + 1);
    }
  return std::nullopt;
}

pos leg_target_pos_cai(const mm::mission& m, const std::string& leg_id, int depth)
{
  const mm::leg* l = find_leg_const_cai(m, leg_id);
  if (l == nullptr || !l->target.has_task())
    return std::nullopt;
  return task_pos_cai(m, leg_id, l->target.task, depth + 1);
}

pos center_ref_pos_cai(const mm::mission& m, const std::string& leg_id, const mm::center_ref& c, int depth)
{
  if (depth > 8)
    return std::nullopt;   // a loop of references
  if (c.at)
    return std::make_pair(c.at->lat, c.at->lon);
  if (c.leg_target)
    return leg_target_pos_cai(m, *c.leg_target, depth + 1);
  if (c.task)
    return task_pos_cai(m, c.task->leg, c.task->task, depth + 1);
  if (c.trigger)
  {
    for (const auto& t : m.triggers)
      if (t.id == *c.trigger)
        return area_pos_cai(m, leg_id, t.when.where, depth + 1);
    return std::nullopt;
  }
  if (c.plane)
    return std::nullopt;
  return leg_target_pos_cai(m, leg_id, depth + 1);   // nothing set: the owning leg's target
}

} // namespace

std::optional<std::pair<double, double>> item_position_cai(const mm::mission& m, const item_ref& item)
{
  switch (item.kind)
  {
    case item_kind::start: return std::make_pair(m.start.lat, m.start.lon);
    case item_kind::leg: return leg_target_pos_cai(m, item.leg, 0);
    case item_kind::task: return task_pos_cai(m, item.leg, item.id, 0);
    case item_kind::marker:
    {
      const mm::leg* l = find_leg_const_cai(m, item.leg);
      if (l == nullptr || item.index >= l->markers.size())
        return std::nullopt;
      const auto& mk = l->markers[item.index];
      if (const auto* s = std::get_if<mm::marker_single>(&mk.kind))
        return center_ref_pos_cai(m, item.leg, s->at, 0);
      if (const auto* r = std::get_if<mm::marker_ring>(&mk.kind))
        return r->center ? center_ref_pos_cai(m, item.leg, *r->center, 0) : leg_target_pos_cai(m, item.leg, 0);
      return std::nullopt;
    }
    case item_kind::instance:
    {
      const mm::leg* l = find_leg_const_cai(m, item.leg);
      if (l == nullptr)
        return std::nullopt;
      for (const auto& in : l->instances)
        if (in.id == item.id)
          return center_ref_pos_cai(m, item.leg, in.at, 0);
      return std::nullopt;
    }
    case item_kind::trigger:
      for (const auto& t : m.triggers)
        if (t.id == item.id)
          return area_pos_cai(m, item.leg, t.when.where, 0);
      return std::nullopt;
    default: return std::nullopt;
  }
}

namespace
{

mm::center_ref fixed_point_cai(double lat, double lon)
{
  mm::center_ref c;
  c.at = mm::point{ std::round(lat * 1e8) / 1e8, std::round(lon * 1e8) / 1e8, std::nullopt, {} };
  return c;
}

// a circle gets a fixed centre; a polygon is shifted so its centre lands on lat / lon
bool move_area_cai(mm::area& a, double lat, double lon)
{
  if (auto* c = std::get_if<mm::area_circle>(&a.shape))
  {
    c->center = fixed_point_cai(lat, lon);
    return true;
  }
  if (auto* poly = std::get_if<mm::area_polygon>(&a.shape); poly != nullptr && !poly->points.empty())
  {
    double clat = 0.0;
    double clon = 0.0;
    for (const auto& p : poly->points)
    {
      clat += p.lat;
      clon += p.lon;
    }
    clat /= static_cast<double>(poly->points.size());
    clon /= static_cast<double>(poly->points.size());
    for (auto& p : poly->points)
    {
      p.lat += lat - clat;
      p.lon += lon - clon;
    }
    return true;
  }
  return false;
}

} // namespace

std::string move_item_to_cai(mm::mission& m, const item_ref& item, double lat, double lon, std::optional<double> heading_deg, const std::string& icao,
                             const std::string& name)
{
  switch (item.kind)
  {
    case item_kind::start:
      m.start.lat = std::round(lat * 1e8) / 1e8;
      m.start.lon = std::round(lon * 1e8) / 1e8;
      if (heading_deg)
        m.start.heading_deg = mm::round_heading_cai(*heading_deg);
      m.start.elev_ft.reset();   // on the ground
      if (!icao.empty())
        m.start.icao = icao;
      if (!name.empty())
        m.start.name = name;
      return {};
    case item_kind::leg:
    {
      target_area park;
      park.center_lat = lat;
      park.center_lon = lon;
      return set_leg_target_area_cai(m, item.leg, park, icao, name);
    }
    case item_kind::task:
    {
      mm::leg* l = find_leg_cai(m, item.leg);
      if (l == nullptr)
        return "the leg was not found";
      for (auto& t : l->tasks)
        if (t.id == item.id)
        {
          if (auto* lh = std::get_if<mm::task_land_hover>(&t.kind))
          {
            lh->at = fixed_point_cai(lat, lon);
            return {};
          }
          if (auto* loc = std::get_if<mm::task_location>(&t.kind))
            return move_area_cai(loc->where, lat, lon) ? std::string{} : std::string("the task has no area to move");
          return "the task has no position";
        }
      return "the task was not found";
    }
    case item_kind::marker:
    {
      mm::leg* l = find_leg_cai(m, item.leg);
      if (l == nullptr || item.index >= l->markers.size())
        return "the marker was not found";
      auto& mk = l->markers[item.index];
      if (auto* s = std::get_if<mm::marker_single>(&mk.kind))
        s->at = fixed_point_cai(lat, lon);
      else if (auto* r = std::get_if<mm::marker_ring>(&mk.kind))
        r->center = fixed_point_cai(lat, lon);
      return {};
    }
    case item_kind::instance:
    {
      mm::leg* l = find_leg_cai(m, item.leg);
      if (l == nullptr)
        return "the leg was not found";
      for (auto& in : l->instances)
        if (in.id == item.id)
        {
          in.at = fixed_point_cai(lat, lon);
          if (heading_deg)
            in.heading_deg = mm::round_heading_cai(*heading_deg);
          return {};
        }
      return "the instance was not found";
    }
    case item_kind::trigger:
      for (auto& t : m.triggers)
        if (t.id == item.id)
          return move_area_cai(t.when.where, lat, lon) ? std::string{} : std::string("the trigger has no area to move");
      return "the trigger was not found";
    default: return "select the start, a leg, a task, a marker, an instance or a trigger first";
  }
}

// build 48: the positions to fit on the map. See edit_ops.hpp.
std::vector<std::pair<double, double>> flight_plan_points_cai(const mm::mission& m, const std::string& leg_id)
{
  std::vector<std::pair<double, double>> out;
  auto lmbda_add = [&](const item_ref& r) {
    if (const auto p = item_position_cai(m, r))
      out.push_back(*p);
  };
  if (leg_id.empty())
    lmbda_add({ item_kind::start, "", "", 0 });
  for (const auto& l : m.flight_plan.legs)
  {
    if (!leg_id.empty() && l.id != leg_id)
      continue;
    lmbda_add({ item_kind::leg, l.id, "", 0 });
    for (const auto& t : l.tasks)
      lmbda_add({ item_kind::task, l.id, t.id, 0 });
    for (std::size_t i = 0; i < l.markers.size(); ++i)
      lmbda_add({ item_kind::marker, l.id, "", i });
    for (const auto& in : l.instances)
      lmbda_add({ item_kind::instance, l.id, in.id, 0 });
  }
  return out;
}

// build 48: "Add waypoint". See edit_ops.hpp.
std::string add_waypoint_task_cai(mm::mission& m, const std::string& leg_id, double lat, double lon, double radius_m)
{
  mm::leg* l = find_leg_cai(m, leg_id);
  if (l == nullptr)
    return {};
  std::set<std::string> used;
  for (const auto& t : l->tasks)
    used.insert(t.id);
  mm::task          t;
  mm::task_location loc;
  mm::area_circle   circle;
  t.id            = unique_id_cai("waypoint", used);
  t.mandatory     = false;
  mm::point         p;
  p.lat           = std::round(lat * 1e8) / 1e8;
  p.lon           = std::round(lon * 1e8) / 1e8;
  mm::center_ref    c;
  c.at            = p;
  circle.center   = c;
  circle.radius_m = radius_m;
  loc.where.shape = circle;   // on_ground left out: any height
  t.kind          = std::move(loc);
  l->tasks.push_back(std::move(t));
  if (!l->target.has_task())
    l->target.task = l->tasks.back().id;   // a leg without a target: this becomes it
  return l->tasks.back().id;
}

// build 48: "Convert to start". See edit_ops.hpp.
std::string convert_leg_to_start_cai(mm::mission& m, const std::string& leg_id)
{
  const mm::leg* l = find_leg_const_cai(m, leg_id);
  if (l == nullptr)
    return "There is no leg " + leg_id + ".";
  const auto p = item_position_cai(m, { item_kind::leg, leg_id, "", 0 });
  if (!p)
    return "The leg's target has no fixed position.";
  const auto icao = l->target.icao;
  const auto name = l->target.name;
  m.start.lat     = std::round(p->first * 1e8) / 1e8;
  m.start.lon     = std::round(p->second * 1e8) / 1e8;
  m.start.elev_ft.reset();   // on the ground
  m.start.icao = icao;
  m.start.name = name;
  delete_leg_cai(m, leg_id);
  return {};
}

// build 48: the start at the plane. See edit_ops.hpp.
void set_start_from_plane_cai(mm::mission& m, const mx::sim::plane_state& plane)
{
  constexpr double k_earth_radius_m = 6371000.0;
  constexpr double k_rad            = 3.14159265358979323846 / 180.0;
  const double     dlat             = (plane.lat - m.start.lat) * k_rad;
  const double     dlon             = (plane.lon - m.start.lon) * k_rad;
  const double     a = std::sin(dlat / 2) * std::sin(dlat / 2)
                   + std::cos(m.start.lat * k_rad) * std::cos(plane.lat * k_rad) * std::sin(dlon / 2) * std::sin(dlon / 2);
  const double moved_m = 2.0 * k_earth_radius_m * std::asin(std::min(1.0, std::sqrt(a)));
  if (moved_m > k_start_same_airport_m)
  {
    m.start.icao.reset();
    m.start.name.reset();
  }
  m.start.lat         = std::round(plane.lat * 1e8) / 1e8;
  m.start.lon         = std::round(plane.lon * 1e8) / 1e8;
  m.start.elev_ft     = std::round(plane.elev_m / 0.3048);
  m.start.heading_deg = mm::round_heading_cai(plane.heading_deg);
}

bool make_waypoint_target_cai(mm::mission& m, const std::string& leg_id)
{
  mm::leg* l = find_leg_cai(m, leg_id);
  if (l == nullptr || !l->target.has_task())
    return false;
  for (auto& t : l->tasks)
    if (t.id == l->target.task)
    {
      t.mandatory = false;
      if (auto* loc = std::get_if<mm::task_location>(&t.kind))
        loc->on_ground.reset();   // any height
      // "land" -> "waypoint" (when free), so the outline says what it is
      if (t.id == "land" && std::none_of(l->tasks.begin(), l->tasks.end(), [](const mm::task& x) { return x.id == "waypoint"; }))
      {
        t.id          = "waypoint";
        l->target.task = "waypoint";
      }
      return true;
    }
  return false;
}

std::string add_leg_at_cai(mm::mission& m, double lat, double lon, const std::string& icao, const std::string& name, double park_radius_m)
{
  mx::sim::plane_state p;
  p.lat               = lat;
  p.lon               = lon;
  p.on_ground         = true;
  const std::string id = add_leg_cai(m, p);
  target_area       park;
  park.center_lat = lat;
  park.center_lon = lon;
  park.radius_m   = park_radius_m;
  set_leg_target_area_cai(m, id, park, icao, name);
  return id;
}

std::string set_leg_target_position_cai(mm::mission& m, const std::string& leg_id, double lat, double lon, const std::string& icao,
                                        const std::string& name)
{
  mm::leg* l = find_leg_cai(m, leg_id);
  if (l == nullptr)
    return "the leg was not found";
  if (!l->target.has_task())
    return "this leg has no target task";
  mm::task* t = nullptr;
  for (auto& x : l->tasks)
    if (x.id == l->target.task)
      t = &x;
  if (t == nullptr)
    return "the target task was not found";

  mm::center_ref fixed;
  fixed.at = mm::point{ lat, lon, std::nullopt, {} };
  if (auto* lh = std::get_if<mm::task_land_hover>(&t->kind))
    lh->at = fixed;
  else if (auto* loc = std::get_if<mm::task_location>(&t->kind))
  {
    if (auto* c = std::get_if<mm::area_circle>(&loc->where.shape))
      c->center = fixed;
    else if (auto* poly = std::get_if<mm::area_polygon>(&loc->where.shape); poly != nullptr && !poly->points.empty())
    {
      // shift every point so the centre lands on lat / lon
      double clat = 0.0;
      double clon = 0.0;
      for (const auto& p : poly->points)
      {
        clat += p.lat;
        clon += p.lon;
      }
      clat /= static_cast<double>(poly->points.size());
      clon /= static_cast<double>(poly->points.size());
      for (auto& p : poly->points)
      {
        p.lat += lat - clat;
        p.lon += lon - clon;
      }
    }
    else
      return "the target task has no area to move";
  }
  else
    return "the target task has no position";

  if (!icao.empty())
    l->target.icao = icao;
  if (!name.empty() && (!l->target.name || l->target.name->empty()))
    l->target.name = name;
  return {};
}

// The "marker" object: added when missing. build 47: marker_five_parts_02.obj (the target
// marker, as v3), plus "ring_marker" = land_hover01.obj for the land / hover rings.
std::string ensure_marker_object_cai(mm::mission& m)
{
  auto lmbda_add = [&](const char* id, const char* file) {
    for (const auto& o : m.objects)
      if (o.id == id)
        return;
    mm::object_file f;
    f.id   = id;
    f.file = file;
    m.objects.push_back(std::move(f));
  };
  lmbda_add(mm::k_default_marker_object, mx::mission::io::k_default_marker_file);
  lmbda_add(mm::k_default_ring_object, mx::mission::io::k_default_ring_file);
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
