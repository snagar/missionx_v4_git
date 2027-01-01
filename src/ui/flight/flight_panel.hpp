#pragma once
// =====================================================================================
// ui/flight/flight_panel.hpp
// Developer: Snagar.Dev
//
// Role:
//   build 80: the flight deck. On a monitor it is a small window at the top right that hides
//   itself after k_deck_hide_sec when nothing needs the pilot (setting deck_auto_hide, on by
//   default; the pin keeps it open) and comes back by itself when something happens: a new
//   message, a new leg, a task done, the end. In VR it is drawn inside the Mission-X window
//   (ui_deck_body_cai(true), bigger buttons) and its own window stays hidden.
//
// Layout:
//   header: mission title, "Leg 2 of 4", pin (auto-hide), open the Mission-X window
//   build 88: a question about the next leg (a generated mission), the countdown before the
//   next leg ("Loading the patient 0:32", Next skips it)
//   the message (label + text, [Next], "2 more") or what to do now (the leg, time left)
//   buttons: Map, Notes, Markers (off = the challenge), Save checkpoint, Details, Stop
//   footer: auto-hide state, the last checkpoint note
//   Details (opened by its button): tasks, 3D objects, problems, what happened
//
// Functions:
//   ui_draw_cai()               - the deck window.
//   ui_deck_body_cai(big, in_main) - the deck's content (its window, or the Mission-X window's
//                                 Flight page: on a monitor and in VR, fix1).
//   visibility_request_cai()    - each frame, also while hidden: show (true) / hide (false).
// =====================================================================================

#include <cstddef>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "core/engine/flight_session.hpp"
#include "core/settings/settings.hpp"
#include "ui/common/panel.hpp"

namespace mx::ui
{

inline constexpr double k_deck_hide_sec        = 8.0;    // the deck hides after this long with nothing new
inline constexpr double k_deck_stop_arm_sec    = 4.0;    // "Stop" needs a second click within this
inline constexpr float  k_deck_width           = 380.0f; // the deck window (x the text scale)
inline constexpr float  k_deck_height          = 200.0f;   // build 88: the first size; the deck then fits its content

inline constexpr double k_deck_preview_sec = 4.0;
inline constexpr double k_metres_per_nm     = 1852.0;   // build 90: the Flight page's readouts
inline constexpr double k_eta_min_speed_mps = 10.0;     // slower: no ETA
// 98 fix1: the readouts line and the compass beside the readouts and the buttons
inline constexpr float  k_readout_label_scale  = 0.85f;   // the label (dim), x the text size
inline constexpr float  k_readout_value_scale  = 1.15f;   // the value (bold)
// 98 fix2: the nav bar (Flight page) and the nav chip (the maps)
inline constexpr float  k_nav_bar_height_em    = 1.9f;
inline constexpr float  k_deck_stop_gap_em     = 0.8f;    // 98 fix3: the floating deck: the gap before Stop
inline constexpr float  k_deck_info_max_em     = 9.0f;    // build 99: the description card's height cap (x the text size)
inline constexpr float  k_deck_message_max_em  = 7.0f;    // build 99: a message's text, then it scrolls
inline constexpr float  k_nav_arrow_em         = 1.3f;
inline constexpr float  k_nav_timer_keep_em    = 9.0f;   // 112 fix5: the room kept for a timer after the "inactive" note
inline constexpr float  k_nav_chip_height_em   = 1.6f;
inline constexpr float  k_nav_chip_arrow_em    = 1.05f;
inline constexpr float  k_nav_chip_scale       = 0.9f;    // the chip's text, x the text size
inline constexpr float  k_nav_chip_alpha       = 0.85f;   // the chip's background (opaque while pointed at)
inline constexpr float  k_nav_chip_margin_em   = 0.5f;    // from the map's top-left corner
inline constexpr double k_sketch_range_nm   = 20.0;     // the small sketch's edge   // 88 fix2: shown this long after the opacity changed

// build 88: a question the deck asks (a generated leg with no good place): its text and answers
struct deck_question
{
  std::string              text;
  std::vector<std::string> options;   // the last one is the worst case ("End here")
};

// flight_panel_cai
// Role: the flight deck (see the file comment).
// 98 fix2: the active leg's numbers for the nav bar and the maps' chip
struct nav_readout
{
  bool        show{ false };       // a leg with a target (or a time limit)
  bool        inactive{ false };   // an "unknown location" leg, close in: no help
  bool        arrow{ false };
  double      relative_deg{ 0.0 }; // the target from the nose (true): the Flight bar's turn arrow
  double      bearing_true_deg{ 0.0 };   // 102 fix12: the target's direction (true, north up): the maps' arrow
  std::string distance, bearing, ete, time_left;   // "" = not shown
  std::optional<mx::engine::mission_runner_cai::running_timer> timer;   // build 102: the soonest running timer
};
nav_readout nav_readout_cai(const mx::engine::mission_runner_cai& runner);
// build 102: a running timer as shown (the header's chip, the nav bar): its icon, colour and words
inline constexpr double k_timer_green_sec     = 4.0;     // hold / wait: green from here down
inline constexpr double k_timer_amber_sec     = 300.0;   // time left: amber below 5 min
inline constexpr double k_timer_red_sec       = 60.0;    // time left: red below 1 min
inline const ImVec4     k_timer_label_colour{ 1.0f, 0.86f, 0.20f, 1.0f };   // 102 fix6: the timer's icon and words (yellow, on a dark strip)
const char*  timer_icon_cai(mx::engine::mission_runner_cai::timer_kind kind);
ImVec4       timer_colour_cai(const mx::engine::mission_runner_cai::running_timer& timer);   // a strong colour (white text on it)
std::string  timer_text_cai(const mx::engine::mission_runner_cai::running_timer& timer);     // "Landed: stay 0:06"
std::string  timer_clock_cai(const mx::engine::mission_runner_cai::running_timer& timer);    // "0:06"
// The Flight page's bar (full width, under the header); the fold button sets "folded".
void ui_nav_bar_cai(const nav_readout& nav, bool& folded, bool turn_arrow = false);   // 111 fix3: turn_arrow = from the nose, else map north
// The chip on a map at "at" (screen). True when clicked; "rect" gets its place.
// 102 fix6: the floating deck's timer strip (the soonest timer)
void ui_deck_timer_strip_cai(const mx::engine::mission_runner_cai::running_timer& timer, bool big);
bool ui_nav_chip_cai(const nav_readout& nav, ImVec2 at, bool folded, ImVec4& rect);

class flight_panel_cai : public panel_cai
{
public:
  flight_panel_cai(mx::engine::flight_session_cai& flight, mx::settings::settings_data& settings) : m_flight(flight), m_settings(settings) {}

