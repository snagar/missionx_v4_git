#pragma once
// =====================================================================================
// ui/common/status_bar.hpp
// Developer: Snagar.Dev
//
// Role:
//   build 80: the end user's status bar at the bottom of the Mission-X window. It shows only
//   the lines there are (core/util/status_board): a running job (spinner, task, stage, time,
//   Cancel), the newest info line and the newest warning. With none, the idle text (when
//   given) takes one line. "Last messages" opens the last 50.
// =====================================================================================

#include <string>

#include <imgui.h>

#include "core/util/status_board.hpp"

namespace mx::ui
{

// build 91: "Last messages" has its own warm dark panel and bright warm text in every theme
// (the theme's colours on the bar's dark background were hard to read); each text colour is at
// least 7:1 on the background (tests/test_ui_shell.cpp)
inline const ImVec4 k_history_bg    = ImVec4(0x26 / 255.0f, 0x27 / 255.0f, 0x2b / 255.0f, 1.0f);   // warm charcoal
inline const ImVec4 k_history_time  = ImVec4(0xb9 / 255.0f, 0xb2 / 255.0f, 0xa3 / 255.0f, 1.0f);   // muted sand
inline const ImVec4 k_history_info  = ImVec4(0xf3 / 255.0f, 0xea / 255.0f, 0xd8 / 255.0f, 1.0f);   // warm off-white
inline const ImVec4 k_history_warn  = ImVec4(0xff / 255.0f, 0xcf / 255.0f, 0x6a / 255.0f, 1.0f);   // amber
inline const ImVec4 k_history_error = ImVec4(0xff / 255.0f, 0xa0 / 255.0f, 0x8e / 255.0f, 1.0f);   // coral

inline constexpr int k_status_bar_max_lines = 3;

// the bar's height for this view (0 when there is nothing to show and no idle text)
float status_bar_height_cai(const mx::util::status_view& view, bool has_idle_text);

// draws the bar at the cursor, the full width; Cancel calls the board
void ui_status_bar_cai(const mx::util::status_view& view, const std::string& idle_text, mx::util::status_board_cai& board);

} // namespace mx::ui
