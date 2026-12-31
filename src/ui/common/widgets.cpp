// =====================================================================================
// ui/common/widgets.cpp
// Developer: Snagar.Dev
//
// Role:
//   Reusable ImGui widgets and popups (see widgets.hpp). Ported from Shared Cockpit.
// =====================================================================================

#include "ui/common/widgets.hpp"

#include "core/activation/activation.hpp"
#include <utility>
#include <optional>
#include "ui/common/colors.hpp"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <cfloat>
#include <cmath>
#include <vector>

#include <IconsFontAwesome5.h>
#include <fmt/format.h>
#include <imgui_internal.h>   // PushItemFlag: a (?) marker works in a disabled block
#include <imgui_tooltip_ext.h> // build 54: ImGee TimedTooltip (libs/ImgWindow/contrib)

#include "core/log/log.hpp"
#include "ui/common/clipboard.hpp"
#include "ui/common/links.hpp"
#include "core/info.hpp"

namespace mx::ui
{

namespace {

const ImVec2 k_popup_button(150.0f, 36.0f);

// `base_color` made lighter (factor > 1) or darker (factor < 1).
ImVec4 shade_cai(const ImVec4& base_color, float factor)
{
    return ImVec4(std::min(base_color.x * factor, 1.0f), std::min(base_color.y * factor, 1.0f),
                  std::min(base_color.z * factor, 1.0f), base_color.w);
}

} // namespace

// Sets the body text size of the current ImGui context.
void theme::push_text_size_cai(int text_size)
{
    ImGui::PushFont(nullptr, body_font_size_cai(text_size));
}

void theme::pop_text_size_cai()
{
    ImGui::PopFont();
}

const char* theme::text_size_name_cai(int text_size)
{
    static const char* const k_names[] = { "Small (15 px)", "Normal (17 px)", "Large (19 px)", "Extra large (21 px)" };
    return (text_size >= 0 && text_size < k_text_size_count) ? k_names[text_size] : k_names[k_text_size_normal];
}

// A collapsing header in the button blue (ImGuiCol_Header is the green "chosen" colour).
bool ui_collapsing_header_cai(const char* label)
{
    ImGui::PushStyleColor(ImGuiCol_Header, theme::k_button_hover);
    const bool open = ImGui::CollapsingHeader(label);
    ImGui::PopStyleColor();
    return open;
}

// The text size choice for the settings screens. True when it changed.
bool ui_text_size_combo_cai(const char* id, int& text_size)
{
    bool changed = false;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 11.0f);
    if (ImGui::BeginCombo(id, theme::text_size_name_cai(text_size))) {
        for (int i = 0; i < theme::k_text_size_count; ++i) {
            const std::string item = std::string(i == text_size ? ICON_FA_CHECK "  " : "     ") + theme::text_size_name_cai(i);
            if (ImGui::Selectable(item.c_str(), i == text_size) && i != text_size) {
                text_size = i;
                changed   = true;
            }
        }
        ImGui::EndCombo();
    }
    return changed;
}

