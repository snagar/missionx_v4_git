// =====================================================================================
// ui/common/world_map_view.cpp
// Developer: Snagar.Dev
//
// Role:
//   The shared world map drawing (see world_map_view.hpp).
// =====================================================================================

#include "ui/common/world_map_view.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include <IconsFontAwesome5.h>
#include <fmt/format.h>

#include "core/log/log.hpp"
#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"

namespace mx::ui
{

namespace
{

constexpr double k_d2r = 3.14159265358979323846 / 180.0;

// Map colours (a calm chart look; land is not filled in M1a-1).
const ImU32 k_col_ocean     = IM_COL32(205, 222, 238, 255);
const ImU32 k_col_coast     = IM_COL32(60, 85, 110, 255);
const ImU32 k_col_border    = IM_COL32(150, 110, 150, 255);
const ImU32 k_col_lake      = IM_COL32(80, 130, 175, 255);
const ImU32 k_col_grid      = IM_COL32(170, 190, 210, 255);
const ImU32 k_col_text      = IM_COL32(30, 40, 60, 255);
const ImU32 k_col_text_bg   = IM_COL32(255, 255, 255, 190);

ImU32 layer_color_cai(mx::map::world_layer_kind kind)
{
  switch (kind)
  {
    case mx::map::world_layer_kind::coastline: return k_col_coast;
    case mx::map::world_layer_kind::border:    return k_col_border;
    case mx::map::world_layer_kind::lake:      return k_col_lake;
  }
  return k_col_coast;
}

double wrap_lon_cai(double lon)
{
  while (lon > 180.0)
    lon -= 360.0;
  while (lon < -180.0)
    lon += 360.0;
  return lon;
}

std::string lat_lon_text_cai(double lat, double lon)
{
  return fmt::format("{:.4f}{} {:.4f}{}", std::abs(lat), lat >= 0 ? "N" : "S", std::abs(lon), lon >= 0 ? "E" : "W");
}

} // namespace

int world_map_view_cai::level_for_ppd_cai(float ppd, const mx::map::world_data& data)
{
  int want = ppd < k_map_level_50m_ppd ? 0 : (ppd < k_map_level_10m_ppd ? 1 : 2);
  // the most detailed level present that is not above "want"; else the least detailed present
  for (int l = want; l >= 0; --l)
  {
    if (data.levels[static_cast<std::size_t>(l)].present)
      return l;
  }
  for (int l = 0; l < mx::map::k_world_levels; ++l)
  {
    if (data.levels[static_cast<std::size_t>(l)].present)
      return l;
  }
  return 0;
}

double world_map_view_cai::kx_cai() const
{
  if (m_state.ppd < k_map_local_scale_ppd)
    return static_cast<double>(m_state.ppd);   // world / continent: a steady rectangle
  const double lat = std::min(std::abs(m_state.center_lat), k_map_local_scale_max_lat);
  return static_cast<double>(m_state.ppd) * std::cos(lat * k_d2r);
}

void world_map_view_cai::set_state_cai(const map_view_state& state)
{
  m_state     = state;
  m_state.ppd = std::clamp(m_state.ppd, k_map_min_ppd, k_map_max_ppd);
  // the poles stop the view: the half-height must stay inside -90..90 (all of it when the
  // whole height is shown)
  const double half_h = m_size.y > 0.0f ? static_cast<double>(m_size.y) * 0.5 / static_cast<double>(m_state.ppd) : 0.0;
  const double limit  = std::max(0.0, k_map_max_lat - half_h);
  m_state.center_lat  = std::clamp(m_state.center_lat, -limit, limit);
  m_state.center_lon  = wrap_lon_cai(m_state.center_lon);
}

void world_map_view_cai::center_on_cai(double lat, double lon, std::optional<float> ppd)
{
  map_view_state s = m_state;
  s.center_lat     = lat;
  s.center_lon     = lon;
  if (ppd)
    s.ppd = *ppd;
  set_state_cai(s);
}

ImVec2 world_map_view_cai::to_screen_cai(double lat, double lon) const
{
  const double kx = kx_cai();
  double       dl = lon - m_state.center_lon;
  if (dl > 180.0)
    dl -= 360.0;
  else if (dl < -180.0)
    dl += 360.0;
  return ImVec2(m_origin.x + m_size.x * 0.5f + static_cast<float>(dl * kx),
                m_origin.y + m_size.y * 0.5f - static_cast<float>((lat - m_state.center_lat) * static_cast<double>(m_state.ppd)));
}

std::pair<double, double> world_map_view_cai::to_lat_lon_cai(ImVec2 p) const
{
  const double kx  = kx_cai();
  const double lon = m_state.center_lon + static_cast<double>(p.x - (m_origin.x + m_size.x * 0.5f)) / kx;
  const double lat = m_state.center_lat - static_cast<double>(p.y - (m_origin.y + m_size.y * 0.5f)) / static_cast<double>(m_state.ppd);
  return { lat, wrap_lon_cai(lon) };
}

void world_map_view_cai::zoom_at_cai(ImVec2 screen, float factor)
{
  // keep the point under the mouse where it is
  const auto [lat, lon] = to_lat_lon_cai(screen);
  map_view_state s      = m_state;
  s.ppd                 = std::clamp(m_state.ppd * factor, k_map_min_ppd, k_map_max_ppd);
  set_state_cai(s);
  const ImVec2 now = to_screen_cai(lat, lon);
  const double kx  = kx_cai();
  s                = m_state;
  s.center_lon += static_cast<double>(now.x - screen.x) / kx;
  s.center_lat -= static_cast<double>(now.y - screen.y) / static_cast<double>(m_state.ppd);
  set_state_cai(s);
}

void world_map_view_cai::ui_draw_cai(const char* id, ImVec2 size)
{
  ImGui::PushID(id);

  // tool row: zoom buttons, whole world, the level and the mouse position
  if (ui_button_cai(ICON_FA_SEARCH_PLUS "##zin"))
    zoom_at_cai(ImVec2(m_origin.x + m_size.x * 0.5f, m_origin.y + m_size.y * 0.5f), k_map_button_zoom);
  ImGui::SameLine();
  if (ui_button_cai(ICON_FA_SEARCH_MINUS "##zout"))
    zoom_at_cai(ImVec2(m_origin.x + m_size.x * 0.5f, m_origin.y + m_size.y * 0.5f), 1.0f / k_map_button_zoom);
  ImGui::SameLine();
  if (ui_button_cai(ICON_FA_GLOBE " World"))
    set_state_cai(map_view_state{});
  ImGui::SameLine();
  static constexpr const char* k_level_names[] = { "1:110m", "1:50m", "1:10m" };
  ImGui::TextColored(theme::k_text_dim, "%s%s", k_level_names[m_level], m_limited ? "  (detail limited)" : "");

  // the map area
  ImVec2 avail = ImGui::GetContentRegionAvail();
  if (size.x <= 0.0f)
    size.x = avail.x;
  if (size.y <= 0.0f)
    size.y = avail.y;
  size.x   = std::max(size.x, 64.0f);
  size.y   = std::max(size.y, 64.0f);
  m_origin = ImGui::GetCursorScreenPos();
  m_size   = size;
  ImGui::InvisibleButton("##map", size, ImGuiButtonFlags_MouseButtonLeft);
  const bool hovered = ImGui::IsItemHovered();
  const bool active  = ImGui::IsItemActive();

  ImGuiIO& io = ImGui::GetIO();
  if (active && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f))
  {
    const double   kx = kx_cai();
    map_view_state s  = m_state;
    s.center_lon -= static_cast<double>(io.MouseDelta.x) / kx;
    s.center_lat += static_cast<double>(io.MouseDelta.y) / static_cast<double>(m_state.ppd);
    set_state_cai(s);
  }
  if (hovered && io.MouseWheel != 0.0f)
    zoom_at_cai(io.MousePos, io.MouseWheel > 0.0f ? k_map_wheel_zoom : 1.0f / k_map_wheel_zoom);
  if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
    zoom_at_cai(io.MousePos, k_map_button_zoom);
  m_mouse.reset();
  if (hovered)
    m_mouse = to_lat_lon_cai(io.MousePos);

  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->PushClipRect(m_origin, ImVec2(m_origin.x + size.x, m_origin.y + size.y), true);
  dl->AddRectFilled(m_origin, ImVec2(m_origin.x + size.x, m_origin.y + size.y), k_col_ocean);

