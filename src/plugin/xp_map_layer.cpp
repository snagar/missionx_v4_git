// =====================================================================================
// plugin/xp_map_layer.cpp
// Developer: Snagar.Dev
//
// Role:
//   Draws the 2D map cues on X-Plane's map (see xp_map_layer.hpp).
// =====================================================================================

#include "plugin/xp_map_layer.hpp"

#include <cstring>
#include <cmath>
#include <vector>

#include <XPLMGraphics.h>
#include <XPLMMap.h>

#include "SystemGL.h"   // from ImgWindow: <GL/gl.h> or <OpenGL/gl.h>
#include "core/log/log.hpp"

namespace mx::plugin
{
namespace
{

// Line widths and the point size (in the map's UI units, so the same at any zoom).
constexpr float k_point_half_ui = 5.0f;   // half a point's square, in map UI units

// The hook cannot be removed, so it gets no object pointer: it uses the live layer object
// (nullptr after destroy_cai, for example while the plugin is disabled).
xp_map_layer_cai* g_live_layer   = nullptr;
bool              g_hook_present = false;

} // namespace

void xp_map_layer_cai::create_cai()
{
  if (!g_hook_present)
  {
    XPLMRegisterMapCreationHook(map_created_cai, nullptr);   // once per X-Plane session
    g_hook_present = true;
  }
  g_live_layer = this;
  m_hooked     = true;
  if (XPLMMapExists(XPLM_MAP_USER_INTERFACE) != 0)
    make_layer_cai();
}

void xp_map_layer_cai::destroy_cai()
{
  m_hooked = false;
  if (g_live_layer == this)
    g_live_layer = nullptr;
  if (m_layer != nullptr)
    XPLMDestroyMapLayer(m_layer);
  m_layer = nullptr;
}

void xp_map_layer_cai::make_layer_cai()
{
  if (m_layer != nullptr)
    return;
  XPLMCreateMapLayer_t p{};
  p.structSize            = sizeof(p);
  p.mapToCreateLayerIn    = XPLM_MAP_USER_INTERFACE;
  p.layerType             = xplm_MapLayer_Markings;
  p.willBeDeletedCallback = will_be_deleted_cai;
  p.prepCacheCallback     = nullptr;
  p.drawCallback          = draw_cai;
  p.iconCallback          = nullptr;
  p.labelCallback         = labels_cai;
  p.showUiToggle          = 1;
  p.layerName             = k_map_layer_name;
  p.refcon                = this;
  m_layer                 = XPLMCreateMapLayer(&p);
  if (m_layer == nullptr)
    LOG_WARN("map cues: X-Plane did not create the map layer");
}

void xp_map_layer_cai::map_created_cai(const char* map_id, void* /*refcon*/)
{
  auto* self = g_live_layer;
  if (self == nullptr || !self->m_hooked || map_id == nullptr || std::strcmp(map_id, XPLM_MAP_USER_INTERFACE) != 0)
    return;
  self->make_layer_cai();
}

void xp_map_layer_cai::will_be_deleted_cai(void* layer, void* refcon)
{
  auto* self = static_cast<xp_map_layer_cai*>(refcon);
  if (self != nullptr && self->m_layer == layer)
    self->m_layer = nullptr;   // the map closed; the hook adds a new layer when it opens
}

void xp_map_layer_cai::draw_cai(void* /*layer*/, const float* /*bounds*/, float /*zoom*/, float ui_units, int style, void* projection, void* refcon)
{
  const auto* self = static_cast<xp_map_layer_cai*>(refcon);
  if (self == nullptr || self->m_source.shapes_cai().empty())
    return;

  // step 1: plain lines with alpha, no textures; the IFR maps are dark (FIXES M2)
  XPLMSetGraphicsState(0, 0, 0, 0, 1, 0, 0);
  const bool dark_map = style != xplm_MapStyle_VFR_Sectional;
  const float line_px  = self->m_source.line_px_cai();   // a setting, default 2 (FIXES M3)

  // step 2: each shape: the edge first, then the colour on top
  for (const auto& s : self->m_source.shapes_cai())
  {
    const auto edge  = mx::map::cue_edge_color_cai(s, dark_map);
    const auto color = mx::map::cue_color_cai(s, dark_map);
    if (s.points.size() == 1)
    {
      float x = 0.0f;
      float y = 0.0f;
      XPLMMapProject(projection, s.points[0].lat, s.points[0].lon, &x, &y);
      for (int pass = 0; pass < 2; ++pass)
      {
        const auto& c    = pass == 0 ? edge : color;
        const float half = (pass == 0 ? k_point_half_ui + 1.5f : k_point_half_ui) * ui_units;
        glColor4f(c[0], c[1], c[2], c[3]);
        glBegin(GL_QUADS);
        glVertex2f(x - half, y - half);
        glVertex2f(x + half, y - half);
        glVertex2f(x + half, y + half);
        glVertex2f(x - half, y + half);
        glEnd();
      }
      continue;
    }
    std::vector<float> xy;
    xy.reserve(s.points.size() * 2);
    for (const auto& p : s.points)
    {
      float x = 0.0f;
      float y = 0.0f;
      XPLMMapProject(projection, p.lat, p.lon, &x, &y);
      xy.push_back(x);
      xy.push_back(y);
    }
    for (int pass = 0; pass < 2; ++pass)
    {
      const auto& c = pass == 0 ? edge : color;
      glColor4f(c[0], c[1], c[2], c[3]);
      glLineWidth(pass == 0 ? line_px + 2.0f * mx::map::k_cue_edge_extra : line_px);
      glBegin(s.closed ? GL_LINE_LOOP : GL_LINE_STRIP);
      for (std::size_t k = 0; k + 1 < xy.size(); k += 2)
        glVertex2f(xy[k], xy[k + 1]);
      glEnd();
    }
  }
  glLineWidth(1.0f);
}

void xp_map_layer_cai::labels_cai(void* layer, const float* /*bounds*/, float /*zoom*/, float ui_units, int /*style*/, void* projection, void* refcon)
{
  const auto* self = static_cast<xp_map_layer_cai*>(refcon);
  if (self == nullptr)
    return;
  // build 91: one label per place: the targets' names first; a task's label at a place that
  // already has one is left out (it was the task's id over the target's name), another label
  // there moves down a line. X-Plane draws the text itself (its colour cannot be chosen).
  struct placed_label
  {
    float x{ 0.0f };
    float y{ 0.0f };
  };
  std::vector<placed_label> placed;
  const float               near_units = k_label_near_px * std::max(ui_units, 0.0001f);
  const float               line_units = k_label_line_px * std::max(ui_units, 0.0001f);
  for (const int pass : { 0, 1 })   // 0: the targets; 1: the tasks' areas and rings
    for (const auto& shape : self->m_source.shapes_cai())
    {
      if (!mx::map::cue_has_label_cai(shape))
        continue;   // targets and tasks only; dimmed legs stay quiet (FIXES M2)
      const bool is_target = shape.kind == mx::map::cue_kind::target;
      if ((pass == 0) != is_target)
        continue;
      const auto at = mx::map::cue_label_at_cai(shape);
      float      x  = 0.0f;
      float      y  = 0.0f;
      XPLMMapProject(projection, at.lat, at.lon, &x, &y);
      int  crowd = 0;
      for (const auto& other : placed)
        if (std::fabs(other.x - x) < near_units && std::fabs(other.y - y) < near_units)
          ++crowd;
      if (crowd > 0 && !is_target)
        continue;   // a task at a place that has its target's name already
      placed.push_back({ x, y });
      XPLMDrawMapLabel(layer, shape.label.c_str(), x, y - line_units * static_cast<float>(crowd), xplm_MapOrientation_UI, 0.0f);
    }
}

} // namespace mx::plugin