// ---- build 80: colour themes ------------------------------------------------------------
namespace
{
constexpr ImVec4 rgb_cai(unsigned int value, float alpha = 1.0f)
{
  return ImVec4(static_cast<float>((value >> 16) & 0xFFu) / 255.0f, static_cast<float>((value >> 8) & 0xFFu) / 255.0f,
                static_cast<float>(value & 0xFFu) / 255.0f, alpha);
}

theme::palette slate_palette_cai()
{
  return theme::palette{
    .panel_bg = { 0.725f, 0.737f, 0.800f, 1.0f }, .panel_bg_dark = { 0.650f, 0.663f, 0.733f, 1.0f },
    .popup_bg = { 0.850f, 0.860f, 0.910f, 1.0f }, .popup_window_bg = { 0.580f, 0.596f, 0.675f, 1.0f },
    .input_bg = { 0.960f, 0.960f, 0.980f, 1.0f }, .list_row_line = { 0.880f, 0.886f, 0.918f, 1.0f },
    .text = { 0.0f, 0.0f, 0.0f, 1.0f }, .status_bar_bg = { 0.925f, 0.935f, 0.965f, 0.94f },
    .text_dim = { 0.200f, 0.210f, 0.260f, 1.0f }, .text_on_warn = { 0.100f, 0.080f, 0.000f, 1.0f },
    .text_on_color = { 1.0f, 1.0f, 1.0f, 1.0f }, .help_text = { 0.0f, 0.0f, 0.0f, 1.0f },
    .button = { 0.247f, 0.498f, 0.851f, 1.0f }, .button_hover = { 0.337f, 0.596f, 0.937f, 1.0f },
    .button_active = { 0.180f, 0.400f, 0.741f, 1.0f }, .button_off = { 0.560f, 0.580f, 0.650f, 1.0f },
    .changed = { 0.851f, 0.451f, 0.051f, 1.0f }, .changed_text = { 0.702f, 0.361f, 0.000f, 1.0f },
    .saved = { 0.180f, 0.620f, 0.267f, 1.0f }, .hint_text = { 0.580f, 0.590f, 0.640f, 1.0f },
    .chosen = { 0.600f, 0.830f, 0.620f, 1.0f }, .saved_text = { 0.118f, 0.478f, 0.200f, 1.0f },
    .error = { 0.780f, 0.180f, 0.180f, 1.0f }, .error_text = { 0.650f, 0.080f, 0.080f, 1.0f },
    .warn_yellow = { 0.960f, 0.720f, 0.040f, 1.0f }, .warn_text = { 0.600f, 0.420f, 0.000f, 1.0f },
    .title_bar = rgb_cai(0x3b3f4e), .rail_bg = rgb_cai(0x2b3042), .rail_text = rgb_cai(0xd9ddea), .rail_active = rgb_cai(0x2f6fd0),
    .rail_active_text = rgb_cai(0xffffff), .rail_off = rgb_cai(0x6b7188),
    .bar_bg = rgb_cai(0x232838), .bar_text = rgb_cai(0xe8ebf3), .bar_dim = rgb_cai(0xc9d0e2), .bar_line = rgb_cai(0x2f6fd0), .bar_warn = rgb_cai(0xffcf8a),
    .card_bg = rgb_cai(0xeef0f6), .card_text = rgb_cai(0x1d2233), .banner_bg = rgb_cai(0x1f3f78), .banner_text = rgb_cai(0xffffff),
    .primary_tile = rgb_cai(0x1f7d38), .primary_tile_text = rgb_cai(0xffffff),   // build 90: a little darker (4.5:1)
    .deck_bg = rgb_cai(0xeef4fb), .deck_panel = rgb_cai(0xffffff), .deck_text = rgb_cai(0x14213a), .deck_dim = rgb_cai(0x3d4b63),   // build 88: light, sky
    .cat_helicopter = rgb_cai(0xc08a3e), .cat_ga = rgb_cai(0x5f9a52), .cat_jet = rgb_cai(0x3a9fb0), .cat_any = rgb_cai(0x7b7fc0), .cat_other = rgb_cai(0xc0706a),
    .row_chosen = rgb_cai(0x2f6fd0), .row_chosen_text = rgb_cai(0xffffff), .soft_button = rgb_cai(0xd5d8e4), .soft_button_text = rgb_cai(0x1d2233),
    .tile_bg = rgb_cai(0xf6f7fb), .tile_label = rgb_cai(0x454b60), .name_accent = rgb_cai(0x5c3300), .end_card_bg = rgb_cai(0xaeb2c5), .end_card_line = rgb_cai(0x8e93aa),
    .dark = false
  };
}

theme::palette banana_palette_cai()
{
  // build 90: warmer: a brown-mustard rail, cream panels, amber-brown buttons
  return theme::palette{
    .panel_bg = rgb_cai(0xf1e6cc), .panel_bg_dark = rgb_cai(0xe2d2a8), .popup_bg = rgb_cai(0xf8f0dc), .popup_window_bg = rgb_cai(0xe8d8ad),
    .input_bg = rgb_cai(0xfffaf0), .list_row_line = rgb_cai(0xeadcb8), .text = rgb_cai(0x2e2612), .status_bar_bg = rgb_cai(0xfffaf0, 0.94f),
    .text_dim = rgb_cai(0x5e5232), .text_on_warn = rgb_cai(0x1a1400), .text_on_color = rgb_cai(0xffffff), .help_text = rgb_cai(0x2e2612),
    .button = rgb_cai(0x9a5f24), .button_hover = rgb_cai(0xb07232), .button_active = rgb_cai(0x804c1a), .button_off = rgb_cai(0xc2b086),
    .changed = rgb_cai(0xd9730d), .changed_text = rgb_cai(0x8a4b00), .saved = rgb_cai(0x2f8a45), .hint_text = rgb_cai(0x8c8160),
    .chosen = rgb_cai(0xd8e6b8), .saved_text = rgb_cai(0x1f6a32), .error = rgb_cai(0xb3261e), .error_text = rgb_cai(0x8f1d17),
    .warn_yellow = rgb_cai(0xf2c230), .warn_text = rgb_cai(0x7a5600),
    .title_bar = rgb_cai(0x5a4520), .rail_bg = rgb_cai(0x8a6a2f), .rail_text = rgb_cai(0xfff4dc), .rail_active = rgb_cai(0xd9a441),
    .rail_active_text = rgb_cai(0x2e2612), .rail_off = rgb_cai(0xd9c79c),
    .bar_bg = rgb_cai(0x3d3218), .bar_text = rgb_cai(0xfff6d8), .bar_dim = rgb_cai(0xf0e2b4), .bar_line = rgb_cai(0xd9a441), .bar_warn = rgb_cai(0xffd27a),
    .card_bg = rgb_cai(0xfffaf0), .card_text = rgb_cai(0x2e2612), .banner_bg = rgb_cai(0x9a5f24), .banner_text = rgb_cai(0xffffff),
    .primary_tile = rgb_cai(0xf2c230), .primary_tile_text = rgb_cai(0x2e2612),
    .deck_bg = rgb_cai(0xfdf5e2), .deck_panel = rgb_cai(0xffffff), .deck_text = rgb_cai(0x2e2612), .deck_dim = rgb_cai(0x5a4e2e),
    .cat_helicopter = rgb_cai(0xb98a4a), .cat_ga = rgb_cai(0x7d9a5e), .cat_jet = rgb_cai(0x4fa3a0), .cat_any = rgb_cai(0x8a7fb5), .cat_other = rgb_cai(0xc07a62),
    .row_chosen = rgb_cai(0x9a5f24), .row_chosen_text = rgb_cai(0xffffff), .soft_button = rgb_cai(0xe8dcbc), .soft_button_text = rgb_cai(0x2e2612),
    .tile_bg = rgb_cai(0xfffaf0), .tile_label = rgb_cai(0x5e5232), .name_accent = rgb_cai(0x734100), .end_card_bg = rgb_cai(0xe3d3a8), .end_card_line = rgb_cai(0xc9b67f),
    .dark = false
  };
}

// build 90: D1-D3's colours: warm paper, white cards, deep teal, sand
theme::palette teal_sand_palette_cai()
{
  return theme::palette{
    .panel_bg = rgb_cai(0xf3f1ec), .panel_bg_dark = rgb_cai(0xe3dfd6), .popup_bg = rgb_cai(0xfaf8f4), .popup_window_bg = rgb_cai(0xece8df),
    .input_bg = rgb_cai(0xffffff), .list_row_line = rgb_cai(0xe3dfd6), .text = rgb_cai(0x1b1b1b), .status_bar_bg = rgb_cai(0xffffff, 0.94f),
    .text_dim = rgb_cai(0x4a4a4a), .text_on_warn = rgb_cai(0x1a1400), .text_on_color = rgb_cai(0xffffff), .help_text = rgb_cai(0x1b1b1b),
    .button = rgb_cai(0x0b7a75), .button_hover = rgb_cai(0x13918b), .button_active = rgb_cai(0x08625e), .button_off = rgb_cai(0xb9b2a3),
    .changed = rgb_cai(0xd9730d), .changed_text = rgb_cai(0x8a4b00), .saved = rgb_cai(0x2f8a45), .hint_text = rgb_cai(0x8c8476),
    .chosen = rgb_cai(0xbfe3df), .saved_text = rgb_cai(0x1f6a32), .error = rgb_cai(0xb3261e), .error_text = rgb_cai(0x8f1d17),
    .warn_yellow = rgb_cai(0xf2c230), .warn_text = rgb_cai(0x7a5600),
    .title_bar = rgb_cai(0x2b2d33), .rail_bg = rgb_cai(0x3b3a35), .rail_text = rgb_cai(0xefeae0), .rail_active = rgb_cai(0x0b7a75),
    .rail_active_text = rgb_cai(0xffffff), .rail_off = rgb_cai(0x8a857a),
    .bar_bg = rgb_cai(0x2b2d33), .bar_text = rgb_cai(0xf3f1ec), .bar_dim = rgb_cai(0xd6d0c4), .bar_line = rgb_cai(0x0b7a75), .bar_warn = rgb_cai(0xffcf8a),
    .card_bg = rgb_cai(0xffffff), .card_text = rgb_cai(0x1b1b1b), .banner_bg = rgb_cai(0x0b7a75), .banner_text = rgb_cai(0xffffff),
    .primary_tile = rgb_cai(0x0b7a75), .primary_tile_text = rgb_cai(0xffffff),
    .deck_bg = rgb_cai(0xf6f3ec), .deck_panel = rgb_cai(0xffffff), .deck_text = rgb_cai(0x1b1b1b), .deck_dim = rgb_cai(0x4a4a4a),
    .cat_helicopter = rgb_cai(0xc9a46b), .cat_ga = rgb_cai(0x8fb07a), .cat_jet = rgb_cai(0x7fd1cb), .cat_any = rgb_cai(0x8a8fbf), .cat_other = rgb_cai(0xc98a80),
    .row_chosen = rgb_cai(0x0b7a75), .row_chosen_text = rgb_cai(0xffffff), .soft_button = rgb_cai(0xe3dfd6), .soft_button_text = rgb_cai(0x1b1b1b),
    .tile_bg = rgb_cai(0xffffff), .tile_label = rgb_cai(0x5a5a5a), .name_accent = rgb_cai(0x8a4f00), .end_card_bg = rgb_cai(0xdde3e0), .end_card_line = rgb_cai(0xb9c6c1),
    .dark = false
  };
}

theme::palette night_palette_cai()
{
  return theme::palette{
    .panel_bg = rgb_cai(0x151925), .panel_bg_dark = rgb_cai(0x1f2433), .popup_bg = rgb_cai(0x20263a), .popup_window_bg = rgb_cai(0x262c40),
    .input_bg = rgb_cai(0x0f121b), .list_row_line = rgb_cai(0x262c40), .text = rgb_cai(0xe3e7f0), .status_bar_bg = rgb_cai(0x10131c, 0.94f),
    .text_dim = rgb_cai(0xa6adc2), .text_on_warn = rgb_cai(0x1a1400), .text_on_color = rgb_cai(0xffffff), .help_text = rgb_cai(0xe3e7f0),
    .button = rgb_cai(0x3a5fa8), .button_hover = rgb_cai(0x4a72c0), .button_active = rgb_cai(0x2d4c88), .button_off = rgb_cai(0x4a5168),
    .changed = rgb_cai(0xd9730d), .changed_text = rgb_cai(0xffb15c), .saved = rgb_cai(0x2f7d45), .hint_text = rgb_cai(0x6b7188),
    .chosen = rgb_cai(0x2f5a3a), .saved_text = rgb_cai(0x7fd39a), .error = rgb_cai(0xc0392b), .error_text = rgb_cai(0xff8a80),
    .warn_yellow = rgb_cai(0xf2c230), .warn_text = rgb_cai(0xffcf6a),
    .title_bar = rgb_cai(0x0b0d14), .rail_bg = rgb_cai(0x10131c), .rail_text = rgb_cai(0xc9cfdf), .rail_active = rgb_cai(0xc58a2a),
    .rail_active_text = rgb_cai(0x10131c), .rail_off = rgb_cai(0x5b6175),
    .bar_bg = rgb_cai(0x0b0d14), .bar_text = rgb_cai(0xd9deea), .bar_dim = rgb_cai(0xaab1c4), .bar_line = rgb_cai(0xc58a2a), .bar_warn = rgb_cai(0xffcf8a),
    .card_bg = rgb_cai(0x20263a), .card_text = rgb_cai(0xe3e7f0), .banner_bg = rgb_cai(0x3a2f17), .banner_text = rgb_cai(0xfff3df),
    .primary_tile = rgb_cai(0x2f7d45), .primary_tile_text = rgb_cai(0xffffff),
    .deck_bg = rgb_cai(0x0f121b), .deck_panel = rgb_cai(0x1b2030), .deck_text = rgb_cai(0xe3e7f0), .deck_dim = rgb_cai(0xa6adc2),
    .cat_helicopter = rgb_cai(0xd6a45a), .cat_ga = rgb_cai(0x8cc47a), .cat_jet = rgb_cai(0x6cc6d6), .cat_any = rgb_cai(0xa0a5e0), .cat_other = rgb_cai(0xe0907f),
    .row_chosen = rgb_cai(0x3a5fa8), .row_chosen_text = rgb_cai(0xffffff), .soft_button = rgb_cai(0x2a3045), .soft_button_text = rgb_cai(0xe3e7f0),
    .tile_bg = rgb_cai(0x1b2030), .tile_label = rgb_cai(0xa6adc2), .name_accent = rgb_cai(0xffb84d), .end_card_bg = rgb_cai(0x262d42), .end_card_line = rgb_cai(0x3a4360),
    .dark = true
  };
}

theme::palette high_contrast_palette_cai()
{
  return theme::palette{
    .panel_bg = rgb_cai(0xffffff), .panel_bg_dark = rgb_cai(0xd0d0d0), .popup_bg = rgb_cai(0xf0f0f0), .popup_window_bg = rgb_cai(0xe0e0e0),
    .input_bg = rgb_cai(0xffffff), .list_row_line = rgb_cai(0xc0c0c0), .text = rgb_cai(0x000000), .status_bar_bg = rgb_cai(0xffffff),
    .text_dim = rgb_cai(0x222222), .text_on_warn = rgb_cai(0x000000), .text_on_color = rgb_cai(0xffffff), .help_text = rgb_cai(0x000000),
    .button = rgb_cai(0x0040c0), .button_hover = rgb_cai(0x0050e0), .button_active = rgb_cai(0x003090), .button_off = rgb_cai(0x707070),
    .changed = rgb_cai(0xb35000), .changed_text = rgb_cai(0x803800), .saved = rgb_cai(0x006b1f), .hint_text = rgb_cai(0x555555),
    .chosen = rgb_cai(0xa8e0b0), .saved_text = rgb_cai(0x00561a), .error = rgb_cai(0xb00000), .error_text = rgb_cai(0x900000),
    .warn_yellow = rgb_cai(0xffcc00), .warn_text = rgb_cai(0x6b4b00),
    .title_bar = rgb_cai(0x000000), .rail_bg = rgb_cai(0x000000), .rail_text = rgb_cai(0xffffff), .rail_active = rgb_cai(0x0040c0),
    .rail_active_text = rgb_cai(0xffffff), .rail_off = rgb_cai(0x9a9a9a),
    .bar_bg = rgb_cai(0x000000), .bar_text = rgb_cai(0xffffff), .bar_dim = rgb_cai(0xe0e0e0), .bar_line = rgb_cai(0xffcc00), .bar_warn = rgb_cai(0xffcc00),
    .card_bg = rgb_cai(0xf4f4f4), .card_text = rgb_cai(0x000000), .banner_bg = rgb_cai(0x0040c0), .banner_text = rgb_cai(0xffffff),
    .primary_tile = rgb_cai(0x006b1f), .primary_tile_text = rgb_cai(0xffffff),
    .deck_bg = rgb_cai(0xffffff), .deck_panel = rgb_cai(0xf0f0f0), .deck_text = rgb_cai(0x000000), .deck_dim = rgb_cai(0x222222),   // build 88: light
    .cat_helicopter = rgb_cai(0x8a5a00), .cat_ga = rgb_cai(0x1f6a1f), .cat_jet = rgb_cai(0x00607a), .cat_any = rgb_cai(0x3a3aa0), .cat_other = rgb_cai(0xa03020),
    .row_chosen = rgb_cai(0x0040c0), .row_chosen_text = rgb_cai(0xffffff), .soft_button = rgb_cai(0xe0e0e0), .soft_button_text = rgb_cai(0x000000),
    .tile_bg = rgb_cai(0xf4f4f4), .tile_label = rgb_cai(0x222222), .name_accent = rgb_cai(0x7a4200), .end_card_bg = rgb_cai(0xd9d9d9), .end_card_line = rgb_cai(0x222222),
    .dark = false
  };
}

std::string g_theme_key      = theme::k_default_theme;
int         g_theme_revision = 0;
} // namespace

