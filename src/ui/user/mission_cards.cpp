// =====================================================================================
// ui/user/mission_cards.cpp
// Developer: Snagar.Dev
// build 90: see mission_cards.hpp.
// =====================================================================================

#include "ui/user/mission_cards.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>

#include <IconsFontAwesome5.h>
#include <fmt/format.h>
#include <stb_image.h>

#include "core/log/log.hpp"
#include "core/util/utf8_path.hpp"
#include "ui/common/fonts.hpp"
#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"

namespace mx::ui
{

namespace md = mx::designer;

namespace
{

constexpr double k_pi              = 3.14159265358979323846;
constexpr float  k_square_tint     = 0.28f;   // the square's background: the category colour, this strong
constexpr float  k_bevel_light     = 0.55f;   // the raised look: a light top edge ...
constexpr float  k_bevel_dark      = 0.14f;   // ... and a darker bottom edge
constexpr float  k_unknown_alpha   = 0.55f;   // a "?" step
constexpr float  k_title_scale     = 1.08f;
constexpr float  k_line_scale      = 0.86f;
constexpr float  k_label_scale     = 0.78f;
constexpr float  k_badge_scale     = 0.78f;

ImU32 with_alpha_cai(ImVec4 colour, float alpha)
{
  colour.w *= alpha;
  return ImGui::GetColorU32(colour);
}

// the text cut to "width" with "..." at its end
std::string fit_text_cai(ImFont* font, float size, const std::string& text, float width)
{
  if (font->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str()).x <= width)
    return text;
  std::string cut = text;
  while (!cut.empty())
  {
    // drop one whole UTF-8 letter
    do
      cut.pop_back();
    while (!cut.empty() && (static_cast<unsigned char>(cut.back()) & 0xC0u) == 0x80u);
    if (!cut.empty())
      cut.pop_back();   // the letter's first byte (or one plain letter)
    if (font->CalcTextSizeA(size, FLT_MAX, 0.0f, (cut + "...").c_str()).x <= width)
      return cut + "...";
  }
  return "...";
}

void dashed_line_cai(ImDrawList* draw, ImVec2 from, ImVec2 to, ImU32 colour, float thickness)
{
  const float dx     = to.x - from.x;
  const float dy     = to.y - from.y;
  const float length = std::sqrt(dx * dx + dy * dy);
  if (length < 1.0f)
    return;
  const int pieces = std::max(1, static_cast<int>(length / (k_sketch_dash_px * 2.0f)));
  for (int piece = 0; piece < pieces; ++piece)
  {
    const float start = static_cast<float>(piece) / static_cast<float>(pieces);
    const float end   = start + 0.5f / static_cast<float>(pieces);
    draw->AddLine(ImVec2(from.x + dx * start, from.y + dy * start), ImVec2(from.x + dx * end, from.y + dy * end), colour, thickness);
  }
}

} // namespace

const ImVec4& category_colour_cai(md::mission_category category)
{
  const auto& colours = theme::palette_cai();
  switch (category)
  {
    case md::mission_category::helicopter: return colours.cat_helicopter;
    case md::mission_category::ga:         return colours.cat_ga;
    case md::mission_category::jet:        return colours.cat_jet;
    case md::mission_category::any:        return colours.cat_any;
    case md::mission_category::other:      return colours.cat_other;
  }
  return colours.cat_other;
}

const char* category_icon_cai(md::mission_category category)
{
  switch (category)
  {
    case md::mission_category::helicopter: return ICON_FA_HELICOPTER;
    case md::mission_category::ga:         return ICON_FA_PLANE;
    case md::mission_category::jet:        return ICON_FA_PLANE_DEPARTURE;
    case md::mission_category::any:        return ICON_FA_GLOBE;
    case md::mission_category::other:      return ICON_FA_MAP_MARKED_ALT;
  }
  return ICON_FA_MAP_MARKED_ALT;
}

// ---- pictures ----------------------------------------------------------------------------

picture_cache_cai::~picture_cache_cai()
{
  clear_cai();
}

void picture_cache_cai::clear_cai()
{
  for (auto& [key, item] : m_entries)
    if (item->loading.valid())
      item->loading.wait();
  m_entries.clear();
}

