#pragma once
// =====================================================================================
// ui/common/world_map_view.hpp
// Developer: Snagar.Dev
//
// Role:
//   The world map drawing (step M1a-1), shared by every window that shows a map: the
//   Designer's Map window now, the pilot's briefing and random missions page later. It
//   draws into the area it is given and knows nothing about its host.
//
//   Projection: plain latitude / longitude at world and continent zoom (a steady
//   rectangle). From k_map_local_scale_ppd the longitude is scaled by cos(view centre
//   latitude, at most k_map_local_scale_max_lat), so shapes look right up close. The view
//   cannot be panned past the poles. Detail level by zoom (pixels per degree):
//   1:110m under k_map_level_50m_ppd, 1:50m under k_map_level_10m_ppd, then 1:10m.
//
//   Speed and limits: X-Plane's window drawing uses 16-bit vertex indices (at most 65 535
//   vertices per window), so at most k_map_max_points line points are drawn a frame; points
//   closer than k_map_min_step_px to the last one drawn are skipped. Only lines whose box
//   is in view are looked at.
//
// Use:
//   drag = pan, wheel = zoom at the mouse, double-click = zoom in there, buttons:
//   + / - / whole world. The position under the mouse shows at the bottom.
// =====================================================================================

#include <algorithm>
#include <cstdint>
#include <functional>

#include "ui/common/tool_row.hpp"
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <imgui.h>

#include "core/map/world_data.hpp"

namespace mx::ui
{

inline constexpr double k_map_zoom_tile_px  = 256.0;   // build 71: web-map zoom: the world in 256 px at zoom 0
inline constexpr double k_map_scale_bar_px  = 110.0;   // build 71: the status bar's scale bar is at most this long
inline constexpr float k_map_min_ppd        = 1.0f;       // whole world in 360 px
inline constexpr float k_map_max_ppd        = 200000.0f;  // build 42: about 0.5 m a pixel (picking one gate among many)
inline constexpr float k_map_default_ppd    = 2.5f;
inline constexpr float k_map_level_50m_ppd  = 12.0f;
inline constexpr float k_map_level_10m_ppd  = 150.0f;   // 1:10m only when the view is ~8 degrees wide: keeps under the point budget
inline constexpr float k_map_wheel_zoom     = 1.25f;
inline constexpr float k_map_button_zoom    = 2.0f;
inline constexpr int   k_map_max_points     = 20000;
inline constexpr float k_map_min_step_px    = 1.5f;
inline constexpr double k_map_max_lat       = 90.0;
inline constexpr float k_map_local_scale_ppd   = 12.0f;   // below: no east-west scaling (build 32)
inline constexpr double k_map_local_scale_max_lat = 60.0;
inline constexpr int    k_map_coord_decimals   = 8;      // build 37: as in WorldEditor, signed
inline constexpr float  k_map_long_press_s     = 1.5f;   // build 37: hold this long (without moving) to copy the position
inline constexpr float  k_map_long_press_move_px = 6.0f; // more movement is a pan (VR pointers shake a little)
inline constexpr float  k_map_vr_dead_zone_px    = 16.0f; // build 79: in VR, the press's dead zone (x the text scale): no pan inside it
// build 79: how far a press may move before it is a pan (the long press is cancelled): larger in VR
float map_press_dead_zone_px_cai();
inline constexpr float  k_map_copied_note_s    = 5.0f;   // "Copied" shown this long

// Things a host draws on the map (build 32): lines, rings, stars, the plane, dots. Sizes in
// pixels (they keep their size at every zoom).
enum class map_overlay_kind
{
  line,         // points: a polyline
  ring,         // points: closed
  star_big,     // points[0]: a leg's mandatory target
  star_small,   // points[0]: another task
  plane,        // points[0]: the start / the plane (heading_deg)
  dot,          // points[0]: markers, instances
};

struct map_overlay_item
{
  map_overlay_kind                       kind{ map_overlay_kind::dot };
  std::vector<std::pair<double, double>> points;   // lat, lon
  ImU32                                  color{ IM_COL32(255, 160, 0, 255) };
  float                                  heading_deg{ 0.0f };
  std::string                            label;     // drawn next to a star
};
struct map_view_state
{
  double center_lat{ 20.0 };
  double center_lon{ 0.0 };
  float  ppd{ k_map_default_ppd };   // pixels per degree of latitude
};

class map_layer_list_cai;

class world_map_view_cai
{
public:
  explicit world_map_view_cai(mx::map::world_data_loader_cai& loader) : m_loader(loader) {}