theme::palette& theme::palette_cai()
{
  static palette current = slate_palette_cai();
  return current;
}

bool theme::set_theme_cai(const std::string& key)
{
  palette next;
  bool    known = true;
  if (key == "banana")
    next = banana_palette_cai();
  else if (key == "teal_sand")   // build 90
    next = teal_sand_palette_cai();
  else if (key == "night")
    next = night_palette_cai();
  else if (key == "high_contrast")
    next = high_contrast_palette_cai();
  else
  {
    known = key == "slate";
    next  = slate_palette_cai();
  }
  const std::string chosen = known ? key : std::string(k_default_theme);
  if (chosen == g_theme_key && g_theme_revision > 0)
    return known;
  palette_cai() = next;   // the k_ references see the new colours
  g_theme_key   = chosen;
  ++g_theme_revision;
  return known;
}

const std::string& theme::theme_key_cai()
{
  return g_theme_key;
}

int theme::theme_revision_cai()
{
  return g_theme_revision;
}

// build 80: the theme's colours in the current ImGui context (after apply_base_style_cai, and
// again when theme_revision_cai() changes)
void theme::apply_theme_colors_cai()
{
    ImGuiStyle& style = ImGui::GetStyle();
    const auto& pal   = palette_cai();
    if (pal.dark)
      ImGui::StyleColorsDark(&style);
    else
      ImGui::StyleColorsLight(&style);
    ImVec4* colors = style.Colors;
    colors[ImGuiCol_WindowBg]          = k_panel_bg;
    colors[ImGuiCol_ChildBg]           = ImVec4(0, 0, 0, 0);
    colors[ImGuiCol_PopupBg]           = k_popup_window_bg;   // build 45 fix1: darker than the window
    colors[ImGuiCol_Text]              = k_text;
    colors[ImGuiCol_TextDisabled]      = k_text_dim;
    colors[ImGuiCol_Button]            = k_button;
    colors[ImGuiCol_ButtonHovered]     = k_button_hover;
    colors[ImGuiCol_ButtonActive]      = k_button_active;
    colors[ImGuiCol_FrameBg]           = k_input_bg;
    colors[ImGuiCol_FrameBgHovered]    = pal.dark ? k_popup_bg : ImVec4(1, 1, 1, 1);
    colors[ImGuiCol_FrameBgActive]     = pal.dark ? k_popup_bg : ImVec4(1, 1, 1, 1);
    colors[ImGuiCol_Header]            = k_chosen;          // the chosen entry: green (the outline pushes blue for its selection)
    colors[ImGuiCol_HeaderHovered]     = k_button_hover;
    colors[ImGuiCol_HeaderActive]      = k_button;
    colors[ImGuiCol_CheckMark]         = pal.dark ? k_text : k_button;
    colors[ImGuiCol_Separator]         = k_panel_bg_dark;
    colors[ImGuiCol_Border]            = k_button_off;
    colors[ImGuiCol_ModalWindowDimBg]  = ImVec4(0, 0, 0, 0);   // ImgWindow draws the dimming itself
    colors[ImGuiCol_TitleBg]           = k_button;
    colors[ImGuiCol_TitleBgActive]     = k_button;
    colors[ImGuiCol_TitleBgCollapsed]  = k_button;
}

// Applies the plugin's style and the theme's colours to the current ImGui context.
void theme::apply_base_style_cai(int text_size)
{
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowPadding    = ImVec2(14.0f, 12.0f);
    style.ItemSpacing      = ImVec2(8.0f, 7.0f);
    style.FramePadding     = ImVec2(8.0f, 5.0f);
    style.FrameRounding    = 3.0f;
    style.PopupRounding    = 4.0f;
    style.ChildRounding    = 3.0f;
    style.WindowBorderSize = 0.0f;
    style.ChildBorderSize  = 1.0f;
    style.PopupBorderSize  = 2.0f;
    style.ScrollbarSize    = 12.0f;
    style.FontSizeBase     = body_font_size_cai(text_size);   // the first frame; then push_text_size_cai()
    apply_theme_colors_cai();
}

// The running version and build in small grey text.
void ui_version_line_cai()
{
    static const std::string text = mx::info::version_text_cai();
    ImGui::TextColored(theme::k_text_dim, "%s", text.c_str());

    // trace on (any category): a red chip, so it is not forgotten (fix2)
    if (mx::log::is_enabled_cai(mx::log::level::trace) && mx::log::trace_categories_cai() != 0)
    {
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.78f, 0.12f, 0.12f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.78f, 0.12f, 0.12f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.78f, 0.12f, 0.12f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
        ImGui::SmallButton("trace on");
        ImGui::PopStyleColor(4);
        if (ImGui::IsItemHovered())
            ui_tooltip_cai("Trace logging is on: it writes a lot and can slow the sim.\n"
                           "Set the log level back to info in Settings when you are done.");
    }
}

// A tooltip with the help font size, wrapped.
namespace
{
const char* text_or_empty_cai(const char* text)
{
    return text != nullptr ? text : "";
}
} // namespace