const gl_texture_cai* picture_cache_cai::get_cai(const std::filesystem::path& file)
{
  if (file.empty())
    return nullptr;
  const std::string key = mx::util::to_utf8_cai(file);
  auto              it  = m_entries.find(key);
  if (it == m_entries.end())
  {
    auto item     = std::make_unique<entry>();
    item->loading = std::async(std::launch::async, [file]() {
      decoded       out;
      std::ifstream input(file, std::ios::binary);
      const std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
      int  channels = 0;
      auto pixels   = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &out.width, &out.height, &channels, 4);
      if (pixels == nullptr)
      {
        out.error = stbi_failure_reason() != nullptr ? stbi_failure_reason() : "not a picture";
        return out;
      }
      if (out.width > k_picture_max_side || out.height > k_picture_max_side)
        out.error = fmt::format("too large ({} x {}, at most {})", out.width, out.height, k_picture_max_side);
      else
        out.rgba.assign(pixels, pixels + static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height) * 4u);
      stbi_image_free(pixels);
      return out;
    });
    it = m_entries.emplace(key, std::move(item)).first;
  }
  entry& found = *it->second;
  if (!found.done && found.loading.valid() && found.loading.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
  {
    decoded picture = found.loading.get();
    found.done      = true;
    if (picture.error.empty())
      found.texture.upload_cai(picture.rgba, picture.width, picture.height);
    else
    {
      found.failed = true;
      LOG_WARN("missions: the picture {} cannot be shown: {}", key, picture.error);
    }
  }
  return found.done && !found.failed && found.texture.valid_cai() ? &found.texture : nullptr;
}

bool draw_picture_fill_cai(ImDrawList* draw, ImVec2 min, ImVec2 max, const gl_texture_cai* picture, float rounding)
{
  if (picture == nullptr || !picture->valid_cai() || picture->width_cai() <= 0 || picture->height_cai() <= 0)
    return false;
  // crop to the box's shape (the middle of the picture)
  const float box_w   = max.x - min.x;
  const float box_h   = max.y - min.y;
  const float picture_ratio = static_cast<float>(picture->width_cai()) / static_cast<float>(picture->height_cai());
  const float box_ratio     = box_w / std::max(1.0f, box_h);
  ImVec2      uv_min(0.0f, 0.0f);
  ImVec2      uv_max(1.0f, 1.0f);
  if (picture_ratio > box_ratio)
  {
    const float part = box_ratio / picture_ratio;
    uv_min.x         = (1.0f - part) * 0.5f;
    uv_max.x         = uv_min.x + part;
  }
  else
  {
    const float part = picture_ratio / box_ratio;
    uv_min.y         = (1.0f - part) * 0.5f;
    uv_max.y         = uv_min.y + part;
  }
  draw->AddImageRounded(picture->id_cai(), min, max, uv_min, uv_max, IM_COL32_WHITE, rounding);
  return true;
}

// ---- the route sketch ----------------------------------------------------------------------