  // Draws the map in an area of "size" (0 = all that is left) at the cursor.
  void ui_draw_cai(const char* id, ImVec2 size = ImVec2(0.0f, 0.0f));

  // What the host draws on top (kept until set again).
  void set_overlay_cai(std::vector<map_overlay_item> items) { m_overlay = std::move(items); }

  // build 36: extra buttons on the tool row (drawn after "World"); the host's own toggles.
  // 114 fix1: the host adds them to the row (a tool that does not fit goes behind "...")
  std::function<void(tool_row_cai& row)> add_extra_tools;
  bool show_clock{ true };   // build 81 fix1: off where the window shows the clock itself
  // build 53: the host's tools at the start of the tool row (before the zoom buttons).
  std::function<void(tool_row_cai& row)> add_leading_tools;

  // build 36: the plane (nullopt = not shown). Drawn as a symbol; at close zoom to scale
  // (its wing span), pointing along its heading.
  struct plane_marker
  {
    double lat{ 0.0 }, lon{ 0.0 };
    float  heading_deg{ 0.0f };
    float  span_m{ 0.0f };   // 0 = always the fixed-size symbol
  };
  void set_plane_cai(std::optional<plane_marker> plane) { m_plane = plane; }

  // build 37: the host's toggles. show_overlay = the mission markers (stars, start plane);
  // show_labels = their text.
  bool show_overlay{ true };
  bool show_labels{ true };

  // build 39: called when the user moves the map by hand (a pan, the World button). The
  // host stops following the plane. Zooming (wheel, buttons) keeps following.
  std::function<void()> on_user_moved;
  // 102 fix11: counts the frames the map was moved or zoomed by hand (drag, wheel, double-click);
  // a move made by the plugin (centre on, a plate's fit, following the plane) does not count
  [[nodiscard]] std::uint64_t hand_moves_cai() const { return m_hand_moves; }

  // build 40: a short click on the map (no pan, no long press), with its position.
  std::function<void(double lat, double lon)> on_click;
  // build 87: a long press: the host may take it (true: no copy of the position)
  std::function<bool(double lat, double lon)> on_long_press;

  // build 44 fix2: one list of label boxes per frame, shared by every layer. claim_label_cai()
  // is false (and claims nothing) when the box would cover a label already placed.
  // Order of importance: the mission's labels (reserved first), then what the layers claim.
  bool claim_label_cai(const ImVec4& box);
  void force_label_cai(const ImVec4& box) { m_label_boxes.push_back(box); }   // always drawn (a selected mark)

  // build 38: layers the host draws between the land lines and the mission markers
  // (the airports). hovered = the mouse is over the map.
  std::function<void(ImDrawList* dl, bool hovered)> draw_layers;
  // build 55: the layers (when set, they replace draw_layers and the map's own mission
  // markers and plane: those are layers too, drawn with the two functions below)
  map_layer_list_cai* layers{ nullptr };
  void draw_mission_markers_cai(ImDrawList* dl) { draw_overlay_cai(dl); }
  void draw_plane_marker_cai(ImDrawList* dl) { draw_plane_cai(dl); }

  // The area last drawn, and the map box it shows (lon may pass +-180; lon span >= 360 = all).
  [[nodiscard]] ImVec2 origin_cai() const { return m_origin; }
  [[nodiscard]] ImVec2 size_cai() const { return m_size; }
  struct view_box
  {
    double min_lat{ -90.0 }, max_lat{ 90.0 }, min_lon{ -180.0 }, max_lon{ 180.0 };
  };
  [[nodiscard]] view_box view_box_cai() const;

  // build 37: a long press copies "lat, lon" through this (true = copied). Not set = no copy.
  std::function<bool(const std::string&)> copy_text;

  // "-19.20000000, -45.60000000"
  static std::string coord_text_cai(double lat, double lon);

