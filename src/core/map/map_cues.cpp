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

#include "core/map/search_sketch.hpp"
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

  // The center of an area: a circle's center (the leg target without one), a polygon's average.
  std::optional<geo_point> area_center_cai(const mm::area& a, const std::string& leg_id) const
  {
    if (const auto* c = std::get_if<mm::area_circle>(&a.shape))
      return c->center ? runner.resolve_cai(*c->center, leg_id) : runner.leg_target_cai(leg_id);
    std::vector<geo_point> pts;
    for (const auto& p : std::get<mm::area_polygon>(a.shape).points)
      pts.push_back({ p.lat, p.lon });
    if (pts.empty())
      return std::nullopt;
    return me::polygon_center_cai(pts);
  }

  // An area: its circle or polygon. A circle without a center is around the leg's target.
  void add_area_cai(cue_kind kind, const mm::area& a, const std::string& leg_id, bool dim, bool done, const std::string& label)
  {
    if (const auto* c = std::get_if<mm::area_circle>(&a.shape))
    {
      const auto   center   = area_center_cai(a, leg_id);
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

  // A task's position (for its line from the plane).
  std::optional<geo_point> task_position_cai(const mm::task& t, const std::string& leg_id) const
  {
    if (const auto* loc = std::get_if<mm::task_location>(&t.kind))
      return area_center_cai(loc->where, leg_id);
    if (const auto* lh = std::get_if<mm::task_land_hover>(&t.kind))
      return runner.resolve_cai(lh->at, leg_id);
    return std::nullopt;
  }

  // True when the task can be done now: a running leg says so; a leg not started yet:
  // the task depends on nothing.
  static bool task_open_cai(const mm::task& t, const me::leg_status* ls)
  {
    if (ls != nullptr && ls->state == me::leg_state::active)
    {
      for (const auto& ts : ls->tasks)
        if (ts.id == t.id)
          return ts.state == me::task_state::active || ts.state == me::task_state::holding;
      return false;
    }
    if (ls != nullptr && ls->state != me::leg_state::waiting)
      return false;   // the leg is over
    return t.depends_on.empty();
  }

  // One leg: tasks, task lines, target, markers, instances (each as "show" allows).
  void add_leg_cai(const mm::leg& l, bool dim)
  {
    const auto& show = options.show;
    const auto* ls   = status_of_cai(runner, l.id);
    // build 95: the exact spot is not known: the pilot sees no task area, rings, task line or
    // scene objects; the Designer sees everything. build 98: and no star or marker either: only a
    // hand-drawn search area around the search ("?") marker
    if (l.unknown && options.mode != cue_mode::designer)
    {
      if (show.targets)
        if (const auto at = runner.shown_target_cai(l.id))
        {
          const auto sketch = flight_search_sketch_cai(*at);
          add_cai(cue_kind::search_area, sketch.stroke, false, false, false, l.title.value_or(l.id) + " (search area)");
          add_cai(cue_kind::search_area, sketch.stroke2, false, true, false, "");
        }
      // build 101: the cheat: a small treasure-map X on the real spot (two slightly crooked strokes)
      if (cheat_reveal_cai())
        if (const auto spot = runner.leg_target_cai(l.id))
        {
          const double arm = k_cheat_x_half_nm * mx::engine::k_m_per_nm;
          auto lmbda_stroke = [&](double bearing, double bend) {
            const auto from = mx::engine::destination_cai(*spot, bearing + 180.0, arm);
            const auto mid  = mx::engine::destination_cai(*spot, bearing + 90.0, arm * bend);
            const auto to   = mx::engine::destination_cai(*spot, bearing, arm * 1.08);
            add_cai(cue_kind::search_area, { from, mid, to }, false, false, false, "");
          };
          lmbda_stroke(42.0, 0.10);
          lmbda_stroke(133.0, -0.07);
        }
      return;
    }

    // step 1: the tasks
    for (const auto& t : l.tasks)
    {
      const bool done      = task_done_cai(ls, t.id);
      const bool mandatory = t.mandatory.value_or(mm::k_default_task_mandatory);
      if (const auto* loc = std::get_if<mm::task_location>(&t.kind))
      {
        if (mandatory ? show.mandatory_tasks : show.optional_tasks)
          add_area_cai(cue_kind::task_area, loc->where, l.id, dim, done, t.id);
      }
      else if (const auto* lh = std::get_if<mm::task_land_hover>(&t.kind); lh != nullptr && show.rings)
      {
        if (const auto at = runner.resolve_cai(lh->at, l.id))
        {
          const double hover_m = lh->hover && lh->hover->radius_m ? *lh->hover->radius_m : mm::k_default_hover_radius_m;
          const double land_m  = lh->land && lh->land->radius_m ? *lh->land->radius_m : mm::k_default_land_radius_m;
          add_cai(cue_kind::land_ring, circle_points_cai(*at, land_m), true, dim, done, t.id);
          if (mm::hover_allowed_cai(*lh))   // 102 fix7: landing only: no hover ring
            add_cai(cue_kind::hover_ring, circle_points_cai(*at, hover_m), true, dim, done, "");
        }
      }

      // a line from the plane to each task that can be done now (bright legs only)
      if (show.task_lines && options.plane && !dim && !done && task_open_cai(t, ls))
        if (const auto at = task_position_cai(t, l.id))
          add_cai(cue_kind::task_line, { *options.plane, *at }, false, false, false, "");
    }

    // step 2: the target (on top of its task)
    if (show.targets)
      add_point_cai(cue_kind::target, runner.leg_target_cai(l.id), dim, l.title.value_or(l.id));

    // step 3: markers
    if (show.markers)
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

    // step 4: the leg's instances
    if (show.instances)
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
  const auto& show     = options.show;
  const bool  designer = options.mode == cue_mode::designer;
  const bool  has_start = m.start.lat != 0.0 || m.start.lon != 0.0;

  // step 1: the route (opt-in): the start, then each leg's target in order (the pilot:
  // the legs it can see)
  if (show.route)
  {
    std::vector<geo_point> route;
    if (has_start)
      route.push_back({ m.start.lat, m.start.lon });
    for (const auto& l : m.flight_plan.legs)
    {
      const auto* ls = status_of_cai(runner, l.id);
      if (!designer && ls != nullptr && !ls->revealed)
        continue;
      if (const auto t = designer ? runner.leg_target_cai(l.id) : runner.shown_target_cai(l.id))   // build 95
        route.push_back(!designer && l.unknown ? flight_search_sketch_cai(*t).centre : *t);   // build 98: to the area's middle
    }
    if (route.size() >= 2)
      b.add_cai(cue_kind::route, route, false, false, false, "");
  }

  // step 2: the start (Designer, with the targets)
  if (designer && show.targets && has_start)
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

  // step 4: triggers (Designer only) and mission instances
  if (designer && show.triggers)
    for (const auto& t : m.triggers)
    {
      const auto& legs = t.active_in_legs;
      const bool  dim  = !options.selected_leg.empty() && !legs.empty() && std::find(legs.begin(), legs.end(), options.selected_leg) == legs.end();
      b.add_area_cai(cue_kind::trigger_area, t.when.where, options.selected_leg, dim, false, t.id);
    }
  if (show.instances)
    for (const auto& in : m.instances)
      b.add_point_cai(cue_kind::instance, runner.resolve_cai(in.at, options.selected_leg), false, in.id);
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
    case cue_kind::task_line:    c = { 0.00f, 0.45f, 1.00f, 0.9f }; break;   // blue, like the task areas
    case cue_kind::search_area:  c = { 0.84f, 0.19f, 0.14f, 0.86f }; break;   // build 98: a red marker pen (the Result map's)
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

namespace
{
bool g_cheat_reveal = false;   // build 101: this run only
} // namespace

void set_cheat_reveal_cai(bool on)
{
  g_cheat_reveal = on;
}

bool cheat_reveal_cai()
{
  return g_cheat_reveal;
}

} // namespace mx::map