bool draw_route_sketch_cai(ImDrawList* draw, ImVec2 min, ImVec2 max, const md::mission_entry& entry, const ImVec4& colour, bool numbered)
{
  const auto& route = entry.route;
  const auto  known_count = std::count_if(route.begin(), route.end(), [](const md::route_point& point) { return point.known; });
  if (known_count == 0)
    return false;
  const float font     = ImGui::GetFontSize();
  const float pad      = numbered ? font * 1.6f : font * 0.35f;
  const int   steps    = static_cast<int>(route.size()) + entry.legs_to_come;   // the start and every leg
  const int   last_known_index = [&route]() {
    int index = 0;
    for (int at = 0; at < static_cast<int>(route.size()); ++at)
      if (route[static_cast<std::size_t>(at)].known)
        index = at;
    return index;
  }();
  const int   unknown_after = steps - 1 - last_known_index;   // "?" steps after the last known point
  // the known points use the left part; the "?" steps the rest
  const float total_w  = (max.x - min.x) - pad * 2.0f;
  const float known_w  = unknown_after > 0 ? total_w * std::max(0.45f, static_cast<float>(last_known_index) / static_cast<float>(std::max(1, steps - 1)))
                                           : total_w;
  const float area_h   = (max.y - min.y) - pad * 2.0f;

  // step 1: project the known points (east = x, north = up), one scale for both axes
  double mean_lat = 0.0;
  for (const auto& point : route)
    if (point.known)
      mean_lat += point.lat;
  mean_lat /= static_cast<double>(known_count);
  const double cos_lat = std::max(0.05, std::cos(mean_lat * k_pi / 180.0));
  double min_x = 1e9, max_x = -1e9, min_y = 1e9, max_y = -1e9;
  for (const auto& point : route)
    if (point.known)
    {
      const double x = point.lon * cos_lat;
      const double y = point.lat;
      min_x = std::min(min_x, x), max_x = std::max(max_x, x), min_y = std::min(min_y, y), max_y = std::max(max_y, y);
    }
  const double span  = std::max({ max_x - min_x, max_y - min_y, 1e-6 });
  const double scale = std::min(static_cast<double>(known_w) / std::max(1e-6, max_x - min_x == 0.0 ? span : max_x - min_x),
                                static_cast<double>(area_h) / std::max(1e-6, max_y - min_y == 0.0 ? span : max_y - min_y));
  const float  used_w = static_cast<float>((max_x - min_x) * scale);
  const float  used_h = static_cast<float>((max_y - min_y) * scale);
  const float  left   = min.x + pad + (known_count == 1 ? 0.0f : (known_w - used_w) * 0.5f);
  const float  top    = min.y + pad + (area_h - used_h) * 0.5f;
  std::vector<ImVec2> at(static_cast<std::size_t>(steps));
  std::vector<bool>   known(static_cast<std::size_t>(steps), false);
  for (std::size_t index = 0; index < route.size(); ++index)
    if (route[index].known)
    {
      at[index]    = ImVec2(left + static_cast<float>((route[index].lon * cos_lat - min_x) * scale),
                            top + static_cast<float>((max_y - route[index].lat) * scale));
      known[index] = true;
    }
  // step 2: a "?" between known points sits half-way; after the last known one they go on to the right
  const ImVec2 last_known = at[static_cast<std::size_t>(last_known_index)];
  const float  unknown_w  = unknown_after > 0 ? (max.x - pad - last_known.x) / static_cast<float>(unknown_after) : 0.0f;
  for (int index = 0; index < steps; ++index)
  {
    if (known[static_cast<std::size_t>(index)])
      continue;
    if (index > last_known_index)
    {
      const float  part = static_cast<float>(index - last_known_index);
      at[static_cast<std::size_t>(index)] = ImVec2(last_known.x + unknown_w * part, (min.y + max.y) * 0.5f);
    }
    else
    {
      int before = index - 1;
      while (before > 0 && !known[static_cast<std::size_t>(before)])
        --before;
      int after = index + 1;
      while (after < last_known_index && !known[static_cast<std::size_t>(after)])
        ++after;
      const ImVec2 from = at[static_cast<std::size_t>(before)];
      const ImVec2 to   = at[static_cast<std::size_t>(after)];
      at[static_cast<std::size_t>(index)] = ImVec2((from.x + to.x) * 0.5f, (from.y + to.y) * 0.5f - font * 0.6f);
    }
  }

  // step 3: the lines, then the points on top
  const ImU32 line_colour    = ImGui::GetColorU32(colour);
  const ImU32 unknown_colour = with_alpha_cai(colour, k_unknown_alpha);
  const float thickness      = numbered ? 2.0f : 1.6f;
  for (int index = 1; index < steps; ++index)
  {
    const bool sure = known[static_cast<std::size_t>(index)] && known[static_cast<std::size_t>(index - 1)];
    dashed_line_cai(draw, at[static_cast<std::size_t>(index - 1)], at[static_cast<std::size_t>(index)], sure ? line_colour : unknown_colour, thickness);
  }
  const float radius = numbered ? font * 0.62f : font * 0.16f;
  ImFont*     font_used = ImGui::GetFont();
  for (int index = 0; index < steps; ++index)
  {
    const ImVec2 point = at[static_cast<std::size_t>(index)];
    const bool   sure  = known[static_cast<std::size_t>(index)];
    if (index == 0)
      draw->AddCircleFilled(point, numbered ? radius * 0.75f : radius * 1.3f, ImGui::GetColorU32(theme::k_button));
    else if (!numbered)
      draw->AddCircleFilled(point, radius, sure ? line_colour : unknown_colour);
    else
    {
      draw->AddCircleFilled(point, radius, sure ? line_colour : with_alpha_cai(theme::k_text_dim, 0.25f));
      const std::string mark = sure ? std::to_string(index) : std::string("?");
      const float       size = font * k_label_scale;
      const ImVec2      dim  = font_used->CalcTextSizeA(size, FLT_MAX, 0.0f, mark.c_str());
      draw->AddText(font_used, size, ImVec2(point.x - dim.x * 0.5f, point.y - dim.y * 0.5f), ImGui::GetColorU32(sure ? theme::k_text_on_color : theme::k_text),
                    mark.c_str());
    }
    if (numbered)
    {
      // the name under the point (the start's ICAO, the leg's target), cut to the room there is
      const std::string label = index < static_cast<int>(route.size()) ? route[static_cast<std::size_t>(index)].label : std::string{};
      if (!label.empty() && sure)
      {
        const float       size = font * k_label_scale;
        const std::string text = fit_text_cai(font_used, size, label, font * 9.0f);
        const ImVec2      dim  = font_used->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str());
        const float       x    = std::clamp(point.x - dim.x * 0.5f, min.x + 2.0f, max.x - dim.x - 2.0f);
        draw->AddText(font_used, size, ImVec2(x, std::min(point.y + radius + 2.0f, max.y - dim.y - 2.0f)), ImGui::GetColorU32(theme::k_text), text.c_str());
      }
    }
  }
  return true;
}

