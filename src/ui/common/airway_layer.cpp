// =====================================================================================
// src/ui/common/airway_layer.cpp
// Developer: Snagar.Dev
//
// Role: 116 fix5 / fix6: see airway_layer.hpp.
//   fix6: low airways thin and dashed, high thicker and solid; each airway named once, at the
//   middle of its longest piece inside the view (so it stays on screen at any zoom); a hover
//   gives the name, the level, the flight levels and a one-way direction.
// =====================================================================================

#include "ui/common/airway_layer.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

#include <fmt/format.h>

#include "ui/common/widgets.hpp"

namespace mx::ui
{

namespace
{
constexpr ImU32 k_low_ink      = IM_COL32(30, 140, 70, 225);     // low airways: green (116 fix7: apart from the map's blues)
constexpr ImU32 k_high_ink     = IM_COL32(215, 125, 20, 225);    // high airways: amber (apart from the route's magenta)
constexpr ImU32 k_label_bg     = IM_COL32(255, 255, 255, 220);
constexpr float k_low_px       = 1.0f;
constexpr float k_high_px      = 1.8f;
constexpr float k_route_px     = 3.2f;     // the chosen route's airways
constexpr float k_dash_px      = 6.0f;     // low airways: dash and gap
constexpr float k_gap_px       = 4.0f;
constexpr float k_arrow_px     = 5.0f;
constexpr float k_arrow_at     = 0.3f;     // the arrow's place along the visible piece
constexpr float k_label_pad_px = 8.0f;     // a name fits when the piece is this much longer than it
constexpr float k_hover_px     = 5.0f;     // the mouse this near a line: its details (and a click)
constexpr ImU32 k_mark_ink     = IM_COL32(0, 190, 230, 255);    // 116 fix8: a highlighted airway: cyan
constexpr ImU32 k_mark_halo    = IM_COL32(255, 255, 255, 230);
constexpr float k_mark_px      = 3.6f;

float ppd_for_zoom_cai(double zoom)
{
  return static_cast<float>(std::exp2(zoom) * k_map_zoom_tile_px / 360.0);
}

// Liang-Barsky: the piece of a-b inside the rectangle; false when none
bool clip_cai(ImVec2& a, ImVec2& b, ImVec2 min, ImVec2 max)
{
  float       t0 = 0.0f, t1 = 1.0f;
  const float dx = b.x - a.x, dy = b.y - a.y;
  const float p[4] = { -dx, dx, -dy, dy };
  const float q[4] = { a.x - min.x, max.x - a.x, a.y - min.y, max.y - a.y };
  for (int each = 0; each < 4; ++each)
  {
    if (p[each] == 0.0f)
    {
      if (q[each] < 0.0f)
        return false;
      continue;
    }
    const float t = q[each] / p[each];
    if (p[each] < 0.0f)
      t0 = std::max(t0, t);
    else
      t1 = std::min(t1, t);
    if (t0 > t1)
      return false;
  }
  const ImVec2 start(a.x + dx * t0, a.y + dy * t0);
  const ImVec2 end(a.x + dx * t1, a.y + dy * t1);
  a = start;
  b = end;
  return true;
}

void dashed_line_cai(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 ink, float width)
{
  const float dx = b.x - a.x, dy = b.y - a.y;
  const float length = std::sqrt(dx * dx + dy * dy);
  if (length <= 0.0f)
    return;
  const ImVec2 dir(dx / length, dy / length);
  for (float at = 0.0f; at < length; at += k_dash_px + k_gap_px)
  {
    const float end = std::min(at + k_dash_px, length);
    dl->AddLine(ImVec2(a.x + dir.x * at, a.y + dir.y * at), ImVec2(a.x + dir.x * end, a.y + dir.y * end), ink, width);
  }
}

float distance_to_piece_cai(ImVec2 p, ImVec2 a, ImVec2 b)
{
  const float dx = b.x - a.x, dy = b.y - a.y;
  const float len2 = dx * dx + dy * dy;
  float       t    = len2 > 0.0f ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / len2 : 0.0f;
  t                = std::clamp(t, 0.0f, 1.0f);
  const float ex = a.x + dx * t - p.x, ey = a.y + dy * t - p.y;
  return std::sqrt(ex * ex + ey * ey);
}
} // namespace

ImU32 airway_layer_cai::highlight_colour_cai()
{
  return k_mark_ink;
}

bool airway_layer_cai::click_cai(ImVec2 screen)
{
  std::string hit;
  for (const auto& [box, name] : m_name_boxes)
    if (screen.x >= box.x && screen.x <= box.z && screen.y >= box.y && screen.y <= box.w)
      hit = name;
  if (hit.empty())
  {
    float best = k_hover_px;
    for (const auto& p : m_pieces)
      if (const float d = distance_to_piece_cai(screen, p.a, p.b); d < best)
      {
        best = d;
        hit  = p.name;
      }
  }
  if (hit.empty())
    return false;
  if (m_highlighted.erase(hit) == 0)
    m_highlighted.insert(hit);
  return true;
}

ImU32 airway_layer_cai::low_colour_cai()
{
  return k_low_ink;
}

ImU32 airway_layer_cai::high_colour_cai()
{
  return k_high_ink;
}

std::string airway_layer_cai::details_text_cai(const mx::nav::airway_network_cai& network, std::uint32_t id)
{
  const auto& seg   = network.segment_cai(id);
  const auto& nodes = network.nodes_cai();
  std::string text  = fmt::format("{} \xC2\xB7 {} \xC2\xB7 FL{:03}-FL{:03}", network.airway_name_cai(seg.airway),
                                  seg.level == mx::nav::k_airway_level_high ? "High" : "Low", seg.base_fl, seg.top_fl);
  if (seg.direction != 'N')
  {
    const auto& from = nodes[seg.direction == 'F' ? seg.a : seg.b];
    const auto& to   = nodes[seg.direction == 'F' ? seg.b : seg.a];
    text += fmt::format(" \xC2\xB7 one way: {} to {}", from.ident, to.ident);
  }
  text += fmt::format("\n{} - {}", nodes[seg.a].ident, nodes[seg.b].ident);
  return text;
}

void airway_layer_cai::draw_cai(world_map_view_cai& view, ImDrawList* dl, const mx::nav::nav_index_cai* index, int levels,
                                const std::set<std::string>& route_airways, bool hovered)
{
  m_drawn    = 0;
  m_labelled = 0;
  m_arrows   = 0;
  m_label_at.clear();
  m_hover_text.clear();
  m_pieces.clear();
  m_name_boxes.clear();
  if (index == nullptr || levels == 0)
    return;
  const float ppd = view.state_cai().ppd;
  if (ppd < ppd_for_zoom_cai(k_airway_line_zoom))
    return;   // further out: a blur
  const auto&  network = index->airways_cai();
  const auto   box     = view.view_box_cai();
  const auto   ids     = network.segments_in_box_cai(box.min_lat, box.max_lat, box.min_lon, box.max_lon, levels);
  const bool   names   = view.show_labels && ppd >= ppd_for_zoom_cai(k_airway_label_zoom);
  const bool   arrows  = ppd >= ppd_for_zoom_cai(k_airway_arrow_zoom);
  const ImVec2 origin  = view.origin_cai();
  const ImVec2 size    = view.size_cai();
  const ImVec2 max(origin.x + size.x, origin.y + size.y);
  const auto&  nodes   = network.nodes_cai();
  const ImVec2 mouse   = ImGui::GetIO().MousePos;
  float        hover_best = k_hover_px;
  // the longest visible piece of each airway (its name goes at that piece's middle)
  struct piece
  {
    ImVec2        a, b;
    float         length{ 0.0f };
    std::uint32_t id{ 0 };
  };
  std::unordered_map<std::uint32_t, piece> longest;
  std::vector<drawn_piece>                 marked;   // 116 fix8
  for (const auto id : ids)
  {
    if (m_drawn >= k_airway_most_drawn)
      break;
    const auto& seg = network.segment_cai(id);
    ImVec2      a   = view.to_screen_cai(nodes[seg.a].lat, nodes[seg.a].lon);
    ImVec2      b   = view.to_screen_cai(nodes[seg.b].lat, nodes[seg.b].lon);
    if (!clip_cai(a, b, origin, max))
      continue;
    const std::string& name  = network.airway_name_cai(seg.airway);
    const bool         route = route_airways.count(name) != 0;
    const bool         high  = seg.level == mx::nav::k_airway_level_high;
    const bool         mark  = m_highlighted.count(name) != 0;
    const ImU32        ink   = high ? k_high_ink : k_low_ink;
    const float        width = route ? k_route_px : (high ? k_high_px : k_low_px);
    if (mark)
    {
      marked.push_back({ a, b, name });   // drawn last, on top
    }
    else if (high || route)
      dl->AddLine(a, b, ink, width);
    else
      dashed_line_cai(dl, a, b, ink, width);
    m_pieces.push_back({ a, b, name });
    ++m_drawn;
    const float dx = b.x - a.x, dy = b.y - a.y;
    const float length = std::sqrt(dx * dx + dy * dy);
    if (arrows && seg.direction != 'N' && length > k_arrow_px * 4.0f)
    {
      // full segment direction (the visible piece keeps it)
      const float  sign = seg.direction == 'F' ? 1.0f : -1.0f;
      const ImVec2 dir(sign * dx / length, sign * dy / length);
      const ImVec2 mid(a.x + dx * k_arrow_at, a.y + dy * k_arrow_at);
      const ImVec2 tip(mid.x + dir.x * k_arrow_px, mid.y + dir.y * k_arrow_px);
      const ImVec2 left(mid.x - dir.x * k_arrow_px - dir.y * k_arrow_px, mid.y - dir.y * k_arrow_px + dir.x * k_arrow_px);
      const ImVec2 right(mid.x - dir.x * k_arrow_px + dir.y * k_arrow_px, mid.y - dir.y * k_arrow_px - dir.x * k_arrow_px);
      dl->AddTriangleFilled(tip, left, right, ink);
      ++m_arrows;
    }
    if (auto& best = longest[seg.airway]; length > best.length)
      best = { a, b, length, id };
    if (hovered)
      if (const float d = distance_to_piece_cai(mouse, a, b); d < hover_best)
      {
        hover_best   = d;
        m_hover_text = details_text_cai(network, id);
      }
  }
  for (const auto& p : marked)   // 116 fix8: the highlighted airways on top
  {
    dl->AddLine(p.a, p.b, k_mark_halo, k_mark_px + 2.0f);
    dl->AddLine(p.a, p.b, k_mark_ink, k_mark_px);
  }
  if (names)
    for (const auto& [airway, best] : longest)
    {
      const std::string& name = network.airway_name_cai(airway);
      const ImVec2       ts   = ImGui::CalcTextSize(name.c_str());
      if (best.length < ts.x + k_label_pad_px)
        continue;   // does not fit on its visible piece: the hover still tells
      const ImVec2 mid((best.a.x + best.b.x) * 0.5f, (best.a.y + best.b.y) * 0.5f);
      const ImVec2 pos(mid.x - ts.x * 0.5f, mid.y - ts.y * 0.5f);
      const ImVec4 label(pos.x - 3.0f, pos.y - 1.0f, pos.x + ts.x + 3.0f, pos.y + ts.y + 1.0f);
      if (!view.claim_label_cai(label))
        continue;
      const ImU32 ink  = network.segment_cai(best.id).level == mx::nav::k_airway_level_high ? k_high_ink : k_low_ink;
      const bool  mark = m_highlighted.count(name) != 0;   // 116 fix8: filled cyan
      dl->AddRectFilled(ImVec2(label.x, label.y), ImVec2(label.z, label.w), mark ? k_mark_ink : k_label_bg, 3.0f);
      dl->AddRect(ImVec2(label.x, label.y), ImVec2(label.z, label.w), mark ? k_mark_ink : ink, 3.0f, 0, 1.2f);
      dl->AddText(pos, mark ? IM_COL32(255, 255, 255, 255) : (ink | IM_COL32(0, 0, 0, 255)), name.c_str());
      m_name_boxes.emplace_back(label, name);
      m_label_at[name] = mid;
      ++m_labelled;
    }
  if (!m_hover_text.empty())
    ui_tooltip_cai(m_hover_text.c_str());
}

} // namespace mx::ui