// build 54: timed, stationary tooltips (ImgWindow contrib: ImGee TimedTooltip). They wait until
// the mouse rests on the item, stay where they appear (beside it, kept inside the screen,
// flipped above near the bottom), and hide on their own after a while or on scroll / drag.
namespace
{
std::string g_tooltip_style = k_default_tooltip_style;
int         g_tooltip_seconds = k_tooltip_seconds[1];   // build 77: how long a tooltip stays

// build 78: tooltips are timed by the clock, not by frames. The extension's own time counted
// frames and cut 1-2 line tooltips to a quarter of the time (its "size skew"), so "8 s" was
// about 2 s. The extension now never hides on its own (max_display_cycles = -1); we hide it.
double steady_seconds_cai()
{
  using clock_type = std::chrono::steady_clock;
  static const auto start = clock_type::now();
  return std::chrono::duration<double>(clock_type::now() - start).count();
}
ui_clock_fn g_ui_clock = &steady_seconds_cai;

struct tooltip_timer
{
  ImGuiContext* context{ nullptr };
  ImGuiID       id{ 0 };
  int           last_frame{ -10 };
  double        shown_at{ -1.0 };   // < 0: not shown yet
  ImVec2        mouse{ 0.0f, 0.0f };
  bool          expired{ false };   // hidden until the mouse leaves the item
};
tooltip_timer g_tooltip_timer;

ImGui::TimedTooltip::TooltipConfig& tooltip_config_cai()
{
  static ImGui::TimedTooltip::TooltipConfig cfg;
  static std::string                        built_for;
  static float                              built_size = 0.0f;
  static int                                built_frames = -2;
  const float                               size       = theme::help_font_size_cai();
  const int frames = -1;   // build 78: never hides on its own; timed by the clock (show_timed_tooltip_cai)
  if (built_for == g_tooltip_style && built_size == size && built_frames == frames)
    return cfg;
  built_for          = g_tooltip_style;
  built_size         = size;
  built_frames       = frames;
  cfg                = ImGui::TimedTooltip::TooltipConfig{};
  cfg.hover_delay_cycles = k_tooltip_delay_frames;
  cfg.max_display_cycles = frames;
  cfg.default_wrap_width = k_tooltip_wrap_px;
  cfg.font_scale         = size / 14.0f;   // the help text size (14 = the extension's base)
  if (g_tooltip_style == "blue")
  {
    cfg.bg_color     = ImVec4(0.08f, 0.20f, 0.45f, 0.97f);
    cfg.border_color = ImVec4(0.35f, 0.55f, 0.90f, 1.0f);
    cfg.text_color   = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
  }
  else if (g_tooltip_style == "note")
  {
    cfg.bg_color     = ImVec4(1.0f, 0.95f, 0.6f, 1.0f);
    cfg.border_color = ImVec4(0.8f, 0.75f, 0.4f, 1.0f);
    cfg.text_color   = ImVec4(0.0f, 0.0f, 0.0f, 1.0f);
  }
  else   // "yellow_black" (default): yellow text on black
  {
    cfg.bg_color     = ImVec4(0.06f, 0.06f, 0.07f, 0.96f);
    cfg.border_color = ImVec4(0.55f, 0.48f, 0.10f, 1.0f);
    cfg.text_color   = ImVec4(1.0f, 0.86f, 0.20f, 1.0f);
  }
  return cfg;
}

// one tooltip per item and text: an item with no id (plain text) or a map hover (the text
// changes) still gets its own delay
ImGuiID tooltip_id_cai(const char* text)
{
  const ImGuiID item = ImGui::GetItemID();
  return ImHashStr(text, 0, item != 0 ? item : ImGui::GetID("##tooltip"));
}
} // namespace

void set_tooltip_time_cai(const std::string& time_key)
{
  for (std::size_t index = 0; index < std::size(k_tooltip_time_keys); ++index)
    if (time_key == k_tooltip_time_keys[index])
    {
      g_tooltip_seconds = k_tooltip_seconds[index];
      return;
    }
  g_tooltip_seconds = k_tooltip_seconds[1];   // "normal"
}

void set_tooltip_style_cai(const std::string& style)
{
  g_tooltip_style = style.empty() ? std::string(k_default_tooltip_style) : style;
}

namespace
{
bool        g_ui_in_vr = false;
std::string g_sim_time_text;
} // namespace

void set_ui_in_vr_cai(bool in_vr)
{
  g_ui_in_vr = in_vr;
}

bool ui_in_vr_cai()
{
  return g_ui_in_vr;
}

namespace
{
ui_mouse_outside_fn g_ui_mouse_outside;
}

void set_ui_mouse_outside_cai(ui_mouse_outside_fn source)
{
  g_ui_mouse_outside = std::move(source);
}

std::optional<ImVec2> ui_mouse_anywhere_cai()
{
  const ImVec2 mouse_pos = ImGui::GetIO().MousePos;
  if (ImGui::IsMousePosValid(&mouse_pos))
    return mouse_pos;
  if (g_ui_mouse_outside)
    return g_ui_mouse_outside();
  return std::nullopt;
}

void set_sim_time_text_cai(std::string text)
{
  g_sim_time_text = std::move(text);
}

const std::string& sim_time_text_cai()
{
  return g_sim_time_text;
}

std::string os_time_text_cai()
{
  const std::time_t now = std::time(nullptr);
  std::tm           local{};
#ifdef _WIN32
  localtime_s(&local, &now);
#else
  localtime_r(&now, &local);
#endif
  return fmt::format("PC {:02}:{:02}", local.tm_hour, local.tm_min);
}

std::string sim_time_text_from_cai(const std::optional<mx::sim::sim_interface_cai::time_of_day>& time)
{
  if (!time)
    return {};
  auto lmbda_hh_mm = [](double seconds) {
    const int minutes = static_cast<int>(std::floor(seconds / 60.0)) % (24 * 60);
    return fmt::format("{:02}:{:02}", minutes / 60, minutes % 60);
  };
  return fmt::format("Sim {}L {}Z", lmbda_hh_mm(time->local_sec), lmbda_hh_mm(time->zulu_sec));
}

namespace
{
bool   g_clock_fps = false;   // 100 fix1
bool   g_clock_pc  = true;
bool   g_clock_sim = true;
float  g_fps_shown = 0.0f;    // updated every k_fps_refresh_sec (no flicker)
double g_fps_at    = -1.0e9;
constexpr double k_fps_refresh_sec = 0.5;
} // namespace

void set_clock_parts_cai(bool fps, bool pc_time, bool sim_time)
{
  g_clock_fps = fps;
  g_clock_pc  = pc_time;
  g_clock_sim = sim_time;
}

float ui_clock_text_cai(bool measure_only)
{
  // 100 fix1: "FPS 42  |  PC 21:52  |  Sim 10:16L 18:16Z", each part on or off
  std::string text;
  auto lmbda_add = [&text](const std::string& part) { text += (text.empty() ? "" : "  |  ") + part; };
  if (g_clock_fps)
  {
    const double now = ImGui::GetTime();
    if (now - g_fps_at >= k_fps_refresh_sec)
    {
      g_fps_shown = ImGui::GetIO().Framerate;   // ImGui's average; one ImGui frame per X-Plane frame
      g_fps_at    = now;
    }
    lmbda_add(fmt::format("FPS {:.0f}", g_fps_shown));
  }
  if (g_clock_pc)
    lmbda_add(os_time_text_cai());
  if (g_clock_sim && !g_sim_time_text.empty())
    lmbda_add(g_sim_time_text);
  if (text.empty())
    return 0.0f;
  const float width = ImGui::CalcTextSize(text.c_str()).x;
  if (!measure_only)
  {
    ImGui::TextColored(theme::k_text_dim, "%s", text.c_str());
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("FPS: X-Plane's frame rate (frames per second).\nPC: the computer's local time.\n"
                     "Sim: X-Plane's local time at the plane (L) and UTC (Z).\nSettings > Appearance: what is shown here.");
  }
  return width;
}

double ui_clock_now_cai()
{
  return g_ui_clock();
}

void set_ui_clock_cai(ui_clock_fn clock)
{
  g_ui_clock = clock != nullptr ? clock : &steady_seconds_cai;
}

namespace
{
// build 78: shows the tooltip and hides it after g_tooltip_seconds of the clock. Moving the mouse
// on the item starts the time again (as before); once hidden it stays hidden until the mouse
// leaves the item.
void show_timed_tooltip_cai(const char* text, const ImGui::TimedTooltip::TooltipConfig& config)
{
  ImGuiContext* context = ImGui::GetCurrentContext();
  const ImGuiID id      = tooltip_id_cai(text);
  const int     frame   = ImGui::GetFrameCount();
  const ImVec2  mouse   = ImGui::GetMousePos();
  auto&         timer   = g_tooltip_timer;
  if (timer.context != context || timer.id != id || timer.last_frame < frame - 1)
    timer = tooltip_timer{ context, id, frame, -1.0, mouse, false };
  timer.last_frame = frame;
  if (timer.expired)
    return;
  const bool shown = ImGui::TimedTooltip::TextProxy(id, true, &config, "%s", text);
  if (!shown)
    return;
  const double now = g_ui_clock();
  if (timer.shown_at < 0.0 || std::abs(mouse.x - timer.mouse.x) > 1.0f || std::abs(mouse.y - timer.mouse.y) > 1.0f)
  {
    timer.shown_at = now;
    timer.mouse    = mouse;
  }
  if (now - timer.shown_at > static_cast<double>(g_tooltip_seconds))
  {
    timer.expired = true;
    ImGui::TimedTooltip::ClearActiveTooltip();
  }
}
} // namespace

void ui_tooltip_cai(const char* text)
{
  // callers ask IsItemHovered() first: the item is hovered when this runs
  show_timed_tooltip_cai(text_or_empty_cai(text), tooltip_config_cai());
}

void ui_tooltip_now_cai(const char* text)
{
  // build 54: at once (no delay), for a map hover that already waited
  auto cfg               = tooltip_config_cai();
  cfg.hover_delay_cycles = 6;
  show_timed_tooltip_cai(text_or_empty_cai(text), cfg);
}