// ---- the list's row -----------------------------------------------------------------------

std::string row_line_cai(const md::mission_entry& entry)
{
  std::vector<std::string> parts;
  std::string              where = entry.start_icao.empty() ? entry.start_name : entry.start_icao;
  if (!entry.route.empty() && entry.route.back().known && entry.route.size() > 1 && !entry.route.back().label.empty())
    // the last target (build 93: the arrow from the icon font; the text font has no U+2192)
    where += (where.empty() ? std::string() : std::string(" " ICON_FA_LONG_ARROW_ALT_RIGHT " ")) + entry.route.back().label;
  if (!where.empty())
    parts.push_back(where);
  if (!entry.plane_type.empty())
    parts.push_back(entry.plane_type);
  const int legs = static_cast<int>(entry.legs) + entry.legs_to_come;
  parts.push_back(fmt::format("{} leg{}", legs, legs == 1 ? "" : "s"));
  if (!entry.difficulty.empty())
    parts.push_back(entry.difficulty);
  std::string line;
  for (const auto& part : parts)
    line += (line.empty() ? "" : " \u00b7 ") + part;
  return line;
}

bool ui_mission_row_cai(const md::mission_entry& entry, bool chosen, const gl_texture_cai* picture, float reserve_right)
{
  const auto&  colours = theme::palette_cai();
  const float  font    = ImGui::GetFontSize();
  const float  pad     = font * 0.5f;
  const float  square  = font * k_row_square_em;
  const float  width   = std::max(font * 8.0f, ImGui::GetContentRegionAvail().x - reserve_right);
  const float  height  = square + pad * 2.0f;
  const ImVec2 min     = ImGui::GetCursorScreenPos();
  const ImVec2 max(min.x + width, min.y + height);
  const bool   clicked = ImGui::InvisibleButton("##row", ImVec2(width, height));
  const bool   hovered = ImGui::IsItemHovered();
  ImDrawList*  draw    = ImGui::GetWindowDrawList();
  const float  rounding = font * k_row_round_em;

  // step 1: the card, its raised edges, the category colour at its left
  const ImVec4 background = chosen ? colours.row_chosen : colours.card_bg;
  draw->AddRectFilled(min, max, ImGui::GetColorU32(background), rounding);
  draw->AddLine(ImVec2(min.x + rounding, min.y + 1.0f), ImVec2(max.x - rounding, min.y + 1.0f), IM_COL32(255, 255, 255, static_cast<int>(255 * k_bevel_light)));
  draw->AddLine(ImVec2(min.x + rounding, max.y - 1.0f), ImVec2(max.x - rounding, max.y - 1.0f), IM_COL32(0, 0, 0, static_cast<int>(255 * k_bevel_dark)));
  if (hovered && !chosen)
    draw->AddRect(min, max, ImGui::GetColorU32(theme::k_button), rounding, 0, 1.5f);
  const ImVec4& category = category_colour_cai(entry.category);
  draw->AddRectFilled(min, ImVec2(min.x + k_row_edge_px, max.y), ImGui::GetColorU32(category), rounding, ImDrawFlags_RoundCornersLeft);

  // step 2: the square: the picture, else the route, else the category's icon
  const ImVec2 square_min(min.x + k_row_edge_px + pad, min.y + pad);
  const ImVec2 square_max(square_min.x + square, square_min.y + square);
  ImVec4       tint = category;
  tint.w            = chosen ? 0.9f : k_square_tint;
  draw->AddRectFilled(square_min, square_max, ImGui::GetColorU32(chosen ? ImVec4(1.0f, 1.0f, 1.0f, 0.88f) : tint), rounding * 0.7f);
  if (!draw_picture_fill_cai(draw, square_min, square_max, picture, rounding * 0.7f))
  {
    draw->PushClipRect(square_min, square_max, true);
    const bool drawn = entry.route.size() > 1 && draw_route_sketch_cai(draw, square_min, square_max, entry, colours.card_text, false);
    draw->PopClipRect();
    if (!drawn)
    {
      const char*  icon = category_icon_cai(entry.category);
      const float  size = font * 1.4f;
      const ImVec2 dim  = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, icon);
      draw->AddText(ImGui::GetFont(), size, ImVec2((square_min.x + square_max.x - dim.x) * 0.5f, (square_min.y + square_max.y - dim.y) * 0.5f),
                    ImGui::GetColorU32(colours.card_text), icon);
    }
  }

  // step 3: the title (bold), the "Saved" flag, the line under it
  const ImVec4 ink      = chosen ? colours.row_chosen_text : colours.card_text;
  ImVec4       dim_ink  = chosen ? colours.row_chosen_text : theme::k_text_dim;
  if (chosen)
    dim_ink.w = 0.88f;
  const float  text_x   = square_max.x + pad;
  float        right    = max.x - pad;
  if (entry.has_save)
  {
    const char*  flag      = ICON_FA_SAVE " Saved";
    const float  flag_size = font * k_badge_scale;
    const ImVec2 dim       = ImGui::GetFont()->CalcTextSizeA(flag_size, FLT_MAX, 0.0f, flag);
    const ImVec2 flag_min(right - dim.x - pad, min.y + pad);
    draw->AddRectFilled(flag_min, ImVec2(right, flag_min.y + dim.y + 4.0f), ImGui::GetColorU32(chosen ? ImVec4(1, 1, 1, 0.9f) : colours.soft_button), dim.y);
    draw->AddText(ImGui::GetFont(), flag_size, ImVec2(flag_min.x + pad * 0.5f, flag_min.y + 2.0f), ImGui::GetColorU32(colours.soft_button_text), flag);
    right = flag_min.x - pad * 0.5f;
  }
  ImFont*           title_font = fonts::font_or_regular_cai(fonts::bold);
  const float       title_size = font * k_title_scale;
  const std::string title      = fit_text_cai(title_font, title_size, entry.readable ? (entry.title.empty() ? entry.name : entry.title) : entry.name, right - text_x);
  draw->AddText(title_font, title_size, ImVec2(text_x, min.y + pad), ImGui::GetColorU32(ink), title.c_str());
  const std::string line = entry.readable ? row_line_cai(entry) : std::string("This file cannot be read as a mission");
  const float       line_size = font * k_line_scale;
  draw->AddText(ImGui::GetFont(), line_size, ImVec2(text_x, min.y + pad + title_size * 1.25f), ImGui::GetColorU32(dim_ink),
                fit_text_cai(ImGui::GetFont(), line_size, line, max.x - pad - text_x).c_str());
  return clicked;
}

