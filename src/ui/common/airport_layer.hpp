#pragma once
// ui/common/airport_layer.hpp
//
// Role:
//   The airports on the world map (M1b, build 38). Reads xp_airports through its own
//   read-only connection, a box at a time, and draws chart-style symbols:
//     rank 5  large filled circle with a ring     rank 2  hollow circle
//     rank 4  filled circle                       rank 1  small hollow circle (strips), lighter
//     rank 3  smaller filled circle               rank 0  heliport (H), seaplane base (anchor), oil rig (square)
//   Dark blue = the airport has an ILS / LOC, magenta = it has none.
//   Smaller airports appear as the map zooms in (k_airport_min_rank_ppd); the ICAO is
//   written next to the symbol once there is room, labels that would overlap are skipped.
//
// Usage:
//   airport_layer_cai layer;
//   layer.set_source_cai(db_file, busy);                  // every frame (cheap)
//   view.draw_layers = [&](ImDrawList* dl, bool hovered) { layer.draw_cai(view, dl, hovered, opt); };
//   auto found = layer.search_cai("llbg");                // the map's search box
//
// Notes:
//   - The box is read again only when the view leaves the last box read (read 50% larger)
//     or the zoom needs other ranks; not every frame.
//   - At most k_airport_vertex_budget vertices a frame (ImgWindow has 16-bit indices).

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <imgui.h>

#include "core/db/xp_queries.hpp"
#include "ui/common/world_map_view.hpp"

namespace mx::ui
{

// pixels per degree from which each rank is shown (index = rank)
inline constexpr std::array<float, 6> k_airport_min_rank_ppd   = { 200.0f, 90.0f, 35.0f, 12.0f, 5.0f, 0.0f };
// pixels per degree from which each rank gets its ICAO label
inline constexpr std::array<float, 6> k_airport_label_ppd      = { 600.0f, 300.0f, 120.0f, 40.0f, 15.0f, 5.0f };
inline constexpr int                  k_airport_max_labels     = 150;
inline constexpr int                  k_airport_vertex_budget  = 30000;
inline constexpr float                k_airport_hover_px       = 9.0f;
inline constexpr double               k_airport_fetch_pad      = 0.5;      // the box read: the view + 50% on each side
inline constexpr float                k_airport_focus_ppd      = 3000.0f;  // the search zooms to this (about 25 km wide)
inline constexpr float                k_airport_focus_mark_s   = 5.0f;     // the found airport pulses this long

struct airport_layer_options
{
  bool show_strips{ true };      // rank 1
  bool show_heliports{ true };   // rank 0
  bool show_labels{ true };
};

class airport_layer_cai
{
public:
  // The database file, and whether it is being built (then nothing is read, the cache is dropped).
  void set_source_cai(const std::filesystem::path& db_file, bool busy);

  void draw_cai(world_map_view_cai& view, ImDrawList* dl, bool hovered, const airport_layer_options& opt);

  // The map's search box. Empty when the database is not ready.
  std::vector<mx::db::airport_row> search_cai(const std::string& text);

  // Pulse a found airport for a few seconds.
  void mark_cai(const mx::db::airport_row& row);

  [[nodiscard]] const std::optional<mx::db::airport_row>& hovered_cai() const { return m_hovered; }
  [[nodiscard]] int  drawn_cai() const { return m_drawn; }
  [[nodiscard]] bool limited_cai() const { return m_limited; }

  // "LLBG - Ben Gurion · Israel · 3,657 m · ILS"
  static std::string tooltip_text_cai(const mx::db::airport_row& row);
  static int         min_rank_for_ppd_cai(float ppd);

private:
  bool ready_cai();
  void fetch_cai(const world_map_view_cai::view_box& box, int min_rank);

  std::filesystem::path            m_db_file;
  bool                             m_busy{ false };
  bool                             m_open{ false };
  bool                             m_open_failed{ false };
  mx::db::xp_queries_cai           m_q;
  std::vector<mx::db::airport_row> m_rows;   // rank high to low
  world_map_view_cai::view_box     m_fetched{};
  int                              m_fetched_rank{ -1 };
  std::optional<mx::db::airport_row> m_hovered;
  std::optional<mx::db::airport_row> m_marked;
  double                           m_marked_at{ -100.0 };
  int                              m_drawn{ 0 };
  bool                             m_limited{ false };
};

} // namespace mx::ui
