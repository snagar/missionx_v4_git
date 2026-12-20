#pragma once
// =====================================================================================
// ui/common/procedure_layer.hpp
// Developer: Snagar.Dev
//
// Role:
//   Build 51: procedures on the map. The airport panel lists an airport's approaches,
//   SIDs and STARs ("Procedures" section); a checked one is drawn on the map:
//     - every transition, as a wide see-through band with a thin line in the middle
//       (colours: approach green, missed approach red, SID violet, STAR teal);
//     - open legs (their end depends on the plane) dashed, with an arrow;
//     - fixes (triangles) and navaids (VOR hexagon, NDB circle) with their names, and the
//       altitude / speed limits when zoomed in (labels share the map's label list);
//     - hovering a line shows what it is; a click selects it and opens its plate.
//   Build 52: the plate, a panel over the map (left side), see-through (50% at first, a
//   slider changes it): header (procedure, runway, data, localizer, glide path, FAF, RNAV
//   levels), transition / runway choice, a plan view (the route, fixes with limits, the
//   runway, a scale, north, the MSA circle), every leg in words, the missed approach, the
//   navaids and the MSA. Landing minimums are not in the data, the plate says so.
//   The data source (Custom Data / X-Plane data) is picked on the map's tool row.
//
// Classes:
//   procedure_layer_cai - the shown procedures, their paths, drawing, hit test, UI parts.
// =====================================================================================

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <imgui.h>

#include "core/nav/proc_path.hpp"
#include "core/nav/proc_profile.hpp"
#include "core/nav/procedures.hpp"

namespace mx::sim
{
class sim_interface_cai;
}
namespace mx::settings
{
struct settings_data;
}

namespace mx::ui
{

class world_map_view_cai;

inline constexpr float k_proc_band_px        = 9.0f;     // the see-through band
inline constexpr float k_proc_band_alpha     = 0.35f;
inline constexpr float k_proc_line_px        = 2.0f;     // the line in the middle
inline constexpr float k_proc_hover_px       = 7.0f;     // a click / hover this close picks a line
inline constexpr float k_proc_label_ppd      = 250.0f;   // fix names from this zoom
inline constexpr float k_proc_limits_ppd     = 600.0f;   // + altitude / speed limits from this zoom
inline constexpr float k_proc_dash_px        = 8.0f;
inline constexpr float k_proc_faded_alpha    = 0.30f;    // build 58: the other transitions while a plate is open
// build 52: the plate (drawn over the map, see-through)
inline constexpr float k_plate_default_alpha  = 0.50f;    // its background at first (settings.plate_opacity)
inline constexpr float k_plate_min_alpha      = 0.15f;
inline constexpr float k_plate_width_em       = 27.0f;
inline constexpr float k_plate_plan_height_em = 15.0f;    // the plan view
// build 53: the plate as a sheet on the map
inline constexpr float  k_plate_profile_height_em = 8.0f;    // the profile (side view)
inline constexpr float  k_plate_block_min_em      = 18.0f;   // the sheet's blocks: at least this wide
inline constexpr float  k_plate_block_max_em      = 30.0f;   // ... at most
inline constexpr float  k_plate_sheet_small_em    = 14.0f;   // a sheet shorter than this on screen: only its title block
inline constexpr double k_plate_sheet_margin      = 0.18;    // room around the route (each side, of its size)
inline constexpr double k_plate_sheet_min_nm      = 3.0;     // ... at least
inline constexpr float  k_plate_column_em         = 22.0f;   // build 57: the details column beside a tall route
// build 60: the box and its cards
inline constexpr double k_plate_box_max_nm        = 40.0;    // the box holds what is within this of the airport
inline constexpr double k_plate_missed_room_part  = 0.25;    // approaches: room past the runway (part of the box size)
inline constexpr double k_plate_missed_room_min_nm = 3.0;    // ... at least
inline constexpr float  k_plate_top_card_em       = 13.0f;   // the top card's height (its content scrolls inside)
inline constexpr float  k_plate_column_h_em       = 30.0f;   // the column's height at most (scrolls inside)

class procedure_layer_cai
{
public:
  struct shown
  {
    std::string                                       icao;
    mx::nav::proc_kind                                kind{ mx::nav::proc_kind::approach };
    std::string                                       ident;
    std::shared_ptr<const mx::nav::airport_procedures> ap;
    std::vector<mx::nav::proc_path>                   paths;      // one per transition
    double                                            mag_var{ 0.0 };
  };
  struct hit
  {
    std::size_t shown_index{ 0 };
    std::size_t path_index{ 0 };
    std::size_t segment_index{ 0 };
  };

