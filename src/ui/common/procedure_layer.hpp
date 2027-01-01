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
//   Build 63 fix3: a click on a fix or navaid shows its info in a small note (no zoom, the
//   cards stay); a click on a line of the open plate's procedure only switches its route.
//   Only a line of another procedure, the plate button and the fit button zoom the map.
//
// Classes:
//   procedure_layer_cai - the shown procedures, their paths, drawing, hit test, UI parts.
// =====================================================================================

#include <array>
#include <cmath>
#include <filesystem>
#include <map>
#include <set>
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
inline constexpr float k_proc_refs_ppd       = 900.0f;   // build 65: + where a fix is defined from ("refs" tag)
inline constexpr float k_proc_course_room_px = 30.0f;    // build 65: a leg's course label needs its text + this much line
inline constexpr float k_proc_msa_min_px     = 40.0f;    // build 66: the MSA circle is drawn from this radius on screen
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
inline constexpr float  k_plate_scale_max         = 1.0f;    // build 63 fix1: zoomed in, the cards keep their size (and place)
inline constexpr float  k_plate_min_text_px       = 6.0f;    // build 63: smaller text: only the cards' outlines
inline constexpr float  k_proc_fix_hit_px         = 9.0f;    // build 63 fix3: a click this close to a fix shows its note
inline constexpr float  k_plate_card_margin_px    = 6.0f;    // build 63 fix3: cards stay this far inside the map area
inline constexpr float  k_plate_card_seen_px      = 60.0f;   // 102 fix15: a card's corner this far past the view's edge: still seen
inline constexpr float  k_plate_wheel_lines       = 3.0f;    // build 64: Ctrl+wheel over a card scrolls this many lines a step

// build 81 fix2: the cards have their normal size at the fitted zoom, but never below this zoom
// level: zoomed out past it they shrink (and become outlines when too small), so a fit made in a
// small map (a tiny reference) never leaves them full size at every zoom. The Designer's map
// window uses the first, the Mission-X window's map (smaller) the second.
inline constexpr double k_plate_card_min_zoom        = 8.5;
inline constexpr double k_plate_card_min_zoom_flight = 10.3;
inline constexpr double k_plate_open_zoom            = 9.0;    // 102 fix13 / fix15: a plate opens on its airport at this zoom (every map)

// 102 fix13: the map's ppd for a zoom level, from the ppd at the level now (one level = x2)
[[nodiscard]] inline double plate_ppd_for_zoom_cai(double ppd_now, double zoom_now, double zoom_wanted)
{
  return ppd_now * std::pow(2.0, zoom_wanted - zoom_now);
}