  const auto data = m_loader.data_cai();
  if (data)
    draw_lines_cai(dl, *data);
  else
  {
    m_points_drawn = 0;
    const std::string msg = m_loader.busy_cai() ? std::string("Loading the world map...") : m_loader.error_cai();
    dl->AddText(ImVec2(m_origin.x + 12.0f, m_origin.y + 12.0f), k_col_text, msg.c_str());
  }
  draw_overlay_cai(dl);

  // the position under the mouse
  if (m_mouse)
  {
    const std::string text = lat_lon_text_cai(m_mouse->first, m_mouse->second);
    const ImVec2      ts   = ImGui::CalcTextSize(text.c_str());
    const ImVec2      at(m_origin.x + 6.0f, m_origin.y + size.y - ts.y - 6.0f);
    dl->AddRectFilled(ImVec2(at.x - 3.0f, at.y - 2.0f), ImVec2(at.x + ts.x + 3.0f, at.y + ts.y + 2.0f), k_col_text_bg, 3.0f);
    dl->AddText(at, k_col_text, text.c_str());
  }
  dl->PopClipRect();
  ImGui::PopID();
}

void world_map_view_cai::draw_lines_cai(ImDrawList* dl, const mx::map::world_data& data)
{
  m_level   = level_for_ppd_cai(m_state.ppd, data);
  m_limited = false;
  int budget = k_map_max_points;

  // the view in degrees (longitude possibly beyond +-180: drawn with a 360 shift)
  const double kx      = kx_cai();
  const double half_w  = static_cast<double>(m_size.x) * 0.5 / kx;
  const double half_h  = static_cast<double>(m_size.y) * 0.5 / static_cast<double>(m_state.ppd);
  const double v_min_lat = m_state.center_lat - half_h, v_max_lat = m_state.center_lat + half_h;
  const double v_min_lon = m_state.center_lon - half_w, v_max_lon = m_state.center_lon + half_w;
  const float  cx = m_origin.x + m_size.x * 0.5f, cy = m_origin.y + m_size.y * 0.5f;

  // grid every 30 / 10 / 5 / 1 degrees
  {
    const double step = m_state.ppd < 4.0f ? 30.0 : (m_state.ppd < 15.0f ? 10.0 : (m_state.ppd < 60.0f ? 5.0 : 1.0));
    if (m_state.ppd < 2000.0f)
    {
      for (double lat = std::ceil(v_min_lat / step) * step; lat <= v_max_lat; lat += step)
      {
        const float y = cy - static_cast<float>((lat - m_state.center_lat) * static_cast<double>(m_state.ppd));
        dl->AddLine(ImVec2(m_origin.x, y), ImVec2(m_origin.x + m_size.x, y), k_col_grid);
      }
      for (double lon = std::ceil(v_min_lon / step) * step; lon <= v_max_lon; lon += step)
      {
        const float x = cx + static_cast<float>((lon - m_state.center_lon) * kx);
        dl->AddLine(ImVec2(x, m_origin.y), ImVec2(x, m_origin.y + m_size.y), k_col_grid);
      }
    }
  }

  const auto& level = data.levels[static_cast<std::size_t>(m_level)];
  std::vector<ImVec2> pts;
  for (const double shift : { -360.0, 0.0, 360.0 })
  {
    // does the view reach this copy of the world?
    if (v_max_lon < -180.0 + shift || v_min_lon > 180.0 + shift)
      continue;
    for (const auto& layer : level.layers)
    {
      const ImU32 col = layer_color_cai(layer.kind);
      for (const auto& line : layer.lines)
      {
        if (line.max_lat < v_min_lat || line.min_lat > v_max_lat || line.max_lon + shift < v_min_lon || line.min_lon + shift > v_max_lon)
          continue;
        pts.clear();
        const float* p = layer.points.data() + static_cast<std::size_t>(line.first) * 2u;
        ImVec2       last(-1e9f, -1e9f);
        for (std::uint32_t i = 0; i < line.count; ++i)
        {
          const ImVec2 s(cx + static_cast<float>((static_cast<double>(p[2 * i]) + shift - m_state.center_lon) * kx),
                         cy - static_cast<float>((static_cast<double>(p[2 * i + 1]) - m_state.center_lat) * static_cast<double>(m_state.ppd)));
          const bool is_last = i + 1 == line.count;
          if (!is_last && std::abs(s.x - last.x) < k_map_min_step_px && std::abs(s.y - last.y) < k_map_min_step_px)
            continue;
          pts.push_back(s);
          last = s;
        }
        if (pts.size() < 2)
          continue;
        if (static_cast<int>(pts.size()) > budget)
        {
          m_limited = true;
          break;
        }
        budget -= static_cast<int>(pts.size());
        dl->AddPolyline(pts.data(), static_cast<int>(pts.size()), col, ImDrawFlags_None, 1.0f);
      }
      if (m_limited)
        break;
    }
    if (m_limited)
      break;
  }
  m_points_drawn = k_map_max_points - budget;
  if (m_limited)
    LOG_TRACE(ui, "map: point budget reached ({} points, level {})", m_points_drawn, m_level);
}

