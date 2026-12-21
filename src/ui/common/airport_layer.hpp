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
//   - build 40: from k_runway_ppd the runways are drawn (real length, width and heading,
//     numbers at each end) instead of the airport's symbol.

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <cstdint>
#include <future>
#include <optional>
#include <set>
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
inline constexpr int                  k_detail_shift_min       = -3;   // build 63: "show from" range
inline constexpr int                  k_detail_shift_max       = 3;
inline constexpr int                  k_airport_vertex_budget  = 30000;
inline constexpr float                k_airport_hover_px       = 9.0f;
inline constexpr double               k_airport_fetch_pad      = 0.5;      // the box read: the view + 50% on each side
inline constexpr float                k_airport_focus_ppd      = 3000.0f;  // the search zooms to this (about 25 km wide)
inline constexpr float                k_airport_focus_mark_s   = 5.0f;     // the found airport pulses this long
inline constexpr float                k_runway_ppd             = 300.0f;   // build 40: runways replace the symbol from this zoom
inline constexpr float                k_runway_numbers_px      = 50.0f;    // runway numbers once a runway is this long on screen
inline constexpr float                k_runway_min_width_px    = 2.0f;
inline constexpr float                k_boundary_ppd           = 3000.0f;  // build 41: airport boundary outlines from this zoom
inline constexpr float                k_ramp_ppd               = 15000.0f; // build 41: ramps from this zoom (about 5 km across)
inline constexpr float                k_ramp_hover_px          = 9.0f;
inline constexpr float                k_ramp_min_px            = 8.0f;     // build 42: ramp symbols grow with the zoom
inline constexpr float                k_ramp_max_px            = 24.0f;
inline constexpr float                k_ramp_names_ppd         = 60000.0f; // ramp names from this zoom

// build 40: what the airport panel shows
struct airport_details
{
  mx::db::airport_row              row;
  std::vector<mx::db::runway_row>  runways;
  std::vector<mx::db::ramp_row>    ramps;
  std::vector<mx::db::ils_row>     ils;
  std::vector<mx::db::freq_row>    freqs;
};

// build 63: the layer draws in two passes, each a map layer of its own: the airports (with
// their runways, ramps, boundaries) and the small places (heliports, seaplane bases, oil rigs)
enum class airport_pass
{
  main,
  small,
};

struct airport_layer_options
{
  bool show_strips{ true };      // rank 1
  bool show_heliports{ true };   // rank 0 (build 63: the small places' layer is on)
  int  detail_shift{ 0 };        // build 63: "show from": +1 = smaller airports one zoom step sooner, -1 = later
  int  small_detail_shift{ 0 };  // build 63: the same for the small places
  bool show_labels{ true };
  std::optional<mx::db::plane_category> category;   // build 41: ramps that suit it are blue
};

class airport_layer_cai
{
public:
  // The database file, and whether it is being built (then nothing is read, the cache is dropped).
  void set_source_cai(const std::filesystem::path& db_file, bool busy);

  void draw_cai(world_map_view_cai& view, ImDrawList* dl, bool hovered, const airport_layer_options& opt, airport_pass pass = airport_pass::main);
  // build 63: the tooltip of the airport / ramp under the mouse (after every pass)
  void ui_hover_tooltip_cai() const;
  // the zoom factor of a "show from" shift: 2^shift
  static float detail_factor_cai(int shift) { return std::ldexp(1.0f, std::clamp(shift, -3, 3)); }

  // The map's search box. Empty when the database is not ready.
  std::vector<mx::db::airport_row> search_cai(const std::string& text);

  // Pulse a found airport for a few seconds.
  void mark_cai(const mx::db::airport_row& row);

  // build 40: the airport panel's data (std::nullopt when the database is not ready)
  std::optional<airport_details> details_cai(const mx::db::airport_row& row);
  // build 40: a ring around the airport the panel shows (0 = none)
  void set_selected_cai(std::int64_t airport_id) { m_selected_id = airport_id; }

  [[nodiscard]] const std::optional<mx::db::airport_row>& hovered_cai() const { return m_hovered; }
  // build 41: the ramp under the mouse (at ramp zoom), and its airport when it is in view
  [[nodiscard]] const std::optional<mx::db::ramp_row>& hovered_ramp_cai() const { return m_hovered_ramp; }
  [[nodiscard]] std::optional<mx::db::airport_row>     airport_by_id_cai(std::int64_t id) const;
  // build 62: the ramp nearest to a point within "within_m", and a ramp's airport (from the
  // database; std::nullopt when none or the database is not ready)
  std::optional<mx::db::ramp_row>    ramp_near_cai(double lat, double lon, double within_m);
  std::optional<mx::db::airport_row> airport_of_ramp_cai(const mx::db::ramp_row& ramp);
  // build 42: marks on the map: the ramp picked in the panel or on the map (ring + name),
  // and the selected leg's target position (a flag)
  struct mark
  {
    std::string name;
    double      lat{ 0.0 };
    double      lon{ 0.0 };
  };
  void set_marks_cai(std::optional<mark> selected, std::optional<mark> target)
  {
    m_mark_selected = std::move(selected);
    m_mark_target   = std::move(target);
  }