  // build 54: the point goes to the middle of the visible part (see set_insets_cai())
  void                                center_on_cai(double lat, double lon, std::optional<float> ppd = std::nullopt);
  // build 54: pixels covered by the host's panels on the left / right (the airport panel, the
  // plate window); centring and fitting use the part between them
  void set_insets_cai(float left, float right)
  {
    m_inset_left  = left;
    m_inset_right = right;
  }
  // build 58 fix1: a panel the host draws over the map this frame (screen rect): the map ignores
  // the mouse there from the next frame on
  void add_blocked_rect_cai(ImVec2 min, ImVec2 max) { m_blocked_next.emplace_back(min.x, min.y, max.x, max.y); }
  [[nodiscard]] float inset_left_cai() const { return m_inset_left; }
  [[nodiscard]] float inset_right_cai() const { return m_inset_right; }
  [[nodiscard]] float visible_width_cai() const { return std::max(1.0f, m_size.x - m_inset_left - m_inset_right); }
  // build 71: the status bar along the map's bottom (the mouse position, a scale bar, the zoom,
  // the world data's detail and the host's text). The host draws it after the plate cards and
  // before its airport card (the map panel's stack); its height is kept clear: a fit, and the
  // airport card, end above it.
  void ui_status_bar_cai(const std::string& host_text = {});
  bool show_status_bar{ true };   // build 72 fix1: the host's setting (off: no bar, no room kept)
  [[nodiscard]] float status_bar_height_cai() const;
  [[nodiscard]] float visible_height_cai() const { return std::max(1.0f, m_size.y - status_bar_height_cai()); }
  // build 71: web-map style zoom level (0 = the whole world in 256 px)
  [[nodiscard]] double zoom_level_cai() const;
  [[nodiscard]] const map_view_state& state_cai() const { return m_state; }
  [[nodiscard]] double px_per_lon_deg_cai() const { return kx_cai(); }   // build 81 fix1
  void                                set_state_cai(const map_view_state& state);

  // Last frame's facts (tests, trace).
  [[nodiscard]] int  level_cai() const { return m_level; }
  [[nodiscard]] int  points_drawn_cai() const { return m_points_drawn; }
  [[nodiscard]] bool limited_cai() const { return m_limited; }
  [[nodiscard]] std::optional<std::pair<double, double>> mouse_lat_lon_cai() const { return m_mouse; }

  // Screen <-> map for the area last drawn (overlays will use these).
  [[nodiscard]] ImVec2                    to_screen_cai(double lat, double lon) const;
  [[nodiscard]] std::pair<double, double> to_lat_lon_cai(ImVec2 screen) const;

  static int level_for_ppd_cai(float ppd, const mx::map::world_data& data);

  // zoom by "factor" keeping the map point under "screen" still (the wheel does this).
  // build 64: public, so things drawn on the map (the plate cards) can pass the wheel on.
  void zoom_at_cai(ImVec2 screen, float factor);

private:
  tool_row_cai m_tools;   // 114 fix1
  std::uint64_t m_hand_moves{ 0 };   // 102 fix11
  void   draw_lines_cai(ImDrawList* dl, const mx::map::world_data& data);
  void   draw_overlay_cai(ImDrawList* dl);
  double kx_cai() const;   // pixels per degree of longitude

  mx::map::world_data_loader_cai& m_loader;
  map_view_state                  m_state;
  ImVec2                          m_origin{ 0, 0 };   // the area last drawn
  ImVec2                          m_size{ 0, 0 };
  int                             m_level{ 0 };
  int                             m_points_drawn{ 0 };
  bool                            m_limited{ false };
  std::optional<std::pair<double, double>> m_mouse;
  std::optional<std::pair<double, double>> m_last_mouse;   // build 72 fix1: the last position over the map (or while panning)
  bool                                     m_pan_logged{ false };   // 97 fix4: the pan's start was logged
  std::optional<ImVec2>                    m_pan_last;     // build 82: the mouse last frame while panning (also outside the window)
  std::vector<map_overlay_item>            m_overlay;
  std::optional<plane_marker>              m_plane;
  void                                     draw_plane_cai(ImDrawList* dl);
  void                                     long_press_cai(ImDrawList* dl, bool hovered, bool active);
  std::vector<ImVec4>                      m_label_boxes;   // build 44 fix2
  float                                    m_inset_left{ 0.0f };    // build 54
  std::vector<ImVec4>                      m_blocked;               // build 58 fix1: panels over the map (last frame)
  std::vector<ImVec4>                      m_blocked_next;
  float                                    m_inset_right{ 0.0f };
  bool                                     m_press_done{ false };   // this press already copied
  double                                   m_press_at{ -100.0 };    // build 40: when the map was pressed
  double                                   m_copied_at{ -100.0 };   // ImGui time of the last copy
  bool                                     m_copy_failed{ false };
};

} // namespace mx::ui
