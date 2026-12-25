#pragma once
// =====================================================================================
// ui/user/mission_cards.hpp
// Developer: Snagar.Dev
//
// Role (build 90, the D1-D3 look):
//   The parts the mission screens are made of, drawn with the theme's colours:
//     - picture_cache_cai: a mission's picture (pack/images/...), read in the background with
//       stb_image and shown as an ImGui image (the list's square crops it, the header fits it)
//     - draw_route_sketch_cai: the route from the start through each leg's target; a leg that
//       is hidden, or not made yet (a generated mission made leg by leg), is a grey "?" step,
//       so the sketch never shows more than the pilot may know
//     - ui_mission_row_cai: one row of the list: the category colour at its edge, a small
//       square (picture, else route, else the category's icon), the title and one line; a
//       light top edge and a dark bottom edge give it a raised look
//     - ui_fact_tile_cai: a fact tile (label above, value below); a long value opens below
//     - category_colour_cai / category_icon_cai: the category's colour and icon
// =====================================================================================

#include <filesystem>
#include <future>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <imgui.h>

#include "core/designer/mission_list.hpp"
#include "ui/common/gl_texture.hpp"

namespace mx::ui
{

inline constexpr int   k_picture_max_side = 2048;   // larger pictures are not shown (memory)
inline constexpr float k_row_square_em    = 3.0f;   // the list's square (x the font size)
inline constexpr float k_row_edge_px      = 5.0f;   // the category colour at the row's edge
inline constexpr float k_row_round_em     = 0.45f;
inline constexpr float k_sketch_dash_px   = 4.0f;

const ImVec4& category_colour_cai(mx::designer::mission_category category);
const char*   category_icon_cai(mx::designer::mission_category category);

// picture_cache_cai
// Role: the mission pictures, read in the background, uploaded on the main thread.
class picture_cache_cai
{
public:
  picture_cache_cai() = default;
  ~picture_cache_cai();
  picture_cache_cai(const picture_cache_cai&)            = delete;
  picture_cache_cai& operator=(const picture_cache_cai&) = delete;

  // The picture's texture, or nullptr while it is read (or when it cannot be read).
  const gl_texture_cai* get_cai(const std::filesystem::path& file);
  void                  clear_cai();

private:
  struct decoded
  {
    std::vector<std::uint8_t> rgba;
    int                       width{ 0 };
    int                       height{ 0 };
    std::string               error;
  };
  struct entry
  {
    std::future<decoded> loading;
    gl_texture_cai       texture;
    bool                 done{ false };
    bool                 failed{ false };
  };
  std::map<std::string, std::unique_ptr<entry>> m_entries;
};

// Draws the route in the box (min..max). numbered: leg numbers and target names (the header);
// else a plain line with dots (the list's square). True when there was a route to draw.
bool draw_route_sketch_cai(ImDrawList* draw, ImVec2 min, ImVec2 max, const mx::designer::mission_entry& entry, const ImVec4& colour,
                           bool numbered);

// Draws a picture to fill the box (cropped to its shape, rounded corners). False = no picture yet.
bool draw_picture_fill_cai(ImDrawList* draw, ImVec2 min, ImVec2 max, const gl_texture_cai* picture, float rounding);

// One row of the list. True when it was clicked. "picture" may be nullptr. "reserve_right":
// room kept at the right (for a delete button).
bool ui_mission_row_cai(const mx::designer::mission_entry& entry, bool chosen, const gl_texture_cai* picture, float reserve_right);

// A fact tile of the given width. "open": the long text shown in full below (the caller keeps
// it). True when the tile was clicked (to open or close it).
bool ui_fact_tile_cai(const char* id, const char* label, const std::string& value, float width, bool open);

// The small text under a row's title: "KCHA → Hospital · helicopter · 2 legs · easy".
std::string row_line_cai(const mx::designer::mission_entry& entry);

} // namespace mx::ui
