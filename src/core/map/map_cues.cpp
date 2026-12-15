// =====================================================================================
// core/map/map_cues.cpp
// Developer: Snagar.Dev
//
// Role:
//   Builds the 2D map cue shapes (see map_cues.hpp).
// =====================================================================================

#include "core/map/map_cues.hpp"

#include <algorithm>
#include <variant>

#include "core/mission/defaults.hpp"

namespace mx::map
{
namespace
{

namespace mm = mx::mission;
namespace me = mx::engine;

// The leg's status, or nullptr.
const me::leg_status* status_of_cai(const me::mission_runner_cai& runner, const std::string& leg_id)
{
  for (const auto& ls : runner.legs_cai())
    if (ls.id == leg_id)
      return &ls;
  return nullptr;
}

bool task_done_cai(const me::leg_status* ls, const std::string& task_id)
{
  if (ls == nullptr)
    return false;
  for (const auto& ts : ls->tasks)
    if (ts.id == task_id)
      return ts.state == me::task_state::done;
  return false;
}

// builder
// Role: collects the shapes of one build_cues_cai() call.
struct builder
{
  const me::mission_runner_cai& runner;
  const cue_options&            options;
  std::vector<cue_shape>        out;

  void add_cai(cue_kind kind, std::vector<geo_point> points, bool closed, bool dim, bool done, std::string label)
  {
    if (points.empty())
      return;
    out.push_back(cue_shape{ kind, std::move(points), closed, dim, done, std::move(label) });
  }

  void add_point_cai(cue_kind kind, const std::optional<geo_point>& p, bool dim, std::string label)
  {
    if (p)
      add_cai(kind, { *p }, false, dim, false, std::move(label));
  }

  // An area: its circle or polygon. A circle without a center is around the leg's target.
  void add_area_cai(cue_kind kind, const mm::area& a, const std::string& leg_id, bool dim, bool done, const std::string& label)
  {
    if (const auto* c = std::get_if<mm::area_circle>(&a.shape))
    {
      const auto   center   = c->center ? runner.resolve_cai(*c->center, leg_id) : runner.leg_target_cai(leg_id);
      const double radius_m = c->radius_m ? *c->radius_m : c->radius_nm.value_or(0.0) * me::k_m_per_nm;
      if (center && radius_m > 0.0)
        add_cai(kind, circle_points_cai(*center, radius_m), true, dim, done, label);
      return;
    }
    const auto&            poly = std::get<mm::area_polygon>(a.shape);
    std::vector<geo_point> pts;
    for (const auto& p : poly.points)
      pts.push_back({ p.lat, p.lon });
    if (pts.size() >= 3)
      add_cai(kind, std::move(pts), true, dim, done, label);
  }

