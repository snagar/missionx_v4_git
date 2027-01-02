#pragma once
// =====================================================================================
// src/ui/common/airway_layer.hpp
// Developer: Snagar.Dev
//
// Role: 116 fix5: the airways on the map (the nav data's earth_awy.dat, already in memory for
//   IFR). Low airways green and dashed, high amber and solid (116 fix7); by zoom: nothing (a blur), the lines, then
//   the airway names at the segments' middles (the labels button), then arrows on one-way
//   segments. The airways of the chosen route are drawn thicker. Drawing only: nothing is
//   written anywhere (licensed data).
//
// Classes:
//   airway_layer_cai - the drawing (the segments in view from the network's 1 degree squares).
// =====================================================================================

#include <memory>
#include <set>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <imgui.h>

#include "core/nav/nav_index.hpp"
#include "ui/common/world_map_view.hpp"

namespace mx::ui
{

inline constexpr double k_airway_line_zoom  = 5.5;    // the lines from this zoom level (the status bar's zoom)
inline constexpr double k_airway_label_zoom = 6.0;    // + the names (116 fix6: from 6)
inline constexpr double k_airway_arrow_zoom = 8.0;    // + one-way arrows
inline constexpr int    k_airway_most_drawn = 6000;   // a guard: never more segments a frame

class airway_layer_cai
{
public:
  // levels: mx::nav::k_airway_level_low | k_airway_level_high; route_airways: drawn thicker
  // hovered: the mouse is over the map (a line near it gives its details)
  void draw_cai(world_map_view_cai& view, ImDrawList* dl, const mx::nav::nav_index_cai* index, int levels,
                const std::set<std::string>& route_airways, bool hovered = false);
  // "Q120 · High · FL180-FL450 · one way: A to B" and its ends
  static std::string details_text_cai(const mx::nav::airway_network_cai& network, std::uint32_t id);
  [[nodiscard]] const std::unordered_map<std::string, ImVec2>& label_at_cai() const { return m_label_at; }   // the tests
  [[nodiscard]] const std::string& hover_text_cai() const { return m_hover_text; }

  // 116 fix8: a click on a name (or within a few pixels of a line) turns that airway's highlight
  // on / off; true when the click was an airway's. Several can be highlighted.
  bool click_cai(ImVec2 screen);
  void clear_highlights_cai() { m_highlighted.clear(); }
  [[nodiscard]] const std::set<std::string>& highlighted_cai() const { return m_highlighted; }
  static ImU32 highlight_colour_cai();
  [[nodiscard]] int drawn_cai() const { return m_drawn; }        // the tests
  [[nodiscard]] int labelled_cai() const { return m_labelled; }
  [[nodiscard]] int arrows_cai() const { return m_arrows; }

  static ImU32 low_colour_cai();
  static ImU32 high_colour_cai();

private:
  int m_drawn{ 0 };
  int m_labelled{ 0 };
  int m_arrows{ 0 };
  std::unordered_map<std::string, ImVec2> m_label_at;   // each name's place last frame
  std::string                             m_hover_text;
  std::set<std::string>                   m_highlighted;   // 116 fix8
  struct drawn_piece
  {
    ImVec2      a, b;
    std::string name;
  };
  std::vector<drawn_piece>                m_pieces;        // last frame's lines (the clicks)
  std::vector<std::pair<ImVec4, std::string>> m_name_boxes;   // last frame's names
};

} // namespace mx::ui