void world_map_view_cai::draw_overlay_cai(ImDrawList* dl)
{
  const auto star = [&](ImVec2 c, float r, ImU32 col) {
    ImVec2 pts[10];
    for (int i = 0; i < 10; ++i)
    {
      const float a   = -1.5707963f + static_cast<float>(i) * 0.6283185f;   // 36 degrees a step, first point up
      const float rad = (i % 2 == 0) ? r : r * 0.45f;
      pts[i]          = ImVec2(c.x + std::cos(a) * rad, c.y + std::sin(a) * rad);
    }
    dl->AddConcavePolyFilled(pts, 10, col);
    dl->AddPolyline(pts, 10, IM_COL32(40, 40, 40, 220), ImDrawFlags_Closed, 1.0f);
  };
  std::vector<ImVec2> pts;
  for (const auto& item : m_overlay)
  {
    if (item.points.empty())
      continue;
    switch (item.kind)
    {
      case map_overlay_kind::line:
      case map_overlay_kind::ring:
      {
        pts.clear();
        for (const auto& [lat, lon] : item.points)
          pts.push_back(to_screen_cai(lat, lon));
        if (pts.size() >= 2)
          dl->AddPolyline(pts.data(), static_cast<int>(pts.size()), item.color,
                          item.kind == map_overlay_kind::ring ? ImDrawFlags_Closed : ImDrawFlags_None, 2.0f);
        break;
      }
      case map_overlay_kind::star_big:
      case map_overlay_kind::star_small:
      {
        const ImVec2 c = to_screen_cai(item.points[0].first, item.points[0].second);
        const float  r = item.kind == map_overlay_kind::star_big ? 11.0f : 6.0f;
        star(c, r, item.color);
        if (!item.label.empty())
        {
          const ImVec2 at(c.x + r + 4.0f, c.y - ImGui::GetFontSize() * 0.5f);
          const ImVec2 ts = ImGui::CalcTextSize(item.label.c_str());
          dl->AddRectFilled(ImVec2(at.x - 2.0f, at.y - 1.0f), ImVec2(at.x + ts.x + 2.0f, at.y + ts.y + 1.0f), k_col_text_bg, 3.0f);
          dl->AddText(at, k_col_text, item.label.c_str());
        }
        break;
      }
      case map_overlay_kind::plane:
      {
        // a simple arrow-plane pointing along its heading
        const ImVec2 c   = to_screen_cai(item.points[0].first, item.points[0].second);
        const float  a   = (item.heading_deg - 90.0f) * 0.0174533f;
        const ImVec2 dir(std::cos(a), std::sin(a));
        const ImVec2 side(-dir.y, dir.x);
        const ImVec2 nose(c.x + dir.x * 10.0f, c.y + dir.y * 10.0f);
        const ImVec2 l(c.x - dir.x * 7.0f + side.x * 7.0f, c.y - dir.y * 7.0f + side.y * 7.0f);
        const ImVec2 r(c.x - dir.x * 7.0f - side.x * 7.0f, c.y - dir.y * 7.0f - side.y * 7.0f);
        const ImVec2 tail(c.x - dir.x * 3.0f, c.y - dir.y * 3.0f);
        const ImVec2 poly[4] = { nose, l, tail, r };
        dl->AddConcavePolyFilled(poly, 4, item.color);
        dl->AddPolyline(poly, 4, IM_COL32(40, 40, 40, 220), ImDrawFlags_Closed, 1.0f);
        break;
      }
      case map_overlay_kind::dot:
      {
        const ImVec2 c = to_screen_cai(item.points[0].first, item.points[0].second);
        dl->AddCircleFilled(c, 3.0f, item.color);
        break;
      }
    }
  }
}

} // namespace mx::ui
