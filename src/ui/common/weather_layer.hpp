#pragma once
// =====================================================================================
// src/ui/common/weather_layer.hpp
// Developer: Snagar.Dev
//
// Role:
//   Build 73: the weather stations on the map (the METARs of aviationweather.gov, read by
//   mx::weather::metar_area_service_cai): a dot in the flight category's colour (VFR green,
//   MVFR blue, IFR red, LIFR magenta), a wind line pointing where the wind comes from, and
//   closer in the ICAO and the wind. Hover: the raw METAR, with the note that this is external
//   data and X-Plane's own weather may differ.
//
// Classes:
//   weather_layer_cai - the drawing and the hover.
// =====================================================================================

#include <string>
#include <vector>

#include <imgui.h>

#include "core/weather/metar_area.hpp"
#include "ui/common/world_map_view.hpp"

namespace mx::ui
{

inline constexpr float k_weather_ppd        = 60.0f;    // the stations from this zoom (pixels per degree)
inline constexpr float k_weather_label_ppd  = 250.0f;   // + the ICAO and the wind
inline constexpr float k_weather_dot_px     = 7.0f;     // build 74: larger, white ring
inline constexpr float k_weather_barb_ppd   = 120.0f;   // build 74: wind barbs from this zoom (dots alone before)
inline constexpr float k_weather_staff_em   = 2.5f;     // build 74: the barb's staff, in text heights
inline constexpr int   k_weather_calm_kt    = 2;        // build 74: up to this: calm (a ring)
inline constexpr float k_weather_hover_px   = 8.0f;
inline constexpr const char* k_weather_external_note = "External data (aviationweather.gov): X-Plane's own weather may differ.";

class weather_layer_cai
{
public:
  void draw_cai(world_map_view_cai& view, ImDrawList* dl, bool hovered, const std::vector<mx::weather::station_metar>& stations);
  [[nodiscard]] int drawn_cai() const { return m_drawn; }   // stations last frame (tests)
  [[nodiscard]] static ImU32 category_color_cai(const std::string& flight_category);
  // build 74: a speed's feathers (rounded to 5 kt): triangles (50), full (10), half (5)
  struct barb_feathers
  {
    int pennants{ 0 };
    int full{ 0 };
    int half{ 0 };
  };
  [[nodiscard]] static barb_feathers feathers_cai(int wind_kt);
  [[nodiscard]] int barbs_cai() const { return m_barbs; }   // barbs last frame (tests)

private:
  int m_drawn{ 0 };
  int m_barbs{ 0 };
};

} // namespace mx::ui
