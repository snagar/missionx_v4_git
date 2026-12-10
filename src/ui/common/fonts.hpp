#pragma once
// =====================================================================================
// ui/common/fonts.hpp
// Developer: Snagar.Dev
//
// Role:
//   The fonts shared by all windows (based on Shared Cockpit):
//     fonts::regular      Noto Sans Regular, with the Font Awesome icons merged in, so
//                         ICON_FA_* work inside any label ("ICON_FA_SAVE  Save").
//     fonts::bold         Noto Sans Bold (icons merged too). nullptr = use regular.
//     fonts::bold_italic  Noto Sans Bold Italic.        nullptr = use bold / regular.
//     fonts::icons        Font Awesome 5 Solid on its own, for icon-only drawing.
//   Fallback when a Noto Sans file is missing: X-Plane's DejaVu Sans, then ImGui's
//   built-in font (ASCII only).
//
// Functions:
//   load_fonts_cai()  - loads the fonts into any atlas with ImFontAtlas' Add* functions
//                       (ImFontAtlas in the test app, ImgFontAtlas in the plugin).
//   clear_fonts_cai() - forgets the font pointers (before the atlas is freed).
//   font_or_regular_cai() - a font, or regular when it is missing.
//
// Flow:
//   plugin: ui/common/xp_window -> initialize_xp_fonts_cai() -> load_fonts_cai(ImgFontAtlas)
//   test app: load_fonts_cai(*ImGui::GetIO().Fonts)
// =====================================================================================

#include <filesystem>
#include <string>
#include <system_error>

#include <IconsFontAwesome5.h>
#include <imgui.h>

#include "core/util/utf8_path.hpp"

namespace mx::ui::fonts
{

// The size fonts are loaded at. ImGui 1.92 draws them at any size; the size in use is
// style.FontSizeBase (theme::push_text_size_cai).
inline constexpr float k_font_size = 17.0f;   // the load size; the drawn size comes from theme::push_text_size_cai()

// Text fonts are drawn heavier (darker on the light panels); 1.0 = as the font file draws them.
inline constexpr float k_text_ink = 1.35f;

inline constexpr const char* k_regular_file     = "NotoSans-Regular.ttf";
inline constexpr const char* k_bold_file        = "NotoSans-Bold.ttf";
inline constexpr const char* k_bold_italic_file = "NotoSans-BoldItalic.ttf";
inline constexpr const char* k_fallback_file    = "DejaVuSans.ttf";   // in <X-Plane>/Resources/fonts/

extern ImFont* regular;
extern ImFont* bold;
extern ImFont* bold_italic;
extern ImFont* icons;

// The compressed Font Awesome 5 Solid font (built into the binary once).
const void* fa_data_cai();
int         fa_size_cai();

// The glyph range of the icons in IconsFontAwesome5.h.
const ImWchar* fa_ranges_cai();

// A font, or regular when it is missing.
inline ImFont* font_or_regular_cai(ImFont* f)
{
  return f != nullptr ? f : regular;
}

// Forgets the font pointers (call before the atlas is freed).
inline void clear_fonts_cai()
{
  regular = bold = bold_italic = icons = nullptr;
}

// Loads the fonts into "atlas" (ImFontAtlas or ImgFontAtlas: same Add* functions).
//   fonts_dir        - the plugin's fonts/ folder (Noto Sans)
//   fallback_dir     - <X-Plane>/Resources/fonts/ (DejaVu Sans); may be empty
// Returns a short report for the log, for example "regular=NotoSans-Regular.ttf bold=ok icons=ok".
template <class Atlas>
std::string load_fonts_cai(Atlas& atlas, const std::filesystem::path& fonts_dir, const std::filesystem::path& fallback_dir)
{
  clear_fonts_cai();
  std::string report;

  // step 1: a text font from a file, when the file is there
  auto lmbda_add_file = [&](const std::filesystem::path& file) -> ImFont* {
    std::error_code ec;
    if (file.empty() || !std::filesystem::exists(file, ec))
      return nullptr;
    ImFontConfig cfg;
    cfg.RasterizerMultiply = k_text_ink;   // darker, easier to read
    return atlas.AddFontFromFileTTF(mx::util::to_utf8_cai(file).c_str(), k_font_size, &cfg);
  };

  // step 2: the icons merged into the font added just before
  auto lmbda_merge_icons = [&]() {
    ImFontConfig merge;
    merge.MergeMode            = true;
    merge.PixelSnapH           = true;
    merge.GlyphMinAdvanceX     = k_font_size;
    merge.FontDataOwnedByAtlas = false;
    atlas.AddFontFromMemoryCompressedTTF(fa_data_cai(), fa_size_cai(), k_font_size, &merge, fa_ranges_cai());
  };

  // step 3: regular (Noto Sans -> DejaVu Sans -> ImGui default)
  regular = lmbda_add_file(fonts_dir / k_regular_file);
  report += regular ? std::string("regular=") + k_regular_file : std::string();
  if (regular == nullptr && !fallback_dir.empty())
  {
    regular = lmbda_add_file(fallback_dir / k_fallback_file);
    report += regular ? std::string("regular=") + k_fallback_file + " (fallback)" : std::string();
  }
  if (regular == nullptr)
  {
    regular = atlas.AddFontDefault();
    report += "regular=ImGui default (ASCII only)";
  }
  lmbda_merge_icons();

  // step 4: bold and bold italic (optional)
  bold = lmbda_add_file(fonts_dir / k_bold_file);
  if (bold != nullptr)
    lmbda_merge_icons();
  bold_italic = lmbda_add_file(fonts_dir / k_bold_italic_file);
  report += std::string(" bold=") + (bold ? "ok" : "missing") + " bold_italic=" + (bold_italic ? "ok" : "missing");

  // step 5: the icons on their own
  ImFontConfig cfg;
  cfg.PixelSnapH           = true;
  cfg.GlyphMinAdvanceX     = k_font_size;
  cfg.FontDataOwnedByAtlas = false;
  std::snprintf(cfg.Name, sizeof(cfg.Name), "fontawesome");
  icons = atlas.AddFontFromMemoryCompressedTTF(fa_data_cai(), fa_size_cai(), k_font_size, &cfg, fa_ranges_cai());
  report += std::string(" icons=") + (icons ? "ok" : "missing");
  return report;
}

} // namespace mx::ui::fonts
