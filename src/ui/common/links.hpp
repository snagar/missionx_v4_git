#pragma once
// =====================================================================================
// ui/common/links.hpp
// Developer: Snagar.Dev
//
// Role:
//   Opens a web page in the computer's browser (ported from Shared Cockpit), and the
//   donation links. Windows: ShellExecute. macOS: open. Linux: xdg-open.
// =====================================================================================

#include <string_view>

#include <string>

namespace mx::ui
{

inline constexpr std::string_view k_donate_paypal = "https://www.paypal.com/donate/?hosted_button_id=7PLEBGEGTQUXY";
inline constexpr std::string_view k_donate_kofi   = "https://ko-fi.com/snagardev";


// Opens `url` (http / https only) in the default browser; false when it could not be started.
bool open_url_cai(const std::string& url);

} // namespace mx::ui