// Disabled "(?)" marker; hovering it shows `desc`.
void ui_help_marker_cai(const char* desc)
{
    if (desc == nullptr || *desc == '\0')      // no help text: no marker (PushID(nullptr) would crash)
        return;
    const float wrap = std::max(ImGui::GetFontSize() * 10.0f,
                                std::min(ImGui::GetFontSize() * 35.0f,
                                         ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x * 4.0f));
    ImGui::PushID(desc);
    // Help stays readable in a read-only (disabled) block.
    const bool disabled = (ImGui::GetCurrentContext()->CurrentItemFlags & ImGuiItemFlags_Disabled) != 0;
    if (disabled) {
        ImGui::PushItemFlag(ImGuiItemFlags_Disabled, false);
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 1.0f);
    }
    ImGui::TextDisabled("(?)");
    // Hover shows it; a click keeps it open (VR pointers do not hover well).
    if (ImGui::IsItemClicked())
        ImGui::OpenPopup("##help");
    if (ImGui::IsItemHovered() && !ImGui::IsPopupOpen("##help"))
        ui_tooltip_cai(desc);   // build 54: timed, stationary
    if (ImGui::BeginPopup("##help")) {
        ImGui::PushStyleColor(ImGuiCol_Text, theme::k_help_text);
        ImGui::PushFont(nullptr, theme::help_font_size_cai());
        ImGui::PushTextWrapPos(wrap);
        ImGui::TextUnformatted(desc);
        ImGui::PopTextWrapPos();
        ImGui::PopFont();
        ImGui::PopStyleColor();
        ImGui::EndPopup();
    }
    if (disabled) {
        ImGui::PopStyleVar();
        ImGui::PopItemFlag();
    }
    ImGui::PopID();
}

// A SeparatorText with a (?) after its title: the line starts after the marker.
// "help" may be nullptr or empty: no marker, the line starts after the title.
void ui_separator_help_cai(const char* title, const char* help, bool bold)
{
    const ImGuiStyle& style = ImGui::GetStyle();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImU32 line_color = ImGui::GetColorU32(ImGuiCol_Separator);
    const float line_y = ImGui::GetCursorScreenPos().y + ImGui::GetTextLineHeight() * 0.5f;
    const float left = ImGui::GetCursorScreenPos().x;
    const float lead = style.SeparatorTextPadding.x;          // the short line before the title, like SeparatorText
    draw->AddLine(ImVec2(left, line_y), ImVec2(left + lead - 6.0f, line_y), line_color, style.SeparatorTextBorderSize);
    ImGui::SetCursorScreenPos(ImVec2(left + lead, ImGui::GetCursorScreenPos().y));
    const bool has_help = help != nullptr && *help != '\0';
    // build 54: a title wider than the room (the (?) and the scrollbar too) ends with "...";
    // the whole title in its tooltip
    const float room = ImGui::GetContentRegionAvail().x - (has_help ? ImGui::CalcTextSize("(?)").x + 8.0f : 0.0f) - 2.0f;
    if (ImGui::CalcTextSize(title).x > room) {
        ui_text_ellipsis_cai(title, std::max(room, ImGui::GetFontSize() * 3.0f));
        if (ImGui::IsItemHovered())
            ui_tooltip_cai(title);
        bold = false;   // the ellipsis text is drawn once
    } else {
        ImGui::TextUnformatted(title);
    }
    if (bold) {                                   // no bold font loaded: the title again, 1 px to the right
        const ImVec2 at = ImGui::GetItemRectMin();
        draw->AddText(ImVec2(at.x + 1.0f, at.y), ImGui::GetColorU32(ImGuiCol_Text), title);
        if (has_help)
            ImGui::SameLine(0.0f, 7.0f);
    } else if (has_help) {
        ImGui::SameLine(0.0f, 6.0f);
    }
    if (has_help)
        ui_help_marker_cai(help);
    const float from = ImGui::GetItemRectMax().x + 6.0f;
    const float to = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
    if (to > from)
        draw->AddLine(ImVec2(from, line_y), ImVec2(to, line_y), line_color, style.SeparatorTextBorderSize);
}

// A small square icon button, vertically centred on the row.
float ui_icon_button_width_cai(const char* icon)
{
    const float side = ImGui::GetFontSize() + 8.0f;
    return std::max(side, ImGui::CalcTextSize(icon).x + 8.0f);
}

bool ui_icon_button_cai(const char* id, const char* icon, const ImVec4& color, bool lit, bool enabled)
{
    const float side = ImGui::GetFontSize() + 8.0f;
    const float w    = ui_icon_button_width_cai(icon);   // wider than square for two glyphs (build 34)
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float row_h = ImGui::GetFrameHeight();
    if (row_h > side)
        ImGui::SetCursorScreenPos(ImVec2(at.x, at.y + (row_h - side) * 0.5f));
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ImGui::BeginDisabled(!enabled);
    const bool pressed = ImGui::InvisibleButton(id, ImVec2(w, side));
    ImGui::EndDisabled();
    const bool hovered = enabled && ImGui::IsItemHovered();
    const bool held = enabled && ImGui::IsItemActive();
    ImVec4 bg = enabled ? color : theme::k_button_off;
    bg.w = held ? 1.0f : lit ? 1.0f : 0.0f;         // filled only while pressed, or lit
    ImDrawList* draw = ImGui::GetWindowDrawList();
    if (bg.w > 0.0f)
        draw->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + side), ImGui::GetColorU32(bg), 4.0f);
    if (hovered && !held)                           // pointed at: an outline only (never looks "on")
        draw->AddRect(pos, ImVec2(pos.x + w, pos.y + side), ImGui::GetColorU32(color), 4.0f, 0, 1.5f);
    const ImVec2 icon_size = ImGui::CalcTextSize(icon);
    ImVec4 icon_color = bg.w > 0.0f ? theme::k_text_on_color : theme::k_text;
    if (!enabled)
        icon_color.w *= k_disabled_icon_alpha;   // build 36: clearly off, not just a shade lighter
    draw->AddText(ImVec2(pos.x + (w - icon_size.x) * 0.5f, pos.y + (side - icon_size.y) * 0.5f),
                  ImGui::GetColorU32(icon_color), icon);
    return pressed;
}

// A small badge: the text on a rounded patch, vertically centred on the text line.
void ui_badge_cai(const char* text, const ImVec4& color, const ImVec4& text_color)
{
    const float scale = theme::k_badge_font_scale;
    ImFont* font = ImGui::GetFont();
    const float size = ImGui::GetFontSize() * scale;
    const ImVec2 text_size = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
    const ImVec2 pad(4.0f, 1.0f);
    const ImVec2 box(text_size.x + pad.x * 2.0f, text_size.y + pad.y * 2.0f);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float line_h = ImGui::GetTextLineHeight();
    const ImVec2 min(at.x, at.y + (line_h - box.y) * 0.5f);
    ImGui::Dummy(ImVec2(box.x, line_h));
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(min, ImVec2(min.x + box.x, min.y + box.y), ImGui::GetColorU32(color), box.y * 0.5f);
    draw->AddText(font, size, ImVec2(min.x + pad.x, min.y + pad.y), ImGui::GetColorU32(text_color), text);
}

// Cut to fit, with "..." (whole UTF-8 characters).
std::string ui_fit_text_cai(const std::string& text, float width)
{
    if (ImGui::CalcTextSize(text.c_str()).x <= width)
        return text;
    const float dots = ImGui::CalcTextSize("...").x;
    std::string out = text;
    while (!out.empty()) {
        do
            out.pop_back();
        while (!out.empty() && (static_cast<unsigned char>(out.back()) & 0xC0) == 0x80);   // a whole character
        if (!out.empty() && (static_cast<unsigned char>(out.back()) & 0x80))
            out.pop_back();                     // a lead byte left alone
        if (ImGui::CalcTextSize(out.c_str()).x + dots <= width)
            break;
    }
    return out + "...";
}

// 97 fix8: an "A" with a small pin over its top-right corner (one icon-sized button)
bool ui_pin_size_button_cai(const char* id, bool on)
{
    const float side = ImGui::GetFontSize() + 8.0f;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float row_h = ImGui::GetFrameHeight();
    if (row_h > side)
        ImGui::SetCursorScreenPos(ImVec2(at.x, at.y + (row_h - side) * 0.5f));
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const bool pressed = ImGui::InvisibleButton(id, ImVec2(side, side));
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 end(pos.x + side, pos.y + side);
    if (on)   // a light patch: "on", while the pin stays easy to see
    {
        ImVec4 patch = theme::k_saved;
        patch.w = 0.25f;
        draw->AddRectFilled(pos, end, ImGui::GetColorU32(patch), 4.0f);
    }
    if (hovered)
        draw->AddRect(pos, end, ImGui::GetColorU32(theme::k_button), 4.0f, 0, 1.5f);
    ImFont* font = ImGui::GetFont();
    const float fs = ImGui::GetFontSize();
    const ImU32 text = ImGui::GetColorU32(theme::k_text);
    // the "A": a little left and low, so the pin has its corner
    const ImVec2 a_size = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, "A");
    draw->AddText(font, fs, ImVec2(pos.x + (side - a_size.x) * 0.5f - fs * 0.15f, pos.y + (side - a_size.y) * 0.5f + fs * 0.1f), text, "A");
    // the pin, smaller, over the top-right corner
    const float pin_fs = fs * k_pin_size_glyph_scale;
    const ImVec2 pin_size = font->CalcTextSizeA(pin_fs, FLT_MAX, 0.0f, ICON_FA_THUMBTACK);
    draw->AddText(font, pin_fs, ImVec2(end.x - pin_size.x - 2.0f, pos.y + 2.0f), on ? ImGui::GetColorU32(theme::k_saved) : text, ICON_FA_THUMBTACK);
    return pressed;
}

