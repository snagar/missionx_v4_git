// =====================================================================================
// src/ui/common/weather_layer.cpp
// Developer: Snagar.Dev
//
// Role:
//   Build 73: see weather_layer.hpp.
// =====================================================================================

#include "ui/common/weather_layer.hpp"

#include <array>
#include <cmath>
#include <utility>
#include <vector>

#include <fmt/format.h>

#include "ui/common/widgets.hpp"

namespace mx::ui
{

ImU32 weather_layer_cai::category_color_cai(const std::string& flight_category)
{
  if (flight_category == "VFR")
    return IM_COL32(30, 150, 60, 255);
  if (flight_category == "MVFR")
    return IM_COL32(30, 90, 200, 255);
  if (flight_category == "IFR")
    return IM_COL32(210, 40, 40, 255);
  if (flight_category == "LIFR")
    return IM_COL32(190, 40, 190, 255);
  return IM_COL32(120, 120, 120, 255);   // unknown
}

weather_layer_cai::barb_feathers weather_layer_cai::feathers_cai(int wind_kt)
{
  barb_feathers out;
  int           rest = (std::max(0, wind_kt) + 2) / 5 * 5;   // to the nearest 5 kt
  out.pennants       = rest / 50;
  rest -= out.pennants * 50;
  out.full = rest / 10;
  rest -= out.full * 10;
  out.half = rest >= 5 ? 1 : 0;
  return out;
}

namespace
{

const ImU32 k_col_barb    = IM_COL32(25, 25, 35, 255);
const ImU32 k_col_outline = IM_COL32(255, 255, 255, 235);

// the standard wind barb: the staff points where the wind comes from; feathers at its far end
// (a triangle 50 kt, a full feather 10 kt, a half 5 kt), on the staff's clockwise side
void draw_barb_cai(ImDrawList* dl, ImVec2 at, int from_deg, int wind_kt, float staff, bool gust)
{
  const double radians = from_deg * 3.14159265358979323846 / 180.0;
  const ImVec2 dir(static_cast<float>(std::sin(radians)), -static_cast<float>(std::cos(radians)));   // north up
  const ImVec2 side(-dir.y, dir.x);                                                                     // 90 deg clockwise
  const ImVec2 start(at.x + dir.x * k_weather_dot_px, at.y + dir.y * k_weather_dot_px);
  const ImVec2 tip(at.x + dir.x * (k_weather_dot_px + staff), at.y + dir.y * (k_weather_dot_px + staff));
  const float  feather = staff * 0.45f;
  const float  gap     = staff * 0.16f;
  const auto   f       = weather_layer_cai::feathers_cai(wind_kt);
  // the outlines first, then the dark strokes (one clean shape)
  std::vector<std::pair<ImVec2, ImVec2>> strokes;
  strokes.emplace_back(start, tip);
  float along = 0.0f;   // from the tip inward
  auto lmbda_point = [&](float back, float out) {
    return ImVec2(tip.x - dir.x * back + side.x * out, tip.y - dir.y * back + side.y * out);
  };
  std::vector<std::array<ImVec2, 3>> pennants;
  for (int count = 0; count < f.pennants; ++count)
  {
    pennants.push_back({ lmbda_point(along, 0.0f), lmbda_point(along + gap * 0.5f, feather), lmbda_point(along + gap * 1.5f, 0.0f) });
    along += gap * 1.8f;
  }
  for (int count = 0; count < f.full; ++count)
  {
    strokes.emplace_back(lmbda_point(along, 0.0f), lmbda_point(along - gap * 0.6f, feather));
    along += gap;
  }
  if (f.half > 0)
  {
    if (f.pennants == 0 && f.full == 0)
      along += gap;   // a lone half feather sits off the tip
    strokes.emplace_back(lmbda_point(along, 0.0f), lmbda_point(along - gap * 0.3f, feather * 0.5f));
  }
  for (const auto& [from, to] : strokes)
    dl->AddLine(from, to, k_col_outline, 4.5f);
  for (const auto& tri : pennants)
    dl->AddTriangle(tri[0], tri[1], tri[2], k_col_outline, 3.0f);
  for (const auto& [from, to] : strokes)
    dl->AddLine(from, to, k_col_barb, 2.0f);
  for (const auto& tri : pennants)
    dl->AddTriangleFilled(tri[0], tri[1], tri[2], k_col_barb);
  if (gust)   // a small mark past the tip
    dl->AddCircleFilled(ImVec2(tip.x + dir.x * 3.5f, tip.y + dir.y * 3.5f), 2.2f, k_col_barb);
}

} // namespace

void weather_layer_cai::draw_cai(world_map_view_cai& view, ImDrawList* dl, bool hovered, const std::vector<mx::weather::station_metar>& stations)
{
  m_drawn         = 0;
  m_barbs         = 0;
  const float ppd = view.state_cai().ppd;
  if (ppd < k_weather_ppd)
    return;
  const ImVec2 origin = view.origin_cai();
  const ImVec2 size   = view.size_cai();
  const ImVec2 mouse  = ImGui::GetIO().MousePos;
  const bool   labels = view.show_labels && ppd >= k_weather_label_ppd;
  const mx::weather::station_metar* under_mouse = nullptr;
  float                             best        = k_weather_hover_px;
  for (const auto& station : stations)
  {
    const ImVec2 at = view.to_screen_cai(station.lat, station.lon);
    if (at.x < origin.x - 30.0f || at.y < origin.y - 30.0f || at.x > origin.x + size.x + 30.0f || at.y > origin.y + size.y + 30.0f)
      continue;
    const ImU32 colour = category_color_cai(station.flight_category);
    // build 74: the wind as a barb (from k_weather_barb_ppd), calm as a ring, variable as "VRB"
    const bool  barbs = ppd >= k_weather_barb_ppd;
    const float staff = ImGui::GetFontSize() * k_weather_staff_em;
    if (barbs && station.wind_dir_deg && station.wind_kt > k_weather_calm_kt)
    {
      draw_barb_cai(dl, at, *station.wind_dir_deg, station.wind_kt, staff, station.gust_kt.has_value());
      ++m_barbs;
    }
    dl->AddCircleFilled(at, k_weather_dot_px + 1.5f, k_col_outline);
    dl->AddCircleFilled(at, k_weather_dot_px, colour);
    if (barbs && station.wind_kt <= k_weather_calm_kt && !station.wind_variable)
      dl->AddCircle(at, k_weather_dot_px + 4.0f, k_col_barb, 0, 1.8f);   // calm
    if (barbs && station.wind_variable && station.wind_kt > k_weather_calm_kt)
    {
      const ImVec2 pos(at.x + k_weather_dot_px + 3.0f, at.y - ImGui::GetFontSize() * 0.5f);
      dl->AddText(ImVec2(pos.x + 1.0f, pos.y + 1.0f), k_col_outline, "VRB");
      dl->AddText(pos, k_col_barb, "VRB");
    }
    ++m_drawn;
    if (labels)
    {
      std::string text = station.icao;
      if (station.wind_dir_deg && station.wind_kt > 0)
        text += fmt::format(" {:03d}/{}", *station.wind_dir_deg, station.wind_kt);
      else if (station.wind_kt > 0)
        text += fmt::format(" VRB/{}", station.wind_kt);
      if (station.gust_kt)
        text += fmt::format("G{}", *station.gust_kt);
      if (!station.ceiling.empty())   // build 74
        text += "  " + station.ceiling;
      if (!station.visibility.empty())
        text += "  " + station.visibility + "SM";
      const ImVec2 ts = ImGui::CalcTextSize(text.c_str());
      const ImVec2 pos(at.x - ts.x * 0.5f, at.y + k_weather_dot_px + 5.0f);
      const ImVec4 box(pos.x - 2.0f, pos.y, pos.x + ts.x + 2.0f, pos.y + ts.y);
      if (view.claim_label_cai(box))
      {
        dl->AddRectFilled(ImVec2(box.x, box.y), ImVec2(box.z, box.w), IM_COL32(255, 255, 255, 200), 2.0f);
        dl->AddText(pos, colour, text.c_str());
      }
    }
    if (hovered)
    {
      const float distance = std::hypot(at.x - mouse.x, at.y - mouse.y);
      if (distance < best)
      {
        best        = distance;
        under_mouse = &station;
      }
    }
  }
  if (under_mouse != nullptr)
    ui_tooltip_cai(fmt::format("{}  {}\n{}\n\n{}", under_mouse->icao, under_mouse->flight_category, under_mouse->raw, k_weather_external_note).c_str());
}

} // namespace mx::ui
