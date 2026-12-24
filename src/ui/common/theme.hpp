#pragma once
// =====================================================================================
// ui/common/theme.hpp
// Developer: Snagar.Dev
//
// Role:
//   Colours and their roles (ported from Shared Cockpit, so both plugins look alike):
//     orange = unsaved change / next thing to do, green = saved or done, red = error,
//     yellow = warning. State colours are always shown together with a symbol or text.
//
// Functions:
//   apply_base_style_cai() - applies the base style to the current ImGui context
//                            (once per window / context).
//   push_text_size_cai() / pop_text_size_cai() - the text size for one window's frame
//                            (Small 15, Normal 17, Large 19, Extra large 21 px).
//   body_font_size_cai(), help_font_size_cai(), layout_scale_cai() - text sizes.
//   text_size_name_cai()   - "Normal (17 px)" for the settings.
// =====================================================================================

#include <imgui.h>

namespace mx::ui::theme
{

// Panel and text
inline const ImVec4 k_panel_bg       = {0.725f, 0.737f, 0.800f, 1.0f};   // window background (grey-blue)
inline const ImVec4 k_panel_bg_dark   = {0.650f, 0.663f, 0.733f, 1.0f};   // headers, separators, neutral strips
inline const ImVec4 k_popup_bg       = {0.850f, 0.860f, 0.910f, 1.0f};   // group headers, locked fields
inline const ImVec4 k_popup_window_bg = {0.580f, 0.596f, 0.675f, 1.0f};  // build 45 fix1: popups, menus, tooltips: darker than the window
inline const ImVec4 k_input_bg       = {0.960f, 0.960f, 0.980f, 1.0f};   // inputs, list background
inline const ImVec4 k_list_row_line   = {0.880f, 0.886f, 0.918f, 1.0f};
inline const ImVec4 k_text          = {0.000f, 0.000f, 0.000f, 1.0f};
inline const ImVec4 k_status_bar_bg  = {0.925f, 0.935f, 0.965f, 0.94f};   // build 71: the map's status bar
inline const ImVec4 k_text_dim       = {0.200f, 0.210f, 0.260f, 1.0f};   // secondary / disabled text (dark enough to read)
inline const ImVec4 k_text_on_warn   = {0.100f, 0.080f, 0.000f, 1.0f};   // text on the yellow warning colour (white is hard to read)
inline const ImVec4 k_text_on_color   = {1.000f, 1.000f, 1.000f, 1.0f};
inline const ImVec4 k_help_text      = {0.000f, 0.000f, 0.000f, 1.0f};

// Buttons
inline const ImVec4 k_button        = {0.247f, 0.498f, 0.851f, 1.0f};
inline const ImVec4 k_button_hover   = {0.337f, 0.596f, 0.937f, 1.0f};
inline const ImVec4 k_button_active  = {0.180f, 0.400f, 0.741f, 1.0f};
inline const ImVec4 k_button_off     = {0.560f, 0.580f, 0.650f, 1.0f};

// States
inline const ImVec4 k_changed       = {0.851f, 0.451f, 0.051f, 1.0f};   // unsaved / next: backgrounds
inline const ImVec4 k_changed_text   = {0.702f, 0.361f, 0.000f, 1.0f};
inline const ImVec4 k_saved         = {0.180f, 0.620f, 0.267f, 1.0f};   // saved / done: backgrounds
inline const ImVec4 k_hint_text     = {0.580f, 0.590f, 0.640f, 1.0f};   // grey hint text in empty fields
inline const ImVec4 k_chosen        = {0.600f, 0.830f, 0.620f, 1.0f};   // the chosen entry in a list / drop-down (FIXES D28)
inline const ImVec4 k_saved_text     = {0.118f, 0.478f, 0.200f, 1.0f};
inline const ImVec4 k_error         = {0.780f, 0.180f, 0.180f, 1.0f};
inline const ImVec4 k_error_text     = {0.650f, 0.080f, 0.080f, 1.0f};
inline const ImVec4 k_warn_yellow  = {0.960f, 0.720f, 0.040f, 1.0f};   // the warning triangle
inline const ImVec4 k_warn_text    = {0.600f, 0.420f, 0.000f, 1.0f};   // warning text, dark enough to read

// Text sizes (UI_GUIDELINES 3). The settings' "text_size" picks one of k_text_sizes.
inline constexpr float k_text_sizes[]     = { 15.0f, 17.0f, 19.0f, 21.0f };   // Small, Normal, Large, Extra large
inline constexpr int   k_text_size_count  = 4;
inline constexpr int   k_text_size_normal = 1;
inline constexpr float k_body_font_size   = 17.0f;   // Normal: the size layouts are designed for (Noto Sans looks small: 17, not 16)
inline constexpr float k_help_font_extra  = 2.0f;    // help markers, tooltips, messages: body + 2
inline constexpr float k_badge_font_scale = 0.9f;    // badges: 90% of the body size

// The body text size for a "text_size" setting (0..3; other values = Normal).
inline float body_font_size_cai(int text_size)
{
  return (text_size >= 0 && text_size < k_text_size_count) ? k_text_sizes[text_size] : k_body_font_size;
}

// How much bigger than Normal the layout should be (1.0 for Normal). Windows multiply
// their default and minimum sizes by it.
inline float layout_scale_cai(int text_size)
{
  return body_font_size_cai(text_size) / k_body_font_size;
}

// "Normal (16 px)".
const char* text_size_name_cai(int text_size);

// The help / tooltip / message text size in the current ImGui context (body + 2).
inline float help_font_size_cai()
{
  return ImGui::GetStyle().FontSizeBase + k_help_font_extra;
}

// Applies the base style to the current ImGui context (once per window).
void apply_base_style_cai(int text_size = k_text_size_normal);

// The text size for one window's frame. Call push after NewFrame (before the window's
// Begin when the host makes it) and pop at the end. ImGui only takes a size change this
// way: writing style.FontSizeBase during a frame is undone by the next font change.
void push_text_size_cai(int text_size);
void pop_text_size_cai();

} // namespace mx::ui::theme