// An on / off icon button: the state is a badge, not a colour. On: the icon with a green tick;
// off: the icon dimmed with a red cross. Pointed at: an outline. True when switched.
bool ui_icon_toggle_cai(const char* id, const char* icon, bool& on)
{
    const float side = ImGui::GetFontSize() + 8.0f;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float row_h = ImGui::GetFrameHeight();
    if (row_h > side)
        ImGui::SetCursorScreenPos(ImVec2(at.x, at.y + (row_h - side) * 0.5f));
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const bool pressed = ImGui::InvisibleButton(id, ImVec2(side, side));
    if (pressed)
        on = !on;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 end(pos.x + side, pos.y + side);
    if (ImGui::IsItemActive())
        draw->AddRectFilled(pos, end, ImGui::GetColorU32(theme::k_button_off), 4.0f);
    else if (ImGui::IsItemHovered())
        draw->AddRect(pos, end, ImGui::GetColorU32(theme::k_button), 4.0f, 0, 1.5f);
    const ImVec2 icon_size = ImGui::CalcTextSize(icon);
    draw->AddText(ImVec2(pos.x + (side - icon_size.x) * 0.5f - 2.0f, pos.y + (side - icon_size.y) * 0.5f - 1.0f),
                  ImGui::GetColorU32(on ? theme::k_text : theme::k_text_dim), icon);
    // The badge, lower right, on a round patch so it reads over the icon.
    const float badge = ImGui::GetFontSize() * 0.55f;
    const ImVec2 centre(end.x - badge * 0.55f, end.y - badge * 0.55f);
    draw->AddCircleFilled(centre, badge * 0.62f, ImGui::GetColorU32(ImGuiCol_WindowBg));
    const char* mark = on ? ICON_FA_CHECK : ICON_FA_TIMES;
    ImFont* font = ImGui::GetFont();
    const ImVec2 mark_size = font->CalcTextSizeA(badge, FLT_MAX, 0.0f, mark);
    draw->AddText(font, badge, ImVec2(centre.x - mark_size.x * 0.5f, centre.y - mark_size.y * 0.5f),
                  ImGui::GetColorU32(on ? theme::k_saved_text : theme::k_error_text), mark);
    return pressed;
}

// Button with its own background colour; grey and not clickable when disabled.
bool ui_color_button_cai(const char* label, const ImVec2& size, const ImVec4& color, bool enabled)
{
    ImGui::BeginDisabled(!enabled);
    ImGui::PushStyleColor(ImGuiCol_Button,        enabled ? color : theme::k_button_off);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, enabled ? shade_cai(color, 1.12f) : theme::k_button_off);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  enabled ? shade_cai(color, 0.85f) : theme::k_button_off);
    ImGui::PushStyleColor(ImGuiCol_Text, theme::k_text_on_color);
    const bool pressed = ImGui::Button(label, size);
    ImGui::PopStyleColor(4);
    ImGui::EndDisabled();
    return pressed && enabled;
}

// The standard blue button.
bool ui_button_cai(const char* label, const ImVec2& size, bool enabled)
{
    return ui_color_button_cai(label, size, theme::k_button, enabled);
}

// The Donate button: gold, a red heart; opens the Ko-fi / PayPal choice; a note for 3 s after.
void ui_donate_button_cai(const char* id, const ImVec2& size, bool small)
{
    static const ImVec4 k_gold      = {0.988f, 0.792f, 0.243f, 1.0f};
    static const ImVec4 k_gold_hover = {1.000f, 0.851f, 0.400f, 1.0f};
    static const ImVec4 k_gold_down  = {0.910f, 0.700f, 0.160f, 1.0f};
    static const ImVec4 k_ink       = {0.090f, 0.150f, 0.330f, 1.0f};
    ImGui::PushID(id);
    ImGuiStorage* storage = ImGui::GetStateStorage();
    const ImGuiID note_id = ImGui::GetID("##donateNote");
    ImGui::PushStyleColor(ImGuiCol_Button, k_gold);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, k_gold_hover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, k_gold_down);
    ImGui::PushStyleColor(ImGuiCol_Text, k_ink);
    if (small)
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 1.0f));
    const bool clicked = ImGui::Button(ICON_FA_HEART "  Donate##donate", size);
    // The heart in red, over the button's ink one.
    {
        const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
        const ImVec2 text_size = ImGui::CalcTextSize(ICON_FA_HEART "  Donate");
        const ImVec2 at(min.x + std::max(ImGui::GetStyle().FramePadding.x, (max.x - min.x - text_size.x) * 0.5f),
                        min.y + (max.y - min.y - text_size.y) * 0.5f);
        ImGui::GetWindowDrawList()->AddText(at, IM_COL32(214, 40, 57, 255), ICON_FA_HEART);
    }
    if (small)
        ImGui::PopStyleVar();
    ImGui::PopStyleColor(4);
    if (ImGui::IsItemHovered() && !ImGui::IsPopupOpen("##donateChoice"))
        ui_tooltip_cai("Mission-X is free. If you enjoy it, a donation helps.\n"
                          "Pick Ko-fi or PayPal; it opens in your web browser (on the desktop, outside VR).");
    if (clicked)
        ImGui::OpenPopup("##donateChoice");
    // The choice: Ko-fi or PayPal, under the button.
    ImGui::SetNextWindowPos(ImVec2(ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y + 2.0f), ImGuiCond_Appearing);
    if (ImGui::BeginPopup("##donateChoice")) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(ImVec4(0.839f, 0.157f, 0.224f, 1.0f), ICON_FA_HEART);
        ImGui::SameLine();
        ImGui::TextUnformatted("Thank you! Donate with:");
        const float side = ImGui::GetFrameHeight();
        ImGui::SameLine(std::max(ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + 16.0f,
                                 ImGui::GetWindowContentRegionMax().x - side));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, ImGui::GetStyle().FramePadding.y));
        if (ui_button_cai(ICON_FA_TIMES "##donateHide", ImVec2(side, side)))
            ImGui::CloseCurrentPopup();
        ImGui::PopStyleVar();
        ImGui::Separator();
        std::string url;
        if (ui_button_cai(ICON_FA_COFFEE "  Ko-fi", ImVec2(130.0f, 36.0f)))
            url = std::string(k_donate_kofi);
        if (ImGui::IsItemHovered())
            ui_tooltip_cai(k_donate_kofi.data());
        ImGui::SameLine();
        if (ui_button_cai(ICON_FA_CREDIT_CARD "  PayPal", ImVec2(130.0f, 36.0f)))
            url = std::string(k_donate_paypal);
        if (ImGui::IsItemHovered())
            ui_tooltip_cai("PayPal donation page (card or PayPal account)");
        // build 100: a donation also opens the Designer screens
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase - 1.0f);
        ImGui::TextColored(theme::k_text_dim, "For a Designer access code: e-mail the proof\nof your donation to %s.",
                           std::string(mx::activation::k_proof_email).c_str());
        ImGui::PopFont();

        if (!url.empty()) {
            const bool opened = open_url_cai(url);
            const bool copied = !opened && copy_cai(url);
            storage->SetFloat(note_id, static_cast<float>(ImGui::GetTime()));
            storage->SetInt(note_id + 1, opened ? 1 : copied ? 2 : 3);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    const float at = storage->GetFloat(note_id, -100.0f);
    if (ImGui::GetTime() - at < 3.0) {
        const int what = storage->GetInt(note_id + 1, 0);
        const char* note = what == 1 ? "Opened in your browser - thank you!"
                         : what == 2 ? "No browser here: the link is copied"
                                     : "Could not open the browser";
        ui_tooltip_cai(note);
    }
    ImGui::PopID();
}

// Coloured strip with wrapped text (status line).
void ui_status_strip_cai(const std::string& text, const ImVec4& bg, const ImVec4& text_color, float width, float height)
{
    const ImVec2 pos   = ImGui::GetCursorScreenPos();
    const float  w     = width > 0.0f ? width : ImGui::GetContentRegionAvail().x;
    const float  padX  = ImGui::GetStyle().FramePadding.x;
    const float  wrap  = w - 2.0f * padX;
    const ImVec2 tsize = ImGui::CalcTextSize(text.c_str(), nullptr, false, wrap);
    const float  h     = height > 0.0f ? height : tsize.y + 2.0f * (ImGui::GetStyle().FramePadding.y + 2.0f);
    ImGui::GetWindowDrawList()->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), ImGui::GetColorU32(bg),
                                              ImGui::GetStyle().FrameRounding);
    ImGui::SetCursorScreenPos(ImVec2(pos.x + padX, pos.y + (h - tsize.y) * 0.5f));
    ImGui::PushStyleColor(ImGuiCol_Text, text_color);
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wrap);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
    ImGui::SetCursorScreenPos(pos);
    ImGui::Dummy(ImVec2(w, h));
}