// ---- a fact tile ----------------------------------------------------------------------------

bool ui_fact_tile_cai(const char* id, const char* label, const std::string& value, float width, bool open)
{
  const auto&  colours = theme::palette_cai();
  const float  font    = ImGui::GetFontSize();
  const float  pad     = font * 0.55f;
  const float  height  = font * 2.9f;
  const ImVec2 min     = ImGui::GetCursorScreenPos();
  const ImVec2 max(min.x + width, min.y + height);
  ImFont*      bold    = fonts::font_or_regular_cai(fonts::bold);
  const float  room    = width - pad * 2.0f - font;   // the chevron's place
  const bool   long_text = bold->CalcTextSizeA(font, FLT_MAX, 0.0f, value.c_str()).x > width - pad * 2.0f;
  const bool   clicked = ImGui::InvisibleButton(id, ImVec2(width, height)) && long_text;
  const bool   hovered = ImGui::IsItemHovered();
  ImDrawList*  draw    = ImGui::GetWindowDrawList();
  draw->AddRectFilled(min, max, ImGui::GetColorU32(colours.tile_bg), font * 0.4f);
  if (open || (hovered && long_text))
    draw->AddRect(min, max, ImGui::GetColorU32(theme::k_button), font * 0.4f, 0, open ? 2.0f : 1.0f);
  draw->AddText(ImGui::GetFont(), font * k_label_scale, ImVec2(min.x + pad, min.y + pad * 0.6f), ImGui::GetColorU32(colours.tile_label), label);
  const std::string shown = long_text ? fit_text_cai(bold, font, value, room) : value;
  draw->AddText(bold, font, ImVec2(min.x + pad, min.y + pad * 0.6f + font * 1.05f), ImGui::GetColorU32(colours.card_text), shown.c_str());
  if (long_text)
  {
    draw->AddText(ImGui::GetFont(), font * k_label_scale, ImVec2(max.x - pad - font * 0.6f, min.y + pad * 0.6f + font * 1.15f),
                  ImGui::GetColorU32(theme::k_button), open ? ICON_FA_CHEVRON_UP : ICON_FA_CHEVRON_DOWN);
    if (hovered && !open)
      ui_tooltip_cai("Click to read it all");
  }
  return clicked;
}

} // namespace mx::ui