// the cards' scale (0..1) at this zoom (ppd), for a fitted reference ppd and the lowest
// normal-size zoom level; "scaled" off = always 1 (Settings: the cards keep their size)
float plate_card_scale_cai(float ppd, float fitted_ppd, double min_zoom, bool scaled);
// 97 fix8: the cards' scale: the pinned one, else the zoom's
float plate_cards_shown_scale_cai(float zoom_scale, std::optional<float> pinned);
// 97 fix8: the title row. The tools (icons) keep a readable size; when the row is short the title
// gives way first (no procedure id, then cut with "..."); when even a short title has no room, the
// tools (but close) go into a "..." menu.
inline constexpr float k_plate_icon_min_px   = 12.0f;   // the title row's icons: never smaller
inline constexpr float k_plate_title_min_em  = 5.0f;    // the title keeps at least this room, else the tools fold
enum class plate_title_fit
{
  full,       // the whole title
  no_ident,   // without "(I10R)"
  cut         // the short title cut with "..."
};
plate_title_fit plate_title_fit_cai(float full_w, float short_w, float room);
// true: the tools go into the "..." menu (room: the row after the fold button)
bool plate_tools_folded_cai(float room, int tools, float tool_w, float title_min_w);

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
  [[nodiscard]] std::string source_button_label_cai() const;   // 114 fix2

  // The airport panel section (lists, checkboxes).
  void ui_airport_section_cai(const std::string& icao, double lat, double lon);

  // Drawn by the map (layers); "hovered" = the mouse is over the map.
  void draw_cai(world_map_view_cai& view, ImDrawList* dl, bool hovered);
  // A click on the map: true when it hit a fix / navaid (its note opens) or a procedure line
  // (it becomes the selected one). build 63 fix3: only a line of a procedure whose plate is
  // not open zooms the map; a click on nothing closes the fix note (and returns false).
  bool click_cai(world_map_view_cai& view, ImVec2 screen);

  // build 52: the plate (drawn by the map panel after the map)
  void ui_plate_cai(world_map_view_cai& view);
  void open_plate_cai(const std::string& icao, mx::nav::proc_kind kind, const std::string& ident, const std::string& runway = {},
                      const std::string& enroute = {}, bool fit = false);   // build 53: fit = zoom the map to its sheet
  [[nodiscard]] bool plate_open_cai() const { return m_plate.has_value(); }
  // build 54: the map width the plate window covers on the left (0 = none / on the map)
  [[nodiscard]] float window_inset_cai(const world_map_view_cai& view) const;

  [[nodiscard]] const std::vector<shown>& shown_cai() const { return m_shown; }
  // build 81 fix1: the plate card shown now (its identity only; nullptr = none)
  [[nodiscard]] const void* plate_identity_cai() const { return plate_shown_cai(); }
  // build 81 fix2: the lowest zoom level at which the cards have their normal size
  void set_card_min_zoom_cai(double zoom) { m_card_min_zoom = zoom; }
  void set_cards_docked_cai(bool docked) { m_docked = docked; }   // 97 fix3: the Flight page's map
  // 102 fix15: a plate's opening moves the map (centre on its airport, zoom 9): the setting
  // plate_auto_zoom (on when there are no settings)
  [[nodiscard]] bool auto_zoom_cai() const;
  // 102 fix18 (tests): in the column's main card, the profile's and the descent table's top (y)
  [[nodiscard]] float column_bottom_y_cai() const { return m_column_bottom_y; }
  [[nodiscard]] float column_descent_y_cai() const { return m_column_descent_y; }
  [[nodiscard]] bool  column_layout_cai() const { return m_column; }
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

  // build 63 fix3: a fix's note (a click on a fix or navaid of a shown procedure)
  struct fix_note
  {
    mx::nav::resolved_fix f;
    std::string           procedure;   // "XQTS I09"
    std::string           limits;      // "3000A 250kt" (its first limits in the procedure)
    std::string           defined;     // "TSV R-270 D5.0" (the navaid it is defined from), "" = none
    bool                  from_map{ false };   // build 72: a navaid of the map's layer (no procedure needed)
  };
  [[nodiscard]] const std::optional<fix_note>& fix_note_cai() const { return m_fix_note; }
  // build 72: the note for a fix from elsewhere (a navaid on the map's navaid layer)
  void show_fix_note_cai(const mx::nav::resolved_fix& fix);
  // build 72: true when a shown procedure names this fix / navaid (drawn last frame)
  [[nodiscard]] bool names_fix_cai(const std::string& ident) const { return m_named_idents.count(ident) > 0; }
  // build 63 fix3: for tests and the trace: the cards' screen rectangles (last frame; id 1 the
  // column, 2 the top card, 3 the bottom card; empty = not drawn), how many fits ran, the
  // plate's route choice
  [[nodiscard]] std::optional<ImVec4> card_rect_cai(int id) const;
  [[nodiscard]] int                   fit_count_cai() const { return m_fit_count; }
  [[nodiscard]] std::string           plate_route_cai() const { return m_plate ? m_plate->runway + "|" + m_plate->enroute : std::string{}; }
  [[nodiscard]] bool                  dragging_card_cai() const { return m_drag_block != 0; }

  // build 65: the details drawn on the map, by tag (settings "plate_tags"; without settings a
  // local copy). Shown only where their text fits (zoomed out they hide by themselves).
  enum class plate_tag
  {
    limits,    // altitude / speed boxes at the fixes
    refs,      // where a fix is defined from: "TSV R-270 D5.0" (labels, the Legs "From" column)
    courses,   // course and distance on each leg line
    msa,       // build 66: the MSA circle on the map (sectors, altitudes)
    briefing,  // build 66: frequencies, final course, missed approach in words (the plate's card)
    roles,     // build 68: IAF / IF / FAF / MAP over the fix names, fly-over circles
    descent,   // build 68: the approach's rate of descent table (the plate's card)
    ils_plate, // build 74: with a plate open, the map's ILS / LOC lines show only its localizer
  };
  [[nodiscard]] bool tag_on_cai(plate_tag tag) const;
  // build 65: the details checklist and presets (the plate's Details button; build 71 also the
  // map's Details menu)
  void ui_tags_menu_cai();
  // build 74: the open plate's localizer ident; "" = a plate without one; none = no plate open
  [[nodiscard]] std::optional<std::string> plate_localizer_cai() const;
  void               set_tag_cai(plate_tag tag, bool on);
  // what the last frame drew (for tests): limits boxes, refs, course labels
  struct drawn_count
  {
    int limits{ 0 };
    int refs{ 0 };
    int courses{ 0 };
    int msa{ 0 };   // build 66: circles
    int roles{ 0 };   // build 68
  };
  // build 66: the airport's frequencies for the briefing (the map panel gives them when it
  // reads the airport; kept by ICAO)
  struct freq_info
  {
    int         code{ 0 };   // apt.dat 1050 ATIS .. 1056 departure
    std::string kind;        // "ATIS", "Tower", ...
    double      mhz{ 0.0 };
    std::string name;
  };
  void set_frequencies_cai(const std::string& icao, std::vector<freq_info> freqs) { m_freqs[icao] = std::move(freqs); }
  // build 66: the briefing's lines for a procedure (for the card and tests)
  [[nodiscard]] std::vector<std::string> briefing_lines_cai(const std::string& icao, const mx::nav::procedure& p) const;
  [[nodiscard]] drawn_count drawn_cai() const { return m_drawn; }

  // 103: the procedures and the nav index, shared with the flight plan page (nullptr until
  // set_source_cai())
  [[nodiscard]] mx::nav::procedures_service_cai* service_cai() { return m_service.get(); }