// Text centred in the remaining width.
void ui_centered_text_cai(const char* text)
{
    const float avail = ImGui::GetContentRegionAvail().x;
    const float text_w = ImGui::CalcTextSize(text).x;
    if (avail > text_w)
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (avail - text_w) * 0.5f);
    ImGui::TextUnformatted(text);
}

namespace
{
// build 46: the byte offsets where each UTF-8 character starts (a cut never splits an icon)
std::vector<std::size_t> utf8_starts_cai(const std::string& text)
{
    std::vector<std::size_t> starts;
    for (std::size_t i = 0; i < text.size(); ++i)
        if ((static_cast<unsigned char>(text[i]) & 0xC0) != 0x80)
            starts.push_back(i);
    return starts;
}

// a Font Awesome icon: U+E000..U+F8FF, 3 bytes starting with 0xEE / 0xEF
bool is_icon_at_cai(const std::string& text, std::size_t at)
{
    const auto c = static_cast<unsigned char>(text[at]);
    return (c == 0xEE || c == 0xEF) && at + 2 < text.size();
}
} // namespace

// `text` shortened in the middle to fit `max_width`, cut only between whole UTF-8 characters
// (build 46, FIXES D89). The start always keeps its leading icons and spaces plus
// k_ellipsis_min_chars characters, even when that is wider than max_width.
std::string ellipsis_middle_cai(const std::string& text, float max_width)
{
    if (ImGui::CalcTextSize(text.c_str()).x <= max_width)
        return text;
    const auto starts = utf8_starts_cai(text);
    const std::size_t n = starts.size();
    // the part that always stays: leading icons / spaces, then k_ellipsis_min_chars characters
    std::size_t lead = 0;
    while (lead < n && (is_icon_at_cai(text, starts[lead]) || text[starts[lead]] == ' '))
        ++lead;
    const std::size_t min_head = std::min(n, lead + k_ellipsis_min_chars);
    if (n <= min_head + 2)
        return text;   // too short to shorten usefully
    auto lmbda_byte = [&](std::size_t ch) { return ch < n ? starts[ch] : text.size(); };
    std::string shown = text.substr(0, lmbda_byte(min_head)) + "...";
    for (std::size_t keep = n - 1; keep > min_head; --keep)
    {
        // keep `keep` characters: 2/3 at the start (at least min_head), the rest at the end
        const std::size_t head = std::max(min_head, (keep * 2) / 3);
        const std::size_t tail = keep > head ? keep - head : 0;
        const std::string candidate = text.substr(0, lmbda_byte(head)) + "..." + text.substr(lmbda_byte(n - tail));
        if (ImGui::CalcTextSize(candidate.c_str()).x <= max_width)
            return candidate;
    }
    return shown;   // the minimum, even when wider than max_width
}

// One line of text no wider than `max_width` (but never shorter than the minimum above).
// build 46: a shortened text shows the whole text in a tooltip.
void ui_text_ellipsis_cai(const std::string& text, float max_width, const ImVec4* color)
{
    const std::string shown = ui_fit_text_cai(text, max_width);   // 108 fix8: names are cut at the end only
    if (color)
        ImGui::TextColored(*color, "%s", shown.c_str());
    else
        ImGui::TextUnformatted(shown.c_str());
    if (shown.size() != text.size() && ImGui::IsItemHovered())
        ui_tooltip_cai(text.c_str());
}

// Text wrapped at the window edge, optionally coloured.
void ui_wrapped_text_cai(const std::string& text, const ImVec4* color)
{
    if (color)
        ImGui::PushStyleColor(ImGuiCol_Text, *color);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopTextWrapPos();
    if (color)
        ImGui::PopStyleColor();
}

// A numbered step title with its badge and a separator.
void ui_step_title_cai(int number, const char* title, bool done, bool current, const char* help)
{
    const float  radius = ImGui::GetTextLineHeight() * 0.62f;
    const ImVec2 at     = ImGui::GetCursorScreenPos();
    const ImVec2 center(at.x + radius, at.y + ImGui::GetTextLineHeight() * 0.5f);
    const ImVec4& badge = done ? theme::k_saved : current ? theme::k_button : theme::k_text_dim;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddCircleFilled(center, radius, ImGui::ColorConvertFloat4ToU32(badge));
    const std::string mark = done ? std::string(ICON_FA_CHECK) : std::to_string(number);
    const ImVec2 mark_size = ImGui::CalcTextSize(mark.c_str());
    draw->AddText(ImVec2(center.x - mark_size.x * 0.5f, center.y - mark_size.y * 0.5f),
                  ImGui::ColorConvertFloat4ToU32(theme::k_text_on_color), mark.c_str());
    ImGui::Dummy(ImVec2(radius * 2.0f, ImGui::GetTextLineHeight()));
    ImGui::SameLine();
    ImGui::TextColored(current ? theme::k_button_active : done ? theme::k_text : theme::k_text_dim, "%s", title);
    if (help) {
        ImGui::SameLine();
        ui_help_marker_cai(help);
    }
    ImGui::Separator();
}

// Width that makes `count` items fill the rest of the line.
float ui_fill_width_cai(int count, float reserve)
{
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    return (ImGui::GetContentRegionAvail().x - reserve - spacing * static_cast<float>(count - 1)) /
           static_cast<float>(count);
}

// Width of a chip with `text`.
float chip_width_cai(const char* text)
{
    return ImGui::CalcTextSize(text).x + 14.0f;
}

// A small rounded label with a coloured background.
void ui_chip_cai(const char* text, const ImVec4& bg)
{
    const ImVec2 size(chip_width_cai(text), ImGui::GetTextLineHeight() + 2.0f);
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), ImGui::ColorConvertFloat4ToU32(bg), size.y * 0.5f);
    draw->AddText(ImVec2(pos.x + 7.0f, pos.y + 1.0f), ImGui::ColorConvertFloat4ToU32(theme::k_text_on_color), text);
    ImGui::Dummy(size);
}

// Three-state checkbox drawn by hand: blue tick = all, orange dash = some, white = none.
bool ui_tristate_box_cai(const char* id, tri_state state, bool locked)
{
    const float  side = ImGui::GetFrameHeight() - 4.0f;
    const ImVec2 pos  = ImGui::GetCursorScreenPos();
    ImGui::BeginDisabled(locked);
    const bool pressed = ImGui::InvisibleButton(id, ImVec2(side, side));
    const bool hovered = ImGui::IsItemHovered();
    ImGui::EndDisabled();

    const ImVec4 fill = locked ? theme::k_popup_bg
                      : state == tri_state::all  ? theme::k_button
                      : state == tri_state::some ? theme::k_changed
                                                : (hovered ? ImVec4(1, 1, 1, 1) : theme::k_input_bg);
    const ImVec4 edge = locked ? theme::k_button_off
                      : state == tri_state::none ? theme::k_text_dim
                                                : (state == tri_state::all ? theme::k_button_active : theme::k_changed_text);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 end(pos.x + side, pos.y + side);
    draw->AddRectFilled(pos, end, ImGui::ColorConvertFloat4ToU32(fill), 3.0f);
    draw->AddRect(pos, end, ImGui::ColorConvertFloat4ToU32(edge), 3.0f);
    const ImU32 white = ImGui::ColorConvertFloat4ToU32(theme::k_text_on_color);
    if (locked) {                                   // not available: a grey slash
        draw->AddLine(ImVec2(pos.x + side * 0.25f, pos.y + side * 0.75f), ImVec2(pos.x + side * 0.75f, pos.y + side * 0.25f),
                      ImGui::ColorConvertFloat4ToU32(theme::k_button_off), 2.0f);
    } else if (state == tri_state::all) {
        const float s = side;
        draw->AddLine(ImVec2(pos.x + s * 0.22f, pos.y + s * 0.52f), ImVec2(pos.x + s * 0.42f, pos.y + s * 0.72f), white, 2.2f);
        draw->AddLine(ImVec2(pos.x + s * 0.42f, pos.y + s * 0.72f), ImVec2(pos.x + s * 0.78f, pos.y + s * 0.28f), white, 2.2f);
    } else if (state == tri_state::some) {
        draw->AddLine(ImVec2(pos.x + side * 0.25f, pos.y + side * 0.5f), ImVec2(pos.x + side * 0.75f, pos.y + side * 0.5f),
                      white, 2.4f);
    }
    return pressed && !locked;
}

