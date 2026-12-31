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
//   palette_cai(), set_theme_cai() - build 80: the colour themes (see below).
// =====================================================================================

#include <string>

#include <imgui.h>

namespace mx::ui::theme
{

// build 80: the colours come from a palette that can change while the plugin runs (the
// "theme" setting: slate, banana, teal_sand (build 90), night, high_contrast). The names below stay as they were:
// each is a reference into the current palette, so code that reads theme::k_button gets the
// chosen theme's colour. Windows re-apply their ImGui style when theme_revision_cai() changes.
struct palette
{
  // panel and text
  ImVec4 panel_bg, panel_bg_dark, popup_bg, popup_window_bg, input_bg, list_row_line;
  ImVec4 text, status_bar_bg, text_dim, text_on_warn, text_on_color, help_text;
  // buttons
  ImVec4 button, button_hover, button_active, button_off;
  // states
  ImVec4 changed, changed_text, saved, hint_text, chosen, saved_text, error, error_text, warn_yellow, warn_text;
  // build 80: the end user screens (rail, status bar, cards, the deck)
  ImVec4 title_bar, rail_bg, rail_text, rail_active, rail_active_text, rail_off;
  ImVec4 bar_bg, bar_text, bar_dim, bar_line, bar_warn;
  ImVec4 card_bg, card_text, banner_bg, banner_text, primary_tile, primary_tile_text;
  ImVec4 deck_bg, deck_panel, deck_text, deck_dim;
  // build 90: the mission screens (D1-D3): the category colours (row edges, filter dots, the
  // route squares; never text), the chosen row, the quiet button ("Move the plane"), the tiles
  ImVec4 cat_helicopter, cat_ga, cat_jet, cat_any, cat_other;
  ImVec4 row_chosen, row_chosen_text, soft_button, soft_button_text, tile_bg, tile_label;
  ImVec4 name_accent{ 0.639f, 0.373f, 0.0f, 1.0f };   // 108 fix8: names that should pop (the plan's airports): amber
  ImVec4 end_card_bg{ 0.867f, 0.890f, 0.878f, 1.0f };   // 108 fix10: the From / To / Alternate cards
  ImVec4 end_card_line{ 0.725f, 0.776f, 0.757f, 1.0f }; // 108 fix10: their border
  bool   dark{ false };   // ImGui's dark base style (scroll bars, sliders, ...)
  // 98 fix2: the instrument look (the nav bar and the maps' nav chip): the same in every built-in
  // theme (a custom theme may change them)
  ImVec4 instrument_bg{ 0.078f, 0.094f, 0.122f, 1.0f };      // near black
  ImVec4 instrument_label{ 0.604f, 0.643f, 0.710f, 1.0f };   // dim grey
  ImVec4 instrument_value{ 1.0f, 1.0f, 1.0f, 1.0f };
  ImVec4 instrument_warn{ 1.0f, 0.702f, 0.278f, 1.0f };      // amber
  ImVec4 instrument_line{ 0.122f, 0.620f, 0.561f, 1.0f };    // teal
};

inline constexpr const char* k_theme_keys[]   = { "slate", "banana", "teal_sand", "night", "high_contrast" };
inline constexpr const char* k_theme_labels[] = { "Slate (grey blue)", "Banana (honey, cream, brown)", "Teal and Sand", "Night", "High contrast" };
inline constexpr const char* k_default_theme  = "slate";

palette&    palette_cai();                          // the current palette
bool        set_theme_cai(const std::string& key);  // false = unknown key (the default is used)
const std::string& theme_key_cai();
int         theme_revision_cai();                    // goes up on each change

// Panel and text
inline const ImVec4& k_panel_bg        = palette_cai().panel_bg;          // window background
inline const ImVec4& k_panel_bg_dark   = palette_cai().panel_bg_dark;     // headers, separators, neutral strips
inline const ImVec4& k_name_accent     = palette_cai().name_accent;       // 108 fix8: amber names
inline const ImVec4& k_popup_bg        = palette_cai().popup_bg;          // group headers, locked fields
inline const ImVec4& k_popup_window_bg = palette_cai().popup_window_bg;   // popups, menus, tooltips
inline const ImVec4& k_input_bg        = palette_cai().input_bg;          // inputs, list background
inline const ImVec4& k_list_row_line   = palette_cai().list_row_line;
inline const ImVec4& k_text            = palette_cai().text;
inline const ImVec4& k_status_bar_bg   = palette_cai().status_bar_bg;     // the map's status bar
inline const ImVec4& k_text_dim        = palette_cai().text_dim;          // secondary text (dark enough to read)
inline const ImVec4& k_text_on_warn    = palette_cai().text_on_warn;      // text on the yellow warning colour
inline const ImVec4& k_text_on_color   = palette_cai().text_on_color;
inline const ImVec4& k_help_text       = palette_cai().help_text;

// Buttons
inline const ImVec4& k_button        = palette_cai().button;
inline const ImVec4& k_button_hover  = palette_cai().button_hover;
inline const ImVec4& k_button_active = palette_cai().button_active;
inline const ImVec4& k_button_off    = palette_cai().button_off;

// States
inline const ImVec4& k_changed      = palette_cai().changed;        // unsaved / next: backgrounds
inline const ImVec4& k_changed_text = palette_cai().changed_text;
inline const ImVec4& k_saved        = palette_cai().saved;          // saved / done: backgrounds
inline const ImVec4& k_hint_text    = palette_cai().hint_text;      // grey hint text in empty fields
inline const ImVec4& k_chosen       = palette_cai().chosen;         // the chosen entry in a list (FIXES D28)
inline const ImVec4& k_saved_text   = palette_cai().saved_text;
inline const ImVec4& k_error        = palette_cai().error;
inline const ImVec4& k_error_text   = palette_cai().error_text;
inline const ImVec4& k_warn_yellow  = palette_cai().warn_yellow;    // the warning triangle
inline const ImVec4& k_warn_text    = palette_cai().warn_text;      // warning text, dark enough to read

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
// build 80: only the colours (after a theme change; see theme_revision_cai())
void apply_theme_colors_cai();

// The text size for one window's frame. Call push after NewFrame (before the window's
// Begin when the host makes it) and pop at the end. ImGui only takes a size change this
// way: writing style.FontSizeBase during a frame is undone by the next font change.
void push_text_size_cai(int text_size);
void pop_text_size_cai();

} // namespace mx::ui::theme
