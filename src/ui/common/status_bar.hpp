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

#include "core/util/status_board.hpp"

namespace mx::ui
{

inline constexpr int k_status_bar_max_lines = 3;

// the bar's height for this view (0 when there is nothing to show and no idle text)
float status_bar_height_cai(const mx::util::status_view& view, bool has_idle_text);

// draws the bar at the cursor, the full width; Cancel calls the board
void ui_status_bar_cai(const mx::util::status_view& view, const std::string& idle_text, mx::util::status_board_cai& board);

} // namespace mx::ui