// Positions and sizes the next popup inside the current window.
void ui_popup_center_next_cai()
{
    const ImVec2 center(ImGui::GetWindowPos().x + ImGui::GetWindowWidth() * 0.5f,
                        ImGui::GetWindowPos().y + ImGui::GetWindowHeight() * 0.5f);
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(ImGui::GetWindowWidth() * 0.6f, 0.0f),
                                        ImVec2(ImGui::GetWindowWidth() - 30.0f, ImGui::GetWindowHeight() - 30.0f));
}

// "Are you sure" popup.
confirm_result ui_popup_confirm_cai(const char* id, const std::string& message, const char* yes_label,
                                    const char* no_label, bool danger)
{
    confirm_result result = confirm_result::none;
    ui_popup_center_next_cai();
    if (ImGui::BeginPopupModal(id, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::PushFont(nullptr, theme::help_font_size_cai());
        ui_wrapped_text_cai(message);
        ImGui::PopFont();
        ImGui::Spacing();
        if (ui_color_button_cai(yes_label, k_popup_button, danger ? theme::k_error : theme::k_button)) {
            result = confirm_result::yes;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ui_color_button_cai(no_label, k_popup_button, theme::k_button_off) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            result = confirm_result::no;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    return result;
}

// A message with a single Close button.
void ui_popup_message_cai(const char* id, const std::string& message, const char* close_label)
{
    ui_popup_center_next_cai();
    if (ImGui::BeginPopupModal(id, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::PushFont(nullptr, theme::help_font_size_cai());
        ui_wrapped_text_cai(message);
        ImGui::PopFont();
        ImGui::Spacing();
        if (ui_button_cai(close_label, k_popup_button))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

namespace
{
float g_top_right_reserve = 0.0f;   // see ui_top_right_reserve_cai()
} // namespace

float ui_top_right_reserve_cai()
{
  return g_top_right_reserve;
}

void set_top_right_reserve_cai(float width)
{
  g_top_right_reserve = width;
}

void ui_toolbar_divider_cai(float at_x)
{
  if (at_x >= 0.0f)
    ImGui::SameLine(at_x + k_toolbar_divider_gap);
  else
    ImGui::SameLine(0.0f, k_toolbar_divider_gap);
  const ImVec2 p0 = ImGui::GetCursorScreenPos();
  const float  h  = ImGui::GetFrameHeight();
  // the text colour at half strength: clear on the light panels
  ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(p0.x, p0.y + h * 0.12f), ImVec2(p0.x + k_toolbar_divider_thick, p0.y + h * 0.88f),
                                            ImGui::GetColorU32(ImGuiCol_Text, 0.5f));
  ImGui::Dummy(ImVec2(k_toolbar_divider_thick, h));
  ImGui::SameLine(0.0f, k_toolbar_divider_gap);
}

namespace
{
struct group_box_frame
{
  ImVec2 start;
};
std::vector<group_box_frame> g_group_boxes;   // nested boxes (UI thread only)
} // namespace

void ui_group_box_begin_cai()
{
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->ChannelsSplit(2);
  dl->ChannelsSetCurrent(1);   // the fields on top
  ImGui::Dummy(ImVec2(0.0f, 2.0f));
  g_group_boxes.push_back({ ImGui::GetCursorScreenPos() });
  ImGui::Indent(6.0f);
}

void ui_group_box_end_cai()
{
  ImGui::Unindent(6.0f);
  if (g_group_boxes.empty())
    return;
  const auto  box = g_group_boxes.back();
  g_group_boxes.pop_back();
  ImDrawList* dl  = ImGui::GetWindowDrawList();
  const float pad = 4.0f;
  const ImVec2 min(box.start.x - pad, box.start.y - pad);
  const ImVec2 max(ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x, ImGui::GetCursorScreenPos().y + pad - ImGui::GetStyle().ItemSpacing.y);
  dl->ChannelsSetCurrent(0);   // the box behind
  ImVec4 fill = theme::k_button;
  fill.w      = 0.08f;
  ImVec4 edge = theme::k_button;
  edge.w      = 0.55f;
  dl->AddRectFilled(min, max, ImGui::GetColorU32(fill), 5.0f);
  dl->AddRect(min, max, ImGui::GetColorU32(edge), 5.0f, 0, 1.0f);
  dl->AddRectFilled(min, ImVec2(min.x + 3.0f, max.y), ImGui::GetColorU32(edge), 5.0f, ImDrawFlags_RoundCornersLeft);
  dl->ChannelsMerge();
  ImGui::Dummy(ImVec2(0.0f, pad));
}

} // namespace mx::ui

namespace mx::ui
{

void ui_active_window_frame_cai(bool active)
{
  if (!active)
    return;
  // on the foreground list of this window's viewport: drawn over the content, not clipped
  const ImVec2 p0 = ImGui::GetWindowPos();
  const ImVec2 sz = ImGui::GetWindowSize();
  ImDrawList*  dl = ImGui::GetForegroundDrawList();
  dl->AddRect(ImVec2(p0.x + 1.0f, p0.y + 1.0f), ImVec2(p0.x + sz.x - 1.0f, p0.y + sz.y - 1.0f), color::u32_cai(color::darkorange), 4.0f,
              ImDrawFlags_None, 3.0f);
}

} // namespace mx::ui

namespace mx::ui
{

void ui_toolbar_separator_cai()
{
  // build 91: easier to see: 2 px in the dim text colour, a little more room either side
  const float  h  = ImGui::GetFrameHeight();
  const ImVec2 p  = ImGui::GetCursorScreenPos();
  const float  sp = ImGui::GetStyle().ItemSpacing.x;
  ImGui::Dummy(ImVec2(2.0f + sp, h));
  ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x + sp * 0.5f + 1.0f, p.y + 2.0f), ImVec2(p.x + sp * 0.5f + 1.0f, p.y + h - 2.0f),
                                      ImGui::GetColorU32(theme::k_text_dim), 2.0f);
  ImGui::SameLine();
}

namespace
{
std::optional<std::pair<ImVec2, ImVec2>> g_floating_area;   // 97 fix1: the map's drawing area (cards stay inside)
bool                                     g_floating_free{ false };   // 97 fix3: the next card is not limited
} // namespace

void set_floating_area_cai(ImVec2 min, ImVec2 max)
{
  g_floating_area = std::make_pair(min, max);
}

void clear_floating_area_cai()
{
  g_floating_area.reset();
}

void set_floating_free_cai(bool free)
{
  g_floating_free = free;
}

namespace
{
std::vector<bool> g_map_clip_pushed;   // 97 fix4
} // namespace

void ui_push_map_clip_cai()
{
  g_map_clip_pushed.push_back(g_floating_area.has_value());
  if (g_floating_area)
    ImGui::PushClipRect(g_floating_area->first, g_floating_area->second, true);
}

void ui_pop_map_clip_cai()
{
  if (g_map_clip_pushed.empty())
    return;
  if (g_map_clip_pushed.back())
    ImGui::PopClipRect();
  g_map_clip_pushed.pop_back();
}

bool ui_begin_floating_child_cai(const char* id, ImVec2 at, ImVec2 size, ImGuiChildFlags child_flags, ImGuiWindowFlags window_flags)
{
  // 97 fix1: inside the map's area (never over its tool row or status line): shrunk to fit, pushed in
  const bool free = g_floating_free;
  g_floating_free = false;   // one card only
  if (g_floating_area && !free)
  {
    const auto& [area_min, area_max] = *g_floating_area;
    size.x = std::min(size.x, std::max(1.0f, area_max.x - area_min.x));
    size.y = std::min(size.y, std::max(1.0f, area_max.y - area_min.y));
    at.x   = std::clamp(at.x, area_min.x, std::max(area_min.x, area_max.x - size.x));
    at.y   = std::clamp(at.y, area_min.y, std::max(area_min.y, area_max.y - size.y));
  }
  // the guard: overlaps the card exactly, takes no mouse, draws nothing
  ImGui::SetCursorScreenPos(at);
  ImGui::PushID(id);
  ImGui::BeginChild("##float_guard", size, ImGuiChildFlags_None,
                    ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings);
  ImGui::EndChild();
  ImGui::PopID();
  ImGui::SetCursorScreenPos(at);
  return ImGui::BeginChild(id, size, child_flags, window_flags);
}

// build 89 fix1: see widgets.hpp
bool ui_delete_button_cai(const std::string& key, std::string& armed_key, double& armed_at, const std::string& blocked_why)
{
  const bool  armed = armed_key == key && ui_clock_now_cai() - armed_at < k_delete_arm_sec;
  const std::string label = (armed ? std::string(ICON_FA_TRASH " Delete? click again") : std::string(ICON_FA_TRASH)) + "##delete_" + key;
  ImGui::BeginDisabled(!blocked_why.empty());
  const bool clicked = ui_color_button_cai(label.c_str(), ImVec2(0, 0), armed ? theme::k_error : theme::k_button_off);
  ImGui::EndDisabled();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(!blocked_why.empty() ? blocked_why.c_str() : armed ? "Click again to delete it" : "Delete this generated mission (click twice)");
  if (!clicked || !blocked_why.empty())
    return false;
  if (armed)
  {
    armed_key.clear();
    return true;
  }
  armed_key = key;
  armed_at  = ui_clock_now_cai();
  return false;
}

} // namespace mx::ui