  const char* id_cai() const override { return "deck"; }   // build 80: was "flight" (a new place and size)
  std::string title_cai() const override { return "Mission-X deck"; }
  ImVec2      default_size_cai() const override { return ImVec2(k_deck_width, k_deck_height); }
  ImVec2      min_size_cai() const override { return ImVec2(300.0f, 100.0f); }
  // build 88: the floating deck draws its own background (Deck opacity) and fits its content
  float       window_bg_alpha_cai() const override { return 0.0f; }
  float       folded_bg_alpha_cai() const override { return static_cast<float>(m_settings.deck_folded_opacity) / 100.0f; }   // 112 fix2
  float       wanted_content_height_cai() const override { return m_content_height; }
  bool        self_decorated_cai() const override { return true; }   // 88 fix2: no X-Plane frame behind it
  // 88 fix2: the deck shows for a moment (also while the Mission-X window is open): the
  // Deck opacity slider was moved
  void        preview_cai();
  first_place first_place_cai() const override { return first_place::top_right; }   // build 80 fix1

  void ui_draw_cai() override;
  void ui_deck_body_cai(bool big, bool in_main = false);   // in_main: the Mission-X window's Flight page (no pin, no "open")
  // build 90: the Mission-X window's Flight page
  static std::string now_text_cai(const mx::mission::leg* definition, const std::string& leg_id);
  void               ui_leg_strip_cai(const mx::engine::mission_runner_cai& runner);

  // each frame (also while hidden): true = show the deck, false = hide it, nothing = leave it.
  // In VR it always asks to stay hidden (the deck is in the Mission-X window).
  std::optional<bool> visibility_request_cai(bool visible);
  void                set_in_vr_cai(bool in_vr) { m_in_vr = in_vr; }
  // build 80 fix1: the Mission-X window is open (its Flight page is the deck): the small deck
  // stays hidden, and comes back when that window closes
  void                set_main_open_cai(bool open);

  // Where "Save checkpoint" writes, and the datarefs to save (registry may be nullptr).
  void set_checkpoints_cai(std::filesystem::path saves_folder, mx::sim::dataref_registry_cai* datarefs)
  {
    m_saves_folder = std::move(saves_folder);
    m_datarefs     = datarefs;
  }

  // the host's windows (nullptr: no button)
  std::function<void()> show_main;    // the Mission-X window
  std::function<void()> show_map;     // the map
  std::function<void()> show_notes;   // the notes (in the Mission-X window); build 87: open / close
  std::function<bool()> notes_open;   // build 87: lights the Notes button
  // build 85: a generated mission waiting for its next leg: the line to show ("" = none)
  std::function<std::string()> waiting_text;
  // build 86: "End now" (a generated mission): shown when can_end_now(); the result is "ended early"
  std::function<bool()> can_end_now;
  std::function<void()> end_now;
  // build 88: a question about the next leg (nullopt = none) and the pilot's answer (its index)
  std::function<std::optional<deck_question>()> question;
  std::function<void(int)>                      answer;

private:
  std::size_t activity_signature_cai() const;
  void        ui_details_cai();

  mx::engine::flight_session_cai& m_flight;
  mx::settings::settings_data&    m_settings;
  std::filesystem::path           m_saves_folder;
  mx::sim::dataref_registry_cai*  m_datarefs{ nullptr };
  std::string                     m_saved_note;
  bool                            m_in_vr{ false };
  bool                            m_main_open{ false };
  bool                            m_main_closed_now{ false };   // fix1: the Mission-X window just closed
  bool                            m_details{ false };
  bool m_card_folded{ false };   // 108 fix9: the Flight page card folded to its title line (this session)
  std::size_t                     m_signature{ 0 };
  double                          m_activity_at{ 0.0 };   // the last new thing (ui clock)
  double                          m_hover_at{ 0.0 };      // the mouse was over the deck
  double                          m_stop_armed_at{ -100.0 };
  double                          m_end_armed_at{ -100.0 };   // build 86
  float                           m_last_group_w{ 0.0f };     // 97 fix10: Stop + End now's real width (last frame)
  bool                            m_show_info{ false };       // build 99: the description card (closed at first)
  std::string                     m_info_leg;                 // build 99: the leg the texts below belong to
  std::string                     m_info_mission;
  std::string                     m_info_leg_txt;
  float                           m_content_height{ 0.0f };   // build 88: the floating deck's content
  double                          m_preview_until{ 0.0 };     // 88 fix2
};

} // namespace mx::ui
