// =====================================================================================
// ui/common/fonts.cpp
// Developer: Snagar.Dev
//
// Role:
//   The font pointers and the built-in Font Awesome data (see fonts.hpp).
// =====================================================================================

#include "ui/common/fonts.hpp"

// Compressed Font Awesome 5 Solid TTF (fa_solid_900_compressed_data / _size).
#include "fa-solid-900.inc"

namespace mx::ui::fonts
{

ImFont* regular     = nullptr;
ImFont* bold        = nullptr;
ImFont* bold_italic = nullptr;
ImFont* icons       = nullptr;

namespace
{

// The icons listed in IconsFontAwesome5.h (must outlive the atlas).
const ImWchar k_fa_ranges[] = { ICON_MIN_FA, ICON_MAX_16_FA, 0 };

} // namespace

// The compressed Font Awesome data.
const void* fa_data_cai()
{
  return fa_solid_900_compressed_data;
}

// Its size in bytes.
int fa_size_cai()
{
  return static_cast<int>(fa_solid_900_compressed_size);
}

// The icons' glyph range.
const ImWchar* fa_ranges_cai()
{
  return k_fa_ranges;
}

} // namespace mx::ui::fonts
