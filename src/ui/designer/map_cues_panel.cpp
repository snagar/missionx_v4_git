// =====================================================================================
// ui/designer/map_cues_panel.cpp
// Developer: Snagar.Dev
//
// Role:
//   Draws the test app's "Map cues" window (see map_cues_panel.hpp).
// =====================================================================================

#include "ui/designer/map_cues_panel.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include <imgui.h>

#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"

namespace mx::ui
{

void map_cues_panel_cai::ui_draw_cai()
{
  // step 1: the context and its setting
  const bool designer = m_source.designer_context_cai();
  bool&      on       = designer ? m_settings.map_cues_designer : m_settings.map_cues_flight;
  ImGui::TextColored(theme::k_text_dim, "%s", designer ? "Designer:" : "Flight (Pro, opt-in):");
  ImGui::SameLine();
  ImGui::Checkbox("map cues on", &on);
  ImGui::SameLine();
  ImGui::TextColored(theme::k_text_dim, "%zu shapes", m_source.shapes_cai().size());

  // step 2: the view: fit every point (and the plane), north up, equal scale
  const auto& shapes = m_source.shapes_cai();
  const auto  plane  = m_sim.plane_cai();
  double      lat0 = plane.lat, lat1 = plane.lat, lon0 = plane.lon, lon1 = plane.lon;
  for (const auto& s : shapes)
    for (const auto& p : s.points)
    {
      lat0 = std::min(lat0, p.lat);
      lat1 = std::max(lat1, p.lat);
      lon0 = std::min(lon0, p.lon);
      lon1 = std::max(lon1, p.lon);
    }
  const double mid_lat = (lat0 + lat1) / 2.0;
  const double lon_k   = std::cos(mid_lat * 3.14159265358979 / 180.0);   // east-west shrink
  const double span    = std::max({ (lat1 - lat0), (lon1 - lon0) * lon_k, 0.001 }) * 1.1;

  const ImVec2 origin = ImGui::GetCursorScreenPos();
  ImVec2       size   = ImGui::GetContentRegionAvail();
  size.x              = std::max(size.x, 50.0f);
  size.y              = std::max(size.y, 50.0f);
  const float  px     = std::min(size.x, size.y);
  const ImVec2 center(origin.x + size.x / 2.0f, origin.y + size.y / 2.0f);
  auto lmbda_xy = [&](double lat, double lon) {
    return ImVec2(center.x + static_cast<float>((lon - (lon0 + lon1) / 2.0) * lon_k / span * px),
                  center.y - static_cast<float>((lat - mid_lat) / span * px));
  };

  ImDrawList* draw = ImGui::GetWindowDrawList();
  draw->AddRectFilled(origin, ImVec2(origin.x + size.x, origin.y + size.y), IM_COL32(28, 32, 40, 255));
  draw->PushClipRect(origin, ImVec2(origin.x + size.x, origin.y + size.y), true);

  // step 3: the shapes, then their labels
  for (const auto& s : shapes)
  {
    // the canvas is dark: drawn like X-Plane's IFR maps
    const auto  c     = mx::map::cue_color_cai(s, true);
    const auto  e     = mx::map::cue_edge_color_cai(s, true);
    const ImU32 color = ImGui::ColorConvertFloat4ToU32(ImVec4(c[0], c[1], c[2], c[3]));
    const ImU32 edge  = ImGui::ColorConvertFloat4ToU32(ImVec4(e[0], e[1], e[2], e[3]));
    if (s.points.size() == 1)
    {
      const ImVec2 p = lmbda_xy(s.points[0].lat, s.points[0].lon);
      draw->AddRectFilled(ImVec2(p.x - 6, p.y - 6), ImVec2(p.x + 6, p.y + 6), edge);
      draw->AddRectFilled(ImVec2(p.x - 4.5f, p.y - 4.5f), ImVec2(p.x + 4.5f, p.y + 4.5f), color);
      continue;
    }
    std::vector<ImVec2> pts;
    for (const auto& g : s.points)
      pts.push_back(lmbda_xy(g.lat, g.lon));
    const ImDrawFlags flags = s.closed ? ImDrawFlags_Closed : ImDrawFlags_None;
    const float line_px = m_source.line_px_cai();
    draw->AddPolyline(pts.data(), static_cast<int>(pts.size()), edge, flags, line_px + 2.0f * mx::map::k_cue_edge_extra);
    draw->AddPolyline(pts.data(), static_cast<int>(pts.size()), color, flags, line_px);
  }
  for (const auto& s : shapes)
  {
    if (!mx::map::cue_has_label_cai(s))
      continue;
    const auto at = mx::map::cue_label_at_cai(s);
    const auto p  = lmbda_xy(at.lat, at.lon);
    draw->AddText(ImVec2(p.x + 6, p.y - 6), IM_COL32(240, 240, 240, 255), s.label.c_str());
  }

  // step 4: the plane
  const ImVec2 pp = lmbda_xy(plane.lat, plane.lon);
  draw->AddCircleFilled(pp, 5.0f, IM_COL32(255, 255, 255, 255));
  draw->AddText(ImVec2(pp.x + 7, pp.y + 2), IM_COL32(255, 255, 255, 200), "plane");
  if (shapes.empty())
    draw->AddText(ImVec2(origin.x + 8, origin.y + 8), IM_COL32(210, 210, 210, 255),
                  on ? "Nothing to draw (no positions yet)." : "Map cues are off.");
  draw->PopClipRect();
  ImGui::Dummy(size);
}

} // namespace mx::ui