  // The X-Plane folder and the setting text ("custom" / "xplane"); changes drop what is shown.
  void set_source_cai(const std::filesystem::path& xplane_root, const std::string& source_text);
  void set_sim_cai(const mx::sim::sim_interface_cai* sim) { m_sim = sim; }
  // build 53: the plate's mode, paper and opacity live in the settings
  void set_settings_cai(mx::settings::settings_data* settings) { m_settings = settings; }

  // The tool row button: "Nav: Custom Data 2612 ▾" (true = the source changed; "source_text" is updated).
  bool ui_source_button_cai(std::string& source_text);

  // The airport panel section (lists, checkboxes).
  void ui_airport_section_cai(const std::string& icao, double lat, double lon);

  // Drawn by the map (layers); "hovered" = the mouse is over the map.
  void draw_cai(world_map_view_cai& view, ImDrawList* dl, bool hovered);
  // A click on the map: true when it hit a procedure line (it becomes the selected one).
  bool click_cai(world_map_view_cai& view, ImVec2 screen);

  // build 52: the plate (drawn by the map panel after the map)
  void ui_plate_cai(world_map_view_cai& view);
  void open_plate_cai(const std::string& icao, mx::nav::proc_kind kind, const std::string& ident, const std::string& runway = {},
                      const std::string& enroute = {}, bool fit = false);   // build 53: fit = zoom the map to its sheet
  [[nodiscard]] bool plate_open_cai() const { return m_plate.has_value(); }
  // build 54: the map width the plate window covers on the left (0 = none / on the map)
  [[nodiscard]] float window_inset_cai(const world_map_view_cai& view) const;

  [[nodiscard]] const std::vector<shown>& shown_cai() const { return m_shown; }
  [[nodiscard]] const std::optional<hit>& selected_cai() const { return m_selected; }
  [[nodiscard]] bool                      is_shown_cai(const std::string& icao, mx::nav::proc_kind kind, const std::string& ident) const;
  void                                    show_cai(const std::shared_ptr<const mx::nav::airport_procedures>& ap, const mx::nav::procedure& p);
  void                                    hide_cai(const std::string& icao, mx::nav::proc_kind kind, const std::string& ident);
  void                                    hide_all_cai();
  // build 58: one procedure on the map at a time (settings.map_procedures_single, default on)
  [[nodiscard]] bool single_cai() const;
  void               set_single_cai(bool single);

  [[nodiscard]] static ImU32       color_cai(mx::nav::proc_kind kind, bool missed, float alpha = 1.0f);
  [[nodiscard]] static std::string kind_text_cai(mx::nav::proc_kind kind);   // "Approach", "SID", "STAR"
  // "I09  ILS RW09  LPV" / "TESTA1  RW09"
  [[nodiscard]] static std::string procedure_text_cai(const mx::nav::procedure& p);

private:
  [[nodiscard]] std::optional<hit> hit_test_cai(const world_map_view_cai& view, ImVec2 screen) const;
  void                             draw_fixes_cai(world_map_view_cai& view, ImDrawList* dl, const shown& s) const;
  [[nodiscard]] std::string        hit_text_cai(const hit& h) const;

  std::unique_ptr<mx::nav::procedures_service_cai> m_service;
  std::filesystem::path                            m_root;
  std::string                                      m_source_text;
  const mx::sim::sim_interface_cai*                m_sim{ nullptr };
  std::vector<shown>                               m_shown;
  std::optional<hit>                               m_selected;
  std::optional<hit>                               m_hover;