private:
  [[nodiscard]] std::optional<hit> hit_test_cai(const world_map_view_cai& view, ImVec2 screen) const;
  void                             draw_fixes_cai(world_map_view_cai& view, ImDrawList* dl, const shown& s) const;
  [[nodiscard]] std::string        hit_text_cai(const hit& h) const;
  [[nodiscard]] std::optional<fix_note> fix_hit_cai(const world_map_view_cai& view, ImVec2 screen) const;   // build 63 fix3
  void                             ui_fix_note_cai(world_map_view_cai& view);                                  // build 63 fix3
  void draw_courses_cai(world_map_view_cai& view, ImDrawList* dl, const shown& s, const std::vector<const mx::nav::proc_transition*>& route,
                        bool faded_others) const;   // build 65
  void draw_msa_cai(world_map_view_cai& view, ImDrawList* dl, const shown& s) const;   // build 66
  void ui_plate_briefing_cai(const shown& s, const mx::nav::procedure& p);            // build 66
  void ui_plate_descent_cai(const mx::nav::procedure& p);                              // build 68
  std::map<std::string, std::vector<freq_info>> m_freqs;                              // build 66: by ICAO
  [[nodiscard]] std::string&       tags_text_cai();
  [[nodiscard]] const std::string& tags_text_cai() const;
  std::optional<std::string>       m_tags_local;     // without settings (empty = k_default_plate_tags)
  mutable drawn_count              m_drawn;          // counted while drawing (draw is const)
  std::optional<fix_note>          m_fix_note;
  std::set<std::string>            m_named_idents;   // build 72: fixes / navaids the shown procedures name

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
  void                       toggle_cards_pin_cai();                // 97 fix8
  void                       ui_cards_pin_button_cai(const char* id);   // 97 fix8: the shared pin button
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
  // build 63 fix2: a card's place, pinned to the screen (relative to the map area's corner)
  struct card_pin
  {
    // build 63 fix6: its top-left corner on the map (lat, lon): it moves and zooms with the map
    struct geo
    {
      double lat{ 0.0 };
      double lon{ 0.0 };
    };
    std::optional<geo> at;      // where it is now (set once the plate is fitted)
    std::optional<geo> first;   // where it first appeared (a double-click goes back)
  };
  void                       drag_block_cai(const world_map_view_cai& view, int id, card_pin& pin);   // build 58, 63 fix2, fix6
  // build 64: the mouse wheel over a card on the map: zooms the map; Ctrl+wheel scrolls the
  // card (its innermost list that can scroll). Call at the end of each card's child window
  // (and of a list inside it, with view = nullptr: it only scrolls), before EndChild. Once a frame.
  void                       card_wheel_cai(world_map_view_cai* view);
  [[nodiscard]] bool         cards_scale_cai() const;   // build 63
  std::optional<plate>          m_plate;
  mx::settings::settings_data*  m_settings{ nullptr };
  mx::nav::proc_path            m_plate_path;     // the route as flown with the plate's choices
  mx::nav::proc_profile         m_plate_profile;  // build 53: its side view
  std::string                   m_plate_path_key; // what m_plate_path was built for
  mx::engine::geo_point         m_sheet_min;      // build 53: the sheet (south-west, north-east corners)
  mx::engine::geo_point         m_sheet_max;
  bool                          m_fit_sheet{ false };   // zoom the map to the sheet (next frame)
  bool                          m_fit_again{ false };     // build 56: the second fit is pending
  float                         m_column_bottom_y{ -1.0f };   // 102 fix18: in the column's main card: where the profile starts (-1: none) ..
  float                         m_column_descent_y{ -1.0f };  // .. and the descent table (tests)
  bool                          m_fit_forced{ false };    // 102 fix15: "Zoom to the plate" moves the map even with auto zoom off
  int                           m_pins_placed{ 0 };       // 102 fix15: the cards pinned for this plate ..
  int                           m_pins_outside{ 0 };      // .. and those outside the view (a note when all are)
  bool                          m_pins_noted{ false };    // .. said once
  bool                          m_fold_top{ false };      // build 56: the title block folded to its title line
  bool                          m_fold_profile{ false };  // build 56: the profile folded
  bool                          m_top_shown_open{ true }; // build 59: the title block / column is open on screen
  bool                          m_docked{ false };        // 97 fix3: cards in the corner, not pinned to the map
  // 97 fix8: "pin the cards' size": the main (and top) card and the profile card keep the size they
  // had (this plate only). Taken at the click: the scale and the rows' width.
  struct pinned_size
  {
    float scale{ 1.0f };
    float row_w{ 0.0f };
  };
  std::optional<pinned_size>    m_cards_pinned;
  float                         m_zoom_scale_now{ 1.0f }; // 97 fix8: this frame's zoom scale (what a click pins)
  float                         m_row_w_now{ 0.0f };      // 97 fix8: this frame's rows width
  bool                          m_column{ false };        // build 57: details in a column beside the route (a tall route)
  struct far_fix   // build 60: a fix beyond k_plate_box_max_nm: the box edge points to it
  {
    std::string ident;
    double      lat{ 0.0 };
    double      lon{ 0.0 };
    double      dist_nm{ 0.0 };
  };
  std::vector<far_fix>          m_far;
  int                           m_drag_block{ 0 };        // build 58: the block being dragged (0 = none)
  int                           m_drag_frame{ -1 };       // build 60: the frame the drag last moved it
  int                           m_wheel_frame{ -1 };      // build 64: the frame a card took the wheel
  bool                          m_in_sheet{ false };      // build 64: drawing the cards on the map (not the plate window)
  // build 63: cards that scale with the map, and fit their content
  float                         m_ref_ppd{ 0.0f };        // the zoom at which the cards have their normal size (the fit)
  double                        m_card_min_zoom{ k_plate_card_min_zoom };   // fix2
  float                         m_card_scale{ 1.0f };     // this frame's
  float                         m_top_content{ 0.0f };    // content heights, in reference pixels (last frame)
  float                         m_side_content{ 0.0f };
  float                         m_bottom_content{ 0.0f };
  card_pin                      m_pin_side;               // build 63 fix2
  card_pin                      m_pin_top;
  card_pin                      m_pin_profile;
  // build 63 fix3
  std::array<std::optional<ImVec4>, 4> m_card_rect;       // by card id (last frame)
  int                           m_fit_count{ 0 };
};

} // namespace mx::ui