  // build 41: the boundary or runway land area, for the airport panel
  std::string boundary_cai(std::int64_t airport_id);
  [[nodiscard]] int  drawn_cai() const { return m_drawn; }
  [[nodiscard]] const std::vector<mx::db::airport_row>& rows_cai() const { return m_rows; }   // build 45: the airports read for the view
  [[nodiscard]] bool limited_cai() const { return m_limited; }

  // "LLBG - Ben Gurion · Israel · 3,657 m · ILS"
  static std::string tooltip_text_cai(const mx::db::airport_row& row);
  static int         min_rank_for_ppd_cai(float ppd);

private:
  bool ready_cai();
  // build 46: the box is read on a worker thread with its own connection; the map keeps
  // drawing what it has until the result arrives (it used to freeze X-Plane at ramp zoom).
  struct fetch_result
  {
    world_map_view_cai::view_box                                                    box{};
    std::vector<mx::db::airport_row>                                                rows;
    std::vector<mx::db::runway_row>                                                 runways;
    std::vector<std::pair<std::int64_t, std::vector<std::pair<double, double>>>>    boundaries;
    std::vector<mx::db::ramp_row>                                                   ramps;
  };
  struct fetch_request
  {
    world_map_view_cai::view_box box{};   // already grown and wrapped
    int                          min_rank{ 5 };
    bool                         small{ false };   // build 63 fix1: also the small places (rank 0), read apart
    bool                         runways{ false };
    bool                         boundaries{ false };
    bool                         ramps{ false };
  };
  static fetch_result run_fetch_cai(const std::filesystem::path& db_file, fetch_request request);
  void fetch_cai(const world_map_view_cai::view_box& box, int min_rank, bool with_runways, bool small);
  void take_fetch_cai();
  std::future<fetch_result> m_pending;
  void draw_runways_cai(world_map_view_cai& view, ImDrawList* dl, int vtx_from);
  void draw_boundaries_cai(world_map_view_cai& view, ImDrawList* dl, int vtx_from);
  void draw_ramps_cai(world_map_view_cai& view, ImDrawList* dl, int vtx_from, bool hovered, const airport_layer_options& opt);

  int                              m_pass_frame{ -1 };   // build 63: the frame the first pass ran
  std::string                      m_tooltip;            // build 63: the hover tooltip of this frame
  std::filesystem::path            m_db_file;
  bool                             m_busy{ false };
  bool                             m_open{ false };
  bool                             m_open_failed{ false };
  mx::db::xp_queries_cai           m_q;
  std::vector<mx::db::airport_row> m_rows;   // rank high to low
  world_map_view_cai::view_box     m_fetched{};
  int                              m_fetched_rank{ -1 };
  bool                             m_fetched_small{ false };   // build 63 fix1
  bool                             m_fetched_runways{ false };
  std::vector<mx::db::runway_row>  m_runways;           // build 40: at runway zoom only
  std::set<std::int64_t>           m_runway_airports;   // airports drawn by their runways
  std::int64_t                     m_selected_id{ 0 };
  float                            m_last_ppd{ 0.0f };
  bool                             m_fetched_boundaries{ false };   // build 41
  bool                             m_fetched_ramps{ false };
  std::vector<std::pair<std::int64_t, std::vector<std::pair<double, double>>>> m_boundaries;
  std::vector<mx::db::ramp_row>    m_ramps;
  std::optional<mx::db::ramp_row>  m_hovered_ramp;
  struct pending_name   // build 44 fix2: ramp names wait for the airport labels
  {
    ImVec2      at;
    std::string text;
    bool        fits{ true };
  };
  std::vector<pending_name>        m_pending_names;
  std::optional<mark>              m_mark_selected;   // build 42
  std::optional<mark>              m_mark_target;
  void draw_marks_cai(world_map_view_cai& view, ImDrawList* dl);
  std::optional<mx::db::airport_row> m_hovered;
  std::optional<mx::db::airport_row> m_marked;
  double                           m_marked_at{ -100.0 };
  int                              m_drawn{ 0 };
  bool                             m_limited{ false };
};

} // namespace mx::ui