  // One leg: target, task areas, land / hover rings, markers (and instances: Designer).
  void add_leg_cai(const mm::leg& l, bool dim)
  {
    const auto* ls = status_of_cai(runner, l.id);

    // step 1: the tasks
    for (const auto& t : l.tasks)
    {
      const bool done = task_done_cai(ls, t.id);
      if (const auto* loc = std::get_if<mm::task_location>(&t.kind))
        add_area_cai(cue_kind::task_area, loc->where, l.id, dim, done, t.id);
      else if (const auto* lh = std::get_if<mm::task_land_hover>(&t.kind))
      {
        const auto at = runner.resolve_cai(lh->at, l.id);
        if (!at)
          continue;
        const double hover_m = lh->hover && lh->hover->radius_m ? *lh->hover->radius_m : mm::k_default_hover_radius_m;
        const double land_m  = lh->land && lh->land->radius_m ? *lh->land->radius_m : mm::k_default_land_radius_m;
        add_cai(cue_kind::land_ring, circle_points_cai(*at, land_m), true, dim, done, t.id);
        add_cai(cue_kind::hover_ring, circle_points_cai(*at, hover_m), true, dim, done, "");
      }
    }

    // step 2: the target (on top of its task)
    add_point_cai(cue_kind::target, runner.leg_target_cai(l.id), dim, l.title.value_or(l.id));

    // step 3: markers
    for (const auto& m : l.markers)
    {
      if (const auto* single = std::get_if<mm::marker_single>(&m.kind))
        add_point_cai(cue_kind::marker, runner.resolve_cai(single->at, l.id), dim, "");
      else if (const auto* ring = std::get_if<mm::marker_ring>(&m.kind))
      {
        const auto center = ring->center ? runner.resolve_cai(*ring->center, l.id) : runner.leg_target_cai(l.id);
        if (center && ring->radius_m > 0.0)
          add_cai(cue_kind::marker, circle_points_cai(*center, ring->radius_m), true, dim, false, "");
      }
    }

    // step 4: instances (Designer only)
    if (options.mode == cue_mode::designer)
      for (const auto& in : l.instances)
        add_point_cai(cue_kind::instance, runner.resolve_cai(in.at, l.id), dim, in.id);
  }
};

} // namespace

std::vector<geo_point> circle_points_cai(const geo_point& center, double radius_m)
{
  std::vector<geo_point> pts;
  pts.reserve(k_circle_points);
  for (int i = 0; i < k_circle_points; ++i)
    pts.push_back(me::destination_cai(center, 360.0 * i / k_circle_points, radius_m));
  return pts;
}

std::vector<cue_shape> build_cues_cai(const me::mission_runner_cai& runner, const cue_options& options)
{
  builder     b{ runner, options, {} };
  const auto& m        = runner.mission_cai();
  const bool  designer = options.mode == cue_mode::designer;

  // step 1: the route: the start, then each leg's target in order (the pilot: visible legs)
  std::vector<geo_point> route;
  if (m.start.lat != 0.0 || m.start.lon != 0.0)
    route.push_back({ m.start.lat, m.start.lon });
  for (const auto& l : m.flight_plan.legs)
  {
    const auto* ls = status_of_cai(runner, l.id);
    if (!designer && ls != nullptr && !ls->revealed)
      continue;
    if (const auto t = runner.leg_target_cai(l.id))
      route.push_back(*t);
  }
  if (route.size() >= 2)
    b.add_cai(cue_kind::route, route, false, false, false, "");

  // step 2: the start (Designer)
  if (designer && !route.empty() && (m.start.lat != 0.0 || m.start.lon != 0.0))
    b.add_point_cai(cue_kind::start, geo_point{ m.start.lat, m.start.lon }, false, m.start.icao.value_or("start"));

  // step 3: the legs
  if (designer)
  {
    for (const auto& l : m.flight_plan.legs)
      b.add_leg_cai(l, !options.selected_leg.empty() && l.id != options.selected_leg);
  }
  else if (const auto* active = runner.active_leg_cai())
  {
    for (const auto& l : m.flight_plan.legs)
      if (l.id == active->id)
        b.add_leg_cai(l, false);
  }

  // step 4: triggers and mission instances (Designer only)
  if (designer)
  {
    for (const auto& t : m.triggers)
    {
      const auto& legs = t.active_in_legs;
      const bool  dim  = !options.selected_leg.empty() && !legs.empty() && std::find(legs.begin(), legs.end(), options.selected_leg) == legs.end();
      b.add_area_cai(cue_kind::trigger_area, t.when.where, options.selected_leg, dim, false, t.id);
    }
    for (const auto& in : m.instances)
      b.add_point_cai(cue_kind::instance, runner.resolve_cai(in.at, options.selected_leg), false, in.id);
  }
  return std::move(b.out);
}

std::array<float, 4> cue_color_cai(const cue_shape& shape, bool dark_map)
{
  // bright, saturated colours (FIXES M2)
  const std::array<float, 4> black_or_white = dark_map ? std::array<float, 4>{ 1.0f, 1.0f, 1.0f, 1.0f } : std::array<float, 4>{ 0.05f, 0.05f, 0.05f, 1.0f };
  const std::array<float, 4> green          = { 0.10f, 0.85f, 0.20f, 1.0f };
  std::array<float, 4>       c              = black_or_white;
  switch (shape.kind)
  {
    case cue_kind::route:        c = black_or_white; break;
    case cue_kind::start:        c = green; break;
    case cue_kind::target:       c = { 1.00f, 0.10f, 0.10f, 1.0f }; break;   // red
    case cue_kind::task_area:    c = { 0.00f, 0.45f, 1.00f, 1.0f }; break;   // blue
    case cue_kind::land_ring:    c = { 0.10f, 0.55f, 1.00f, 1.0f }; break;   // blue
    case cue_kind::hover_ring:   c = { 0.60f, 0.20f, 1.00f, 1.0f }; break;   // purple
    case cue_kind::marker:       c = { 0.90f, 0.10f, 0.90f, 1.0f }; break;   // magenta
    case cue_kind::trigger_area: c = { 1.00f, 0.55f, 0.00f, 1.0f }; break;   // orange
    case cue_kind::instance:     c = black_or_white; break;
  }
  if (shape.done)
    c = green;
  if (shape.dim)
    c[3] = 0.35f;
  return c;
}

std::array<float, 4> cue_edge_color_cai(const cue_shape& shape, bool dark_map)
{
  // dark on the light VFR map, light on the dark IFR maps
  std::array<float, 4> e = dark_map ? std::array<float, 4>{ 1.0f, 1.0f, 1.0f, 0.8f } : std::array<float, 4>{ 0.0f, 0.0f, 0.0f, 0.6f };
  if (shape.dim)
    e[3] = 0.2f;
  return e;
}

bool cue_has_label_cai(const cue_shape& shape)
{
  return !shape.label.empty() && !shape.dim
         && (shape.kind == cue_kind::target || shape.kind == cue_kind::task_area || shape.kind == cue_kind::land_ring);
}

geo_point cue_label_at_cai(const cue_shape& shape)
{
  if (shape.points.size() == 1 || !shape.closed)
    return shape.points.front();
  return me::polygon_center_cai(shape.points);
}

} // namespace mx::map
