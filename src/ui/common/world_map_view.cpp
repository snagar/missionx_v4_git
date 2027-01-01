// =====================================================================================
// ui/common/world_map_view.cpp
// Developer: Snagar.Dev
//
// Role:
//   The shared world map drawing (see world_map_view.hpp).
// =====================================================================================

#include "ui/common/world_map_view.hpp"

#include "ui/common/map_layer.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include <IconsFontAwesome5.h>
#include <fmt/format.h>

#include "core/log/log.hpp"
#include "ui/common/colors.hpp"
#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"

namespace mx::ui
{

namespace
{

constexpr double k_d2r = 3.14159265358979323846 / 180.0;

// Map colours (a calm chart look; land is not filled in M1a-1).
// build 41: named colors (ui/common/colors.hpp)
const ImU32 k_col_ocean      = color::u32_cai(color::mx_map_ocean);
const ImU32 k_col_coast      = color::u32_cai(color::mx_map_coast);
const ImU32 k_col_border     = color::u32_cai(color::mx_map_border);
const ImU32 k_col_lake       = color::u32_cai(color::mx_map_lake);
const ImU32 k_col_grid       = color::u32_cai(color::mx_map_grid);
const ImU32 k_col_text       = color::u32_cai(color::mx_map_text);
const ImU32 k_col_text_bg    = color::u32_cai(color::white, 0.75f);
const ImU32 k_col_plane      = color::u32_cai(color::mx_plane);        // build 37: bright orange-red, stands out on the blue map
const ImU32 k_col_plane_edge = color::u32_cai(color::mx_plane_edge);
const ImU32 k_col_copied     = color::u32_cai(color::mx_copied_yellow);   // "Copied"
const ImU32 k_col_copied_bg  = color::u32_cai(color::mx_halo_dark, 0.78f);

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

} // namespace

std::string world_map_view_cai::coord_text_cai(double lat, double lon)
{
  return fmt::format("{:.{}f}, {:.{}f}", lat, k_map_coord_decimals, lon, k_map_coord_decimals);
}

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
  // build 54: the point goes to the middle of the part of the map not covered by panels
  const float shift_px = (m_inset_left - m_inset_right) * 0.5f;
  if (shift_px != 0.0f)
  {
    s.center_lon = lon - static_cast<double>(shift_px) / kx_cai();
    set_state_cai(s);
  }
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

bool world_map_view_cai::claim_label_cai(const ImVec4& box)
{
  for (const auto& b : m_label_boxes)
    if (box.x < b.z && b.x < box.z && box.y < b.w && b.y < box.w)
      return false;
  m_label_boxes.push_back(box);
  return true;
}

world_map_view_cai::view_box world_map_view_cai::view_box_cai() const
{
  view_box     b;
  const double kx     = kx_cai();
  const double half_w = static_cast<double>(m_size.x) * 0.5 / kx;
  const double half_h = static_cast<double>(m_size.y) * 0.5 / static_cast<double>(m_state.ppd);
  b.min_lat           = std::max(-90.0, m_state.center_lat - half_h);
  b.max_lat           = std::min(90.0, m_state.center_lat + half_h);
  b.min_lon           = m_state.center_lon - half_w;
  b.max_lon           = m_state.center_lon + half_w;
  return b;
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

  // tool row: (the host's first tools), zoom buttons, whole world, the level and the mouse position
  // 114 fix1: one row; what does not fit goes behind "..." (the host's tools first, by priority)
  m_tools.clear_cai();
  if (add_leading_tools)   // build 53: for example the airport search, at the start
    add_leading_tools(m_tools);
  const ImVec2 middle(m_origin.x + m_size.x * 0.5f, m_origin.y + m_size.y * 0.5f);
  m_tools.add_cai({ "zoom_in", 0, "Zoom in", [] { return tool_row_cai::text_button_width_cai(ICON_FA_SEARCH_PLUS); },
                    [this, middle](bool in_menu) {
                      if (in_menu ? tool_row_cai::menu_item_cai(ICON_FA_SEARCH_PLUS, "Zoom in", false, true, true) : ui_button_cai(ICON_FA_SEARCH_PLUS "##zin"))
                        zoom_at_cai(middle, k_map_button_zoom);
                      if (!in_menu && ImGui::IsItemHovered())
                        ui_tooltip_cai("Zoom in");
                    },
                    true });
  m_tools.add_cai({ "zoom_out", 0, "Zoom out", [] { return tool_row_cai::text_button_width_cai(ICON_FA_SEARCH_MINUS); },
                    [this, middle](bool in_menu) {
                      if (in_menu ? tool_row_cai::menu_item_cai(ICON_FA_SEARCH_MINUS, "Zoom out", false, true, true) : ui_button_cai(ICON_FA_SEARCH_MINUS "##zout"))
                        zoom_at_cai(middle, 1.0f / k_map_button_zoom);
                      if (!in_menu && ImGui::IsItemHovered())
                        ui_tooltip_cai("Zoom out");
                    } });
  m_tools.add_cai({ "world", 2, "The whole world", [] { return tool_row_cai::text_button_width_cai(ICON_FA_GLOBE " World"); },
                    [this](bool in_menu) {
                      if (in_menu ? tool_row_cai::menu_item_cai(ICON_FA_GLOBE, "The whole world") : ui_button_cai(ICON_FA_GLOBE " World"))
                      {
                        if (on_user_moved)
                          on_user_moved();   // build 39: the whole world: stop following the plane
                        set_state_cai(map_view_state{});
                      }
                    } });
  if (add_extra_tools)
    add_extra_tools(m_tools);   // build 45: groups (the first extra tool starts one)
  m_tools.draw_cai();
  // build 71: the world data's detail moved to the status bar (ui_status_bar_cai)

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
  ImGuiIO& io = ImGui::GetIO();
  // build 58 fix1: the host's panels drawn over the map (plate blocks, the airport panel) are
  // child windows submitted after the map, so the map still sees the mouse under them. Their
  // areas from the last frame: no hover, wheel, click or pan there (a press that starts there
  // never pans the map).
  m_blocked = std::move(m_blocked_next);
  m_blocked_next.clear();
  auto lmbda_blocked = [&](ImVec2 p) {
    for (const auto& r : m_blocked)
      if (p.x >= r.x && p.x < r.z && p.y >= r.y && p.y < r.w)
        return true;
    return false;
  };
  const bool hovered = ImGui::IsItemHovered() && !lmbda_blocked(io.MousePos);
  const bool active  = ImGui::IsItemActive() && !lmbda_blocked(io.MouseClickedPos[0]);
  // 105 fix1: the wheel over the map is the map's (zoom). Without this a window around the map
  // that can scroll (the Flight plan page's Wide / Full map) took the wheel too: zooming out
  // scrolled the page (zooming in did not show it: the page was already at its top).
  if (hovered)
    ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
  // build 40: a click = pressed and released without moving, shorter than a long press
  // build 79: "without moving" = inside the dead zone (larger in VR: the laser shakes)
  const float dead_zone = map_press_dead_zone_px_cai();
  if (ImGui::IsItemActivated())
  {
    m_press_at = ImGui::GetTime();
    // 97 fix4: the pan's story in the trace log (why a press did or did not pan)
    LOG_TRACE(ui, "map: press at {:.0f},{:.0f}{}", io.MouseClickedPos[0].x, io.MouseClickedPos[0].y,
              lmbda_blocked(io.MouseClickedPos[0]) ? " on a card's area (no pan)" : "");
  }
  const bool clicked = ImGui::IsItemDeactivated() && hovered && !lmbda_blocked(io.MouseClickedPos[0]) &&
                       io.MouseDragMaxDistanceSqr[0] <= dead_zone * dead_zone &&
                       ImGui::GetTime() - m_press_at < static_cast<double>(k_map_long_press_s) * 0.8;
  // build 82: the pan follows the mouse past the window's edge too (ui_mouse_anywhere_cai), until
  // the button is released; the move is measured from our own last position, not io.MouseDelta
  // (0 while ImgWindow has the mouse as "outside").
  const std::optional<ImVec2> pan_mouse = active ? ui_mouse_anywhere_cai() : std::nullopt;
  // 97 fix4: the trace: the pan starts (past the dead zone), the mouse is lost outside, the press ends
  const bool dragging = active && ImGui::IsMouseDragging(ImGuiMouseButton_Left, dead_zone);
  if (dragging && !m_pan_logged)
    LOG_TRACE(ui, "map: pan starts (past the {:.0f} px dead zone)", dead_zone);
  if (active && !pan_mouse && m_pan_last)
    LOG_TRACE(ui, "map: pan: the mouse is outside the window and its place is not known (a popped-out window): the pan waits");
  if (ImGui::IsItemDeactivated())
    LOG_TRACE(ui, "map: press ends ({}; moved {:.0f} px)", m_pan_logged ? "after a pan" : "no pan", std::sqrt(io.MouseDragMaxDistanceSqr[0]));
  m_pan_logged = dragging || (m_pan_logged && ImGui::IsItemActive());
  if (active && ImGui::IsMouseDragging(ImGuiMouseButton_Left, dead_zone) && pan_mouse && m_pan_last)
  {
    const float move_x = pan_mouse->x - m_pan_last->x;
    const float move_y = pan_mouse->y - m_pan_last->y;
    if (move_x != 0.0f || move_y != 0.0f)
    {
      ++m_hand_moves;   // 102 fix11
      if (on_user_moved)
        on_user_moved();   // build 39: a pan by hand stops following the plane
      const double   kx    = kx_cai();
      map_view_state moved = m_state;
      moved.center_lon -= static_cast<double>(move_x) / kx;
      moved.center_lat += static_cast<double>(move_y) / static_cast<double>(m_state.ppd);
      set_state_cai(moved);
    }
  }
  // 97 fix4: the last known place stays while the mouse is not known (the pan goes on from there)
  if (pan_mouse || !active)
    m_pan_last = pan_mouse;
  if (hovered && io.MouseWheel != 0.0f)
  {
    ++m_hand_moves;   // 102 fix11
    zoom_at_cai(io.MousePos, io.MouseWheel > 0.0f ? k_map_wheel_zoom : 1.0f / k_map_wheel_zoom);
  }
  if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
  {
    ++m_hand_moves;
    zoom_at_cai(io.MousePos, k_map_button_zoom);
  }
  m_mouse.reset();
  if (hovered)
    m_mouse = to_lat_lon_cai(io.MousePos);
  if (hovered)
    m_last_mouse = to_lat_lon_cai(io.MousePos);
  else if (active && pan_mouse)   // build 72 fix1: while panning too, even past the map's edge (build 82: and the window's)
    m_last_mouse = to_lat_lon_cai(*pan_mouse);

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
  // build 44 fix2: the mission's labels are placed first; layers only add labels that fit
  m_label_boxes.clear();
  if (show_overlay && show_labels)
    for (const auto& item : m_overlay)
      if ((item.kind == map_overlay_kind::star_big || item.kind == map_overlay_kind::star_small) && !item.label.empty() && !item.points.empty())
      {
        const ImVec2 c  = to_screen_cai(item.points[0].first, item.points[0].second);
        const float  r  = item.kind == map_overlay_kind::star_big ? 11.0f : 6.0f;
        const ImVec2 at(c.x + r + 4.0f, c.y - ImGui::GetFontSize() * 0.5f);
        const ImVec2 ts = ImGui::CalcTextSize(item.label.c_str());
        m_label_boxes.emplace_back(at.x - 2.0f, at.y - 1.0f, at.x + ts.x + 2.0f, at.y + ts.y + 1.0f);
      }
  if (layers != nullptr)   // build 55: every layer in its order, with its opacity
    layers->draw_cai(*this, dl, hovered);
  else
  {
    if (draw_layers)
      draw_layers(dl, hovered);
    if (show_overlay)
      draw_overlay_cai(dl);
    draw_plane_cai(dl);
  }
  long_press_cai(dl, hovered, active);
  if (clicked && on_click)
  {
    const auto [lat, lon] = to_lat_lon_cai(io.MousePos);
    on_click(lat, lon);
  }

  // build 71: the position under the mouse is in the status bar (ui_status_bar_cai)
  dl->PopClipRect();
  ImGui::PopID();
}

float world_map_view_cai::status_bar_height_cai() const
{
  return show_status_bar ? ImGui::GetFrameHeight() : 0.0f;
}

double world_map_view_cai::zoom_level_cai() const
{
  return std::log2(std::max(1e-6, static_cast<double>(m_state.ppd) * 360.0 / k_map_zoom_tile_px));
}

void world_map_view_cai::ui_status_bar_cai(const std::string& host_text)
{
  if (!show_status_bar)
    return;
  const float  bar_h = status_bar_height_cai();
  const ImVec2 at(m_origin.x, m_origin.y + m_size.y - bar_h);
  const ImVec2 size(m_size.x, bar_h);
  ImGui::PushStyleColor(ImGuiCol_ChildBg, theme::k_status_bar_bg);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(ImGui::GetStyle().FramePadding.x, 0.0f));
  if (ui_begin_floating_child_cai("##map_status", at, size, ImGuiChildFlags_AlwaysUseWindowPadding,
                                  ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
  {
    ImGui::AlignTextToFramePadding();
    // left: the position under the mouse (over the map or a card on it)
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const bool   in_map = mouse.x >= m_origin.x && mouse.y >= m_origin.y && mouse.x < m_origin.x + m_size.x && mouse.y < at.y;
    // build 72 fix1: over the map (or panning): the point under the mouse; elsewhere the last
    // one, dimmed; never hovered yet: the map's centre
    // 103 fix3: a narrow map shows 4 decimals (about 10 m), so the scale bar does not cover them
    static constexpr float k_map_status_short_px = 640.0f;
    const bool             narrow                = size.x < k_map_status_short_px;
    auto                   lmbda_coord           = [narrow](double lat, double lon) {
      return narrow ? fmt::format("{:.4f}, {:.4f}", lat, lon) : coord_text_cai(lat, lon);
    };
    if (in_map || (ImGui::IsMouseDragging(ImGuiMouseButton_Left) && m_last_mouse))
    {
      const auto [lat, lon] = in_map ? to_lat_lon_cai(mouse) : *m_last_mouse;
      ImGui::TextUnformatted(lmbda_coord(lat, lon).c_str());
    }
    else if (m_last_mouse)
      ImGui::TextDisabled("%s", lmbda_coord(m_last_mouse->first, m_last_mouse->second).c_str());
    else
      ImGui::TextDisabled("centre %s", lmbda_coord(m_state.center_lat, m_state.center_lon).c_str());
    // 103 fix3: where the text ended (the cursor is on the next line already)
    const float coord_end_x = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x;
    // middle: a scale bar of a round length near k_map_scale_bar_px, and the view's width
    const double px_per_nm = static_cast<double>(m_state.ppd) / 60.0;
    double       bar_nm    = 1.0;
    for (const double step : { 0.1, 0.2, 0.5, 1.0, 2.0, 5.0, 10.0, 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0 })
      if (step * px_per_nm <= k_map_scale_bar_px)
        bar_nm = step;
    const float       bar_px    = static_cast<float>(bar_nm * px_per_nm);
    const double      view_nm   = static_cast<double>(m_size.x) / kx_cai() * 60.0 * std::cos(m_state.center_lat * 3.14159265358979323846 / 180.0);
    const std::string bar_text  = bar_nm < 1.0 ? fmt::format("{:.1f} nm", bar_nm) : fmt::format("{:.0f} nm", bar_nm);
    const std::string view_text = fmt::format("view {:.0f} nm wide", view_nm);
    const float       mid_w     = bar_px + ImGui::CalcTextSize(bar_text.c_str()).x + ImGui::CalcTextSize(view_text.c_str()).x + 24.0f;
    ImGui::SameLine(std::max(coord_end_x + 12.0f, (size.x - mid_w) * 0.5f));
    {
      ImDrawList*  dl   = ImGui::GetWindowDrawList();
      const ImVec2 left = ImGui::GetCursorScreenPos();
      const float  y    = left.y + bar_h * 0.5f + 2.0f;
      const ImU32  ink  = ImGui::GetColorU32(ImGuiCol_Text);
      dl->AddLine(ImVec2(left.x, y), ImVec2(left.x + bar_px, y), ink, 1.5f);
      dl->AddLine(ImVec2(left.x, y - 4.0f), ImVec2(left.x, y + 1.0f), ink, 1.5f);
      dl->AddLine(ImVec2(left.x + bar_px, y - 4.0f), ImVec2(left.x + bar_px, y + 1.0f), ink, 1.5f);
      ImGui::Dummy(ImVec2(bar_px + 6.0f, 1.0f));
    }
    ImGui::SameLine();
    ImGui::TextUnformatted(bar_text.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("%s", view_text.c_str());
    // right: the host's text, the zoom, the world data's detail
    static constexpr const char* k_level_names[] = { "1:110m", "1:50m", "1:10m" };
    // build 79: the clocks first (PC time, sim time)
    // build 81 fix1: only what fits: without the clocks first (and never when show_clock is off:
    // the Mission-X window's header has them), then without the host's text
    std::string clocks = os_time_text_cai();
    if (!sim_time_text_cai().empty())
      clocks += "  \xC2\xB7  " + sim_time_text_cai();
    const std::string zoom_text = fmt::format("zoom {:.1f}  \xC2\xB7  map {}{}", zoom_level_cai(), k_level_names[m_level], m_limited ? " (detail limited)" : "");
    const std::string with_host = host_text.empty() ? zoom_text : host_text + "  \xC2\xB7  " + zoom_text;
    ImGui::SameLine();
    const float start = ImGui::GetCursorPosX() + 12.0f;
    const float edge  = size.x - ImGui::GetStyle().FramePadding.x;
    std::string right = zoom_text;
    for (const std::string& choice : { show_clock ? clocks + "  \xC2\xB7  " + with_host : with_host, with_host, zoom_text })
      if (start + ImGui::CalcTextSize(choice.c_str()).x <= edge)
      {
        right = choice;
        break;
      }
    ImGui::SetCursorPosX(std::max(start, edge - ImGui::CalcTextSize(right.c_str()).x));
    ImGui::TextDisabled("%s", right.c_str());
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("PC: the computer's local time. Sim: X-Plane's local time at the plane (L) and UTC (Z).\n"
                     "Zoom: web-map style (each step doubles it). Map: the world data's detail (Natural Earth scale)");
  }
  ImGui::EndChild();
  add_blocked_rect_cai(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
  ImGui::PopStyleVar();
  ImGui::PopStyleColor();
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
    dl->AddPolyline(pts, 10, color::u32_cai(color::mx_halo_dark, 0.86f), ImDrawFlags_Closed, 1.0f);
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
        if (show_labels && !item.label.empty())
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
        dl->AddPolyline(poly, 4, color::u32_cai(color::mx_halo_dark, 0.86f), ImDrawFlags_Closed, 1.0f);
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

void world_map_view_cai::draw_plane_cai(ImDrawList* dl)
{
  if (!m_plane)
    return;
  const ImVec2 c = to_screen_cai(m_plane->lat, m_plane->lon);
  // size: the fixed symbol (12 px), or the real wing span when that is bigger on screen
  constexpr float k_plane_symbol_px = 12.0f;
  const float     m_per_px          = static_cast<float>(111195.0 / static_cast<double>(m_state.ppd));   // meters a pixel (north-south)
  const float     span_px           = m_plane->span_m > 0.0f ? m_plane->span_m / m_per_px : 0.0f;
  const float     half              = std::max(k_plane_symbol_px, span_px * 0.5f);
  const float     a                 = (m_plane->heading_deg - 90.0f) * 0.0174533f;
  const ImVec2    f(std::cos(a), std::sin(a));   // forward on screen
  const ImVec2    r(-f.y, f.x);                   // right wing
  const auto      at = [&](float fwd, float side) { return ImVec2(c.x + f.x * fwd * half + r.x * side * half, c.y + f.y * fwd * half + r.y * side * half); };
  // a plane outline in units of half the span: fuselage, wings, tail
  const ImVec2 shape[] = { at(1.0f, 0.0f),     at(0.75f, 0.08f),  at(0.15f, 0.1f),  at(0.05f, 1.0f),  at(-0.15f, 1.0f), at(-0.2f, 0.1f),
                           at(-0.7f, 0.08f),   at(-0.8f, 0.38f),  at(-0.95f, 0.38f), at(-0.92f, 0.0f),
                           at(-0.95f, -0.38f), at(-0.8f, -0.38f), at(-0.7f, -0.08f), at(-0.2f, -0.1f), at(-0.15f, -1.0f), at(0.05f, -1.0f),
                           at(0.15f, -0.1f),   at(0.75f, -0.08f) };
  constexpr int k_n = static_cast<int>(sizeof(shape) / sizeof(shape[0]));
  dl->AddConcavePolyFilled(shape, k_n, k_col_plane);
  dl->AddPolyline(shape, k_n, k_col_plane_edge, ImDrawFlags_Closed, 1.5f);
}

float map_press_dead_zone_px_cai()
{
  if (!ui_in_vr_cai())
    return k_map_long_press_move_px;
  return k_map_vr_dead_zone_px * std::max(1.0f, ImGui::GetFontSize() / theme::k_body_font_size);
}

// build 37: hold the left button on the map, without moving, to copy the position under it.
// Works with the VR laser too (X-Plane sends it as mouse down / up). A ring fills while held.
void world_map_view_cai::long_press_cai(ImDrawList* dl, bool hovered, bool active)
{
  if (!copy_text)
    return;
  ImGuiIO&     io  = ImGui::GetIO();
  const double now = ImGui::GetTime();
  if (!ImGui::IsMouseDown(ImGuiMouseButton_Left) || !active)
    m_press_done = false;
  else if (!m_press_done && hovered)
  {
    const ImVec2 d    = ImVec2(io.MousePos.x - io.MouseClickedPos[0].x, io.MousePos.y - io.MouseClickedPos[0].y);
    const float  move = std::sqrt(d.x * d.x + d.y * d.y);
    const float  held = io.MouseDownDuration[0];
    if (move > map_press_dead_zone_px_cai())
      m_press_done = true;   // a pan: no copy for this press
    else if (held >= k_map_long_press_s)
    {
      const auto [lat, lon] = to_lat_lon_cai(io.MouseClickedPos[0]);
      m_press_done          = true;
      if (!on_long_press || !on_long_press(lat, lon))   // build 87: the host's card (moving the plane), else the copy
      {
        m_copy_failed = !copy_text(coord_text_cai(lat, lon));
        m_copied_at   = now;
      }
    }
    else if (held > 0.25f)
    {
      // the ring: starts after a short moment, so a normal click shows nothing
      const float  t = (held - 0.25f) / (k_map_long_press_s - 0.25f);
      const ImVec2 c = io.MouseClickedPos[0];
      dl->AddCircle(c, 14.0f, k_col_copied_bg, 0, 4.0f);
      dl->PathArcTo(c, 14.0f, -1.5707963f, -1.5707963f + t * 6.2831853f, 32);
      dl->PathStroke(k_col_copied, ImDrawFlags_None, 3.0f);
    }
  }
  if (now - m_copied_at < static_cast<double>(k_map_copied_note_s))
  {
    const char*  text = m_copy_failed ? "Could not copy" : "Copied";
    const ImVec2 ts   = ImGui::CalcTextSize(text);
    const ImVec2 at(m_origin.x + (m_size.x - ts.x) * 0.5f, m_origin.y + m_size.y - ts.y - 8.0f);
    dl->AddRectFilled(ImVec2(at.x - 6.0f, at.y - 3.0f), ImVec2(at.x + ts.x + 6.0f, at.y + ts.y + 3.0f), k_col_copied_bg, 4.0f);
    dl->AddText(at, k_col_copied, text);
  }
}

} // namespace mx::ui