  // build 52: the plate
  struct plate
  {
    std::string        icao;
    mx::nav::proc_kind kind{ mx::nav::proc_kind::approach };
    std::string        ident;
    std::string        runway;    // SID / STAR runway part ("" = the first)
    std::string        enroute;   // SID / STAR en-route part, or the approach transition ("" = none)
  };
  // build 53: the paper colours
  struct paper
  {
    ImVec4 bg;
    ImVec4 ink;
    ImVec4 dim;
    ImVec4 warn;
  };
  [[nodiscard]] const shown* plate_shown_cai() const;
  [[nodiscard]] paper        paper_cai() const;
  [[nodiscard]] float        opacity_cai() const;
  [[nodiscard]] bool         map_mode_cai() const;
  void                       update_plate_path_cai(const shown& s, const mx::nav::procedure& p);
  void                       ui_plate_window_cai(world_map_view_cai& view, const shown& s, const mx::nav::procedure& p);
  void                       ui_plate_sheet_cai(world_map_view_cai& view, const shown& s, const mx::nav::procedure& p);
  void                       ui_plate_title_cai(world_map_view_cai& view, const shown& s, const mx::nav::procedure& p);
  void                       ui_plate_choices_cai(const shown& s, const mx::nav::procedure& p);
  void                       ui_plate_facts_cai(const shown& s, const mx::nav::procedure& p);
  void                       ui_plate_plan_cai(const shown& s, const mx::nav::procedure& p);
  void                       ui_plate_profile_cai(const mx::nav::procedure& p, float height);
  // build 62: the bottom card: the profile, or the climb / descent limits as a list
  enum class bottom_card
  {
    none,
    profile,
    limits,
  };
  [[nodiscard]] const char* bottom_title_cai(const mx::nav::procedure& p) const;
  void                      ui_plate_bottom_cai(const shown& s, const mx::nav::procedure& p, float height);
  bottom_card               m_bottom{ bottom_card::profile };
  void                       ui_plate_legs_cai(const shown& s, const mx::nav::procedure& p);
  void                       ui_plate_info_cai(const shown& s, const mx::nav::procedure& p);
  void                       fit_sheet_cai(world_map_view_cai& view);
  void                       drag_block_cai(int id, std::optional<ImVec2>& offset, ImVec2 at, ImVec2 nw);   // build 58
  std::optional<plate>          m_plate;
  mx::settings::settings_data*  m_settings{ nullptr };
  mx::nav::proc_path            m_plate_path;     // the route as flown with the plate's choices
  mx::nav::proc_profile         m_plate_profile;  // build 53: its side view
  std::string                   m_plate_path_key; // what m_plate_path was built for
  mx::engine::geo_point         m_sheet_min;      // build 53: the sheet (south-west, north-east corners)
  mx::engine::geo_point         m_sheet_max;
  bool                          m_fit_sheet{ false };   // zoom the map to the sheet (next frame)
  bool                          m_fit_again{ false };     // build 56: the second fit is pending
  bool                          m_fold_top{ false };      // build 56: the title block folded to its title line
  bool                          m_fold_profile{ false };  // build 56: the profile folded
  bool                          m_top_shown_open{ true }; // build 59: the title block / column is open on screen
  bool                          m_column{ false };        // build 57: details in a column beside the route (a tall route)
  struct far_fix   // build 60: a fix beyond k_plate_box_max_nm: the box edge points to it
  {
    std::string ident;
    double      lat{ 0.0 };
    double      lon{ 0.0 };
    double      dist_nm{ 0.0 };
  };
  std::vector<far_fix>          m_far;
  std::optional<ImVec2>         m_off_side;               // build 58: blocks the user moved (offset from the sheet's corner)
  std::optional<ImVec2>         m_off_top;
  std::optional<ImVec2>         m_off_profile;
  int                           m_drag_block{ 0 };        // build 58: the block being dragged (0 = none)
  int                           m_drag_frame{ -1 };       // build 60: the frame the drag last moved it
};

} // namespace mx::ui
