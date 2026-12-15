#pragma once
// =====================================================================================
// core/map/map_cues.hpp
// Developer: Snagar.Dev
//
// Role:
//   2D map cues (step 15): turns a mission (through its runner: positions, leg and task
//   states) into simple shapes in lat / lon - lines, closed rings, points with labels.
//   The plugin draws them on X-Plane's map (plugin/xp_map_layer); the test app draws them
//   in its "Map cues" window. No XPLM and no UI here, so it has unit tests.
//
// What is drawn (see cue_mode):
//   designer  everything: every leg (the selected leg bright, the others dimmed; all bright
//             when no leg is selected), task areas, land / hover rings, markers, trigger
//             areas, instances, the route (start -> each leg's target, in order).
//   pilot     the active leg only: its target, task areas, land / hover rings, markers,
//             and the route through the legs the pilot can see (hidden legs left out).
//             Never trigger areas or instances (often surprises).
//   A task that is done is marked done (drawn green).
//
// Functions:
//   build_cues_cai()  - the shapes for one moment.
//   circle_points_cai() - a circle as a closed ring of points.
//   cue_color_cai()   - the colour of a shape (RGBA 0..1), shared by every drawer.
// =====================================================================================

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "core/engine/geo.hpp"
#include "core/engine/runner.hpp"

namespace mx::map
{

using mx::engine::geo_point;

// The points of a drawn circle (enough to look round at any zoom of a mission area).
inline constexpr int k_circle_points = 48;

enum class cue_kind
{
  route,          // a line from the start through the legs' targets
  start,          // the start position (a point)
  target,         // a leg's target (a point with the leg's title)
  task_area,      // a location task's circle or polygon
  hover_ring,     // land_hover: the hover radius
  land_ring,      // land_hover: the landing radius
  marker,         // a marker (a point) or a marker ring
  trigger_area,   // a trigger's circle or polygon (Designer only)
  instance,       // a scenery instance (a point, Designer only)
};

enum class cue_mode { designer, pilot };

// cue_shape
// Role: one thing to draw. "points" is a line (closed = a ring) or one point.
struct cue_shape
{
  cue_kind               kind{ cue_kind::route };
  std::vector<geo_point> points;
  bool                   closed{ false };
  bool                   dim{ false };    // not the selected leg (Designer)
  bool                   done{ false };   // a task that is done
  std::string            label;           // drawn at points[0] for a point, else at the shape's center
};

struct cue_options
{
  cue_mode    mode{ cue_mode::designer };
  std::string selected_leg;   // Designer: the leg to draw bright ("" = all bright)
};

// The shapes for the runner's mission now.
std::vector<cue_shape> build_cues_cai(const mx::engine::mission_runner_cai& runner, const cue_options& options);

// A circle as k_circle_points points (closed ring).
std::vector<geo_point> circle_points_cai(const geo_point& center, double radius_m);

// The colour of a shape: RGBA 0..1, bright so it pops on X-Plane's map (FIXES M2).
// "dark_map": the IFR maps (black becomes white). Dimmed shapes are paler; done is green.
std::array<float, 4> cue_color_cai(const cue_shape& shape, bool dark_map = false);

// The thin edge drawn under every line and point: dark on the light VFR map, light on
// the dark IFR maps.
std::array<float, 4> cue_edge_color_cai(const cue_shape& shape, bool dark_map = false);

// Line widths (pixels / map UI units): the colour, and the edge under it.
inline constexpr float k_cue_line_width = 3.0f;
inline constexpr float k_cue_edge_width = 5.0f;

// Only leg targets and task areas get a label (the rest would crowd the map, FIXES M2).
bool cue_has_label_cai(const cue_shape& shape);

// The center of a shape, where its label goes (the point for a point shape).
geo_point cue_label_at_cai(const cue_shape& shape);

} // namespace mx::map
