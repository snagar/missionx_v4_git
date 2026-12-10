#pragma once
// =====================================================================================
// ui/common/severity_style.hpp
// Developer: Snagar.Dev
//
// Role:
//   How a check result looks (FIXES D33): ✖ red error, ⚠ yellow warning, ○ grey info
//   ("not filled in yet"). An item with no result shows a green ✔ (all required data is
//   there, no problems).
// =====================================================================================

#include <IconsFontAwesome5.h>
#include <imgui.h>

#include "core/mission/io/report.hpp"
#include "ui/common/theme.hpp"

namespace mx::ui
{

inline const char* severity_icon_cai(mx::mission::io::severity s)
{
  switch (s)
  {
    case mx::mission::io::severity::error:   return ICON_FA_TIMES_CIRCLE;
    case mx::mission::io::severity::warning: return ICON_FA_EXCLAMATION_TRIANGLE;
    default:                                 return ICON_FA_DOT_CIRCLE;
  }
}

inline ImVec4 severity_color_cai(mx::mission::io::severity s)
{
  switch (s)
  {
    case mx::mission::io::severity::error:   return theme::k_error_text;
    case mx::mission::io::severity::warning: return theme::k_warn_text;
    default:                                 return theme::k_text_dim;
  }
}

} // namespace mx::ui
