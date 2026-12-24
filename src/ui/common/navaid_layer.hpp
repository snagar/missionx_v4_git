#pragma once
// =====================================================================================
// src/ui/common/navaid_layer.hpp
// Developer: Snagar.Dev
//
// Role:
//   Build 72: the radio navaids on the map (X-Plane's earth_nav data, from the database):
//   VOR (VOR-DME, VORTAC), NDB, stand-alone DME / TACAN. By zoom: VORs as symbols, then every
//   navaid, its ident, then "ident name frequency". The "show from" slider moves those zooms.
//   Read on a worker thread (its own read-only connection), like the airports. Labels do not
//   overlap other labels; navaids that a shown procedure already names are not labelled twice.
//   A click gives the navaid as a fix (the map panel shows the fix note).
//
// Classes:
//   navaid_layer_cai - the read, the drawing, the hit test.
// =====================================================================================

#include <filesystem>
#include <functional>
#include <future>
#include <optional>
#include <string>
#include <vector>

#include <imgui.h>

#include "core/db/xp_queries.hpp"
#include "core/nav/nav_index.hpp"
#include "ui/common/world_map_view.hpp"

namespace mx::ui
{

inline constexpr float  k_navaid_vor_ppd   = 40.0f;    // VOR symbols from this zoom (pixels per degree)
inline constexpr float  k_navaid_all_ppd   = 90.0f;    // + NDB and DME symbols
inline constexpr float  k_navaid_ident_ppd = 150.0f;   // + the ident
inline constexpr float  k_navaid_full_ppd  = 500.0f;   // + the name and the frequency
inline constexpr float  k_navaid_hit_px    = 9.0f;     // a click this close picks it
inline constexpr float  k_navaid_symbol_px = 6.0f;     // the symbols' radius
inline constexpr double k_navaid_fetch_pad = 0.5;      // the read box: this much larger on each side
inline constexpr double k_ils_line_zoom    = 8.8;      // build 76: ILS / LOC course lines from this zoom level (status bar's zoom)
inline constexpr double k_ils_label_zoom   = 9.8;      // build 76: + "ident frequency course"
inline constexpr double k_ils_line_nm      = 15.0;     // build 73: the course line's length (from the antenna, outbound)
inline constexpr double k_ils_feather_deg  = 3.0;      // build 73: the feather's half width

class navaid_layer_cai
{
public:
  navaid_layer_cai() = default;
  ~navaid_layer_cai();
  navaid_layer_cai(const navaid_layer_cai&)            = delete;
  navaid_layer_cai& operator=(const navaid_layer_cai&) = delete;

  void set_source_cai(const std::filesystem::path& db_file, bool busy);
  // detail_shift: the layer's "show from" (+ sooner, - later); labelled_elsewhere(ident): true =
  // a shown procedure names it already (no label here)
  void draw_cai(world_map_view_cai& view, ImDrawList* dl, int detail_shift, const std::function<bool(const std::string&)>& labelled_elsewhere);
  // the navaid under a click (drawn this frame), as a fix
  [[nodiscard]] std::optional<mx::nav::resolved_fix> hit_cai(const world_map_view_cai& view, ImVec2 screen) const;
  [[nodiscard]] int drawn_cai() const { return m_drawn; }          // symbols last frame (tests)
  [[nodiscard]] int labelled_cai() const { return m_labelled; }    // labels last frame (tests)
  // build 73: the ILS / LOC course lines (a map part of their own; the same read)
  // only_ident: build 74: draw only this localizer (the open plate's), none = all
  void draw_ils_cai(world_map_view_cai& view, ImDrawList* dl, int detail_shift, const std::optional<std::string>& only_ident = std::nullopt);
  [[nodiscard]] int ils_drawn_cai() const { return m_ils_drawn; }
  void set_ils_rows_for_test_cai(std::vector<mx::db::navaid_row> rows);
  // tests: give rows straight away (no database)
  void set_rows_for_test_cai(std::vector<mx::db::navaid_row> rows);

  [[nodiscard]] static mx::nav::resolved_fix as_fix_cai(const mx::db::navaid_row& row);

private:
  struct fetch_result
  {
    world_map_view_cai::view_box     box;
    std::vector<mx::db::navaid_row>  rows;
  };
  static fetch_result run_fetch_cai(const std::filesystem::path& db_file, world_map_view_cai::view_box box);
  void                take_fetch_cai();
  void                ensure_read_cai(const world_map_view_cai& view);   // build 73
  // build 76: the ILS / LOC lines read on their own (small box, from their zoom only)
  static std::vector<mx::db::navaid_row> run_ils_fetch_cai(const std::filesystem::path& db_file, world_map_view_cai::view_box box);
  std::future<std::vector<mx::db::navaid_row>> m_ils_pending;
  std::optional<world_map_view_cai::view_box>   m_ils_fetched;

  std::filesystem::path             m_db_file;
  bool                              m_busy{ false };
  bool                              m_test_rows{ false };
  std::future<fetch_result>         m_pending;
  std::optional<world_map_view_cai::view_box> m_fetched;
  std::vector<mx::db::navaid_row>   m_rows;
  std::vector<mx::db::navaid_row>   m_ils;         // build 73
  int                               m_ils_drawn{ 0 };
  std::vector<std::size_t>          m_drawn_rows;   // indexes of m_rows drawn last frame (the hit test)
  float                             m_last_ppd{ 0.0f };
  int                               m_drawn{ 0 };
  int                               m_labelled{ 0 };
};

} // namespace mx::ui
