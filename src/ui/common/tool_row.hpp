#pragma once
// =====================================================================================
// src/ui/common/tool_row.hpp
// Developer: Snagar.Dev
//
// Role: 114 fix1: a tool row that never cuts buttons off. The host adds its tools each frame (in
//       their order, each with a priority: 0 = always shown); the row draws what fits, lowest
//       priority first to go, and puts the rest behind a "..." button (a menu of the same tools).
//       114 fix2: every tool declares its width (from the current font, each frame: nothing is
//       remembered, so a wide window shows everything) and its name; in the menu a tool draws
//       itself as a full-width line with its icon and name (tool_row_cai::menu_item_cai).
//       A tool can shrink first (the airport search box): it asks narrow_cai(id).
// =====================================================================================

#include <functional>
#include <string>
#include <unordered_set>
#include <vector>

namespace mx::ui
{

class tool_row_cai
{
public:
  struct tool
  {
    std::string                      id;
    int                              priority{ 0 };   // 0 = always in the row; higher = hidden sooner
    std::string                      name;            // its name in the "..." menu
    std::function<float()>           width;           // its width in the row (full size), this frame
    std::function<void(bool in_menu)> draw;           // in_menu: a menu line (icon and name)
    bool                             group{ false };  // a divider before it (in the row)
    float                            shrink{ 0.0f };  // pixels it gives up when narrow_cai(id)
  };
  void add_cai(tool one) { m_tools.push_back(std::move(one)); }
  void clear_cai() { m_tools.clear(); }
  // draws the row at the cursor (one line), in "avail" pixels (<= 0: the rest of the line)
  void draw_cai(float avail = 0.0f);
  [[nodiscard]] bool        narrow_cai(const std::string& id) const { return m_narrow.count(id) != 0; }
  [[nodiscard]] std::size_t hidden_count_cai() const { return m_hidden; }   // for the tests
  [[nodiscard]] float       needed_width_cai() const { return m_needed; }   // every tool, full size (the tests)

  // the widths of the usual buttons, from the current font
  static float text_button_width_cai(const char* text);   // ui_button_cai / ui_color_button_cai (size 0)
  static float icon_button_width_cai(const char* icon);   // ui_icon_button_cai
  // a line of the "..." menu: the icon and the name, the whole width; "lit": on (a toggle)
  static bool menu_item_cai(const char* icon, const std::string& name, bool lit = false, bool enabled = true, bool keep_open = false);

private:
  std::vector<tool>               m_tools;
  std::unordered_set<std::string> m_narrow;
  std::size_t                     m_hidden{ 0 };
  float                           m_needed{ 0.0f };
};

} // namespace mx::ui
