#pragma once
// =====================================================================================
// ui/common/widgets.hpp
// Developer: Snagar.Dev
//
// Role:
//   Reusable ImGui widgets and popups, shared by all screens (ported from Shared Cockpit).
//   Functions that draw UI start with "ui_", popups with "ui_popup_". They work on the
//   current ImGui context, so any window host (ImgWindow in X-Plane, the test app's
//   GLFW window) can use them.
// =====================================================================================

#include <functional>
#include <optional>
#include <string>

#include <imgui.h>

#include "core/sim/sim_interface.hpp"
#include "ui/common/theme.hpp"

namespace mx::ui
{

// The running version and build in small grey text: "v4.0.0 build 1 (abc1234, 2026-12-10 00:55)".
void ui_version_line_cai();

// A tooltip with the help font size, wrapped. Call after the item, when it is hovered.
// build 54: timed and stationary (ImGee TimedTooltip): it shows after the mouse rests
// k_tooltip_delay_frames, stays put, hides after the chosen time (build 77: set_tooltip_time_cai).
inline constexpr int         k_tooltip_delay_frames  = 25;    // about 0.4 s
inline constexpr float       k_tooltip_wrap_px       = 360.0f;
inline constexpr const char* k_default_tooltip_style = "yellow_black";
void ui_tooltip_cai(const char* text);
void ui_tooltip_now_cai(const char* text);   // the same with almost no delay
// "yellow_black" (yellow text on black, default), "blue" (white on blue), "note" (black on pale yellow)
// build 77: how long a tooltip stays: "short", "normal", "longer", "long" (settings tooltip_time)
inline constexpr const char* k_tooltip_time_keys[]   = { "short", "normal", "longer", "long" };
inline constexpr const char* k_tooltip_time_labels[] = { "Short (5 s)", "Normal (8 s)", "Longer (12 s)", "Long (20 s)" };
inline constexpr int         k_tooltip_seconds[]     = { 5, 8, 12, 20 };
void set_tooltip_time_cai(const std::string& time_key);
// build 78: the clock tooltips are timed with, in seconds (X-Plane: XPLMGetElapsedTime; the
// default is std::chrono::steady_clock). nullptr = the default.
using ui_clock_fn = double (*)();
// build 79: is the window being drawn now in VR? (X-Plane windows set it each frame)
void set_ui_in_vr_cai(bool in_vr);
bool ui_in_vr_cai();
// build 82: the mouse in the drawn window's ImGui space even when it is outside the window.
// ImgWindow clears io.MousePos once the mouse leaves the window, so a drag (the map's pan)
// stopped at the edge. X-Plane windows set a source each frame (the global mouse minus the
// window's corner); without one (the test app) io.MousePos is used. nullopt = not known.
using ui_mouse_outside_fn = std::function<std::optional<ImVec2>()>;
void                  set_ui_mouse_outside_cai(ui_mouse_outside_fn source);
std::optional<ImVec2> ui_mouse_anywhere_cai();
// build 79: the computer's local time ("14:05") and the sim's ("Sim 09:30 local, 07:30Z") for the
// status bars; the sim part comes from the host (set_sim_time_text_cai), "" when not known
void set_sim_time_text_cai(std::string text);
const std::string& sim_time_text_cai();
std::string os_time_text_cai();
// "Sim 09:30L 07:30Z" from the sim's time of day ("" when nothing)
std::string sim_time_text_from_cai(const std::optional<mx::sim::sim_interface_cai::time_of_day>& time);
// draws "PC 14:05 | Sim 09:30L 07:30Z" (dim); returns its width when measure_only
float ui_clock_text_cai(bool measure_only = false);
// 100 fix1: what the header's clock text shows (Settings > Appearance): the frame rate, the PC time, the sim time
void set_clock_parts_cai(bool fps, bool pc_time, bool sim_time);
void set_ui_clock_cai(ui_clock_fn clock);
double ui_clock_now_cai();   // build 79: that clock now
void set_tooltip_style_cai(const std::string& style);

// Disabled "(?)" marker; hovering it shows `desc`, wrapped inside the window.
void ui_help_marker_cai(const char* desc);   // desc nullptr or "" = nothing drawn
// A small square button that is just its icon, a row high: a background
// on hover / press, or always when `lit`; grey and not clickable when not `enabled`.
// A light rounded box around the fields a checkbox reveals (build 36: the offset's bearing /
// distance / wing span), so they read as one group. begin ... end draw the box behind.
void ui_group_box_begin_cai();
void ui_group_box_end_cai();

inline constexpr float k_disabled_icon_alpha = 0.3f;   // a disabled icon button's glyph (build 36)

// The width ui_icon_button_cai() uses for "icon": square, or wider for two glyphs (build 34).
float ui_icon_button_width_cai(const char* icon);
bool ui_icon_button_cai(const char* id, const char* icon, const ImVec4& color = theme::k_button, bool lit = false,
                        bool enabled = true);
// A small rounded badge with short text.
void ui_badge_cai(const char* text, const ImVec4& color, const ImVec4& text_color = theme::k_text_on_color);
// `text` cut with "..." to fit `width` pixels.
std::string ui_fit_text_cai(const std::string& text, float width);
// An on / off icon button with a tick / cross badge. True when switched (`on` is flipped).
bool ui_icon_toggle_cai(const char* id, const char* icon, bool& on);
// 97 fix8: "pin the size": an "A" with a small pin over its top-right corner. On: the pin is green
// on a light patch. True when clicked.
inline constexpr float k_pin_size_glyph_scale = 0.6f;   // the pin, against the "A"
bool ui_pin_size_button_cai(const char* id, bool on);
// "— Title (?) ———": a SeparatorText with a help marker after the title.
// A collapsing header in the button blue (the "chosen" colour is green).
bool ui_collapsing_header_cai(const char* label);

// The text size choice (Small / Normal / Large / Extra large). True when it changed.
bool ui_text_size_combo_cai(const char* id, int& text_size);

// build 44: an orange frame around the active window (call inside the window, after its
// content). "active": the window X-Plane has in front (plugin), or the focused window (test app).
void ui_active_window_frame_cai(bool active);

// build 46: a shortened text keeps at least this many characters after its leading icons
inline constexpr std::size_t k_ellipsis_min_chars = 10;

// build 45: a thin vertical line between groups of toolbar buttons (call between two
// SameLine items: it adds its own SameLine after it).
void ui_toolbar_separator_cai();

void ui_separator_help_cai(const char* title, const char* help, bool bold = false);   // bold: drawn twice, 1 px apart; help nullptr = no (?)

// Button with its own background colour (hover / pressed shades derived from it), white
// caption. Disabled = grey, not clickable. Returns true when pressed.
bool ui_color_button_cai(const char* label, const ImVec2& size, const ImVec4& color, bool enabled = true);

// The standard blue button, which can be disabled.
bool ui_button_cai(const char* label, const ImVec2& size = ImVec2(0, 0), bool enabled = true);
// The Donate button: a Ko-fi / PayPal choice that opens the page in the browser;
// copies the link when it cannot.
// `small`: one text line high (the Connect page). `id` keeps two buttons on one page apart.
void ui_donate_button_cai(const char* id, const ImVec2& size = ImVec2(0, 0), bool small = false);

// Full-width coloured strip with wrapped text (status line). `height` 0 = fit the text.
void ui_status_strip_cai(const std::string& text, const ImVec4& bg, const ImVec4& text_color, float width = 0.0f,
                         float height = 0.0f);

// Text centred in the remaining width.
void ui_centered_text_cai(const char* text);

// Text wrapped at the window edge, optionally coloured.
void ui_wrapped_text_cai(const std::string& text, const ImVec4* color = nullptr);



// build 67 fix1: a child window that floats over others (map cards, the airport card) at
// `at`. ImGui draws a child's background, border and scrollbar on its PARENT (under every
// other child) when it does not overlap the child begun just before it (an optimisation, see
// ImGui issue #4493), so a later card's text showed over an earlier card while its background
// stayed under it. A first, empty child with the same place and size (no inputs, nothing
// drawn) makes them overlap, so the card draws all of itself on its own layer, in submission
// order. Use it with ImGui::EndChild() as BeginChild.
// 97 fix1: while set, floating children stay inside this area (the map's drawing area)
void set_floating_area_cai(ImVec2 min, ImVec2 max);
void clear_floating_area_cai();
void set_floating_free_cai(bool free);
// 97 fix4: around a free floating card (begin ... EndChild): it is cut at the map area (a child
// window is clipped by its parent's clip rect when it begins), so it never covers the tool row
void ui_push_map_clip_cai();
void ui_pop_map_clip_cai();   // 97 fix3: the next floating child only: not limited to the area
bool ui_begin_floating_child_cai(const char* id, ImVec2 at, ImVec2 size, ImGuiChildFlags child_flags, ImGuiWindowFlags window_flags);

// One line of text no wider than `max_width`, shortened in the middle when needed.
// 108 fix8: cut at the end ("San Francisco Int..."), never in the middle; the whole text in a tooltip
void ui_text_ellipsis_cai(const std::string& text, float max_width, const ImVec4* color = nullptr);

// `text` shortened in the middle ("Cessna_172SP_G1...n_v2.acf") to fit `max_width`.
std::string ellipsis_middle_cai(const std::string& text, float max_width);

// A numbered step: round badge (blue = now, green check = done, grey = not yet),
// the title, an optional help marker and a separator.
void ui_step_title_cai(int number, const char* title, bool done, bool current, const char* help = nullptr);

// Width that makes `count` items fill the rest of the line.
float ui_fill_width_cai(int count, float reserve = 0.0f);

// A vertical line between groups of icon buttons on one row (FIXES D66, fix1: darker and
// 2 px; it takes the place of the normal gap, so the row is no wider than without it).
// Call it after a button; the next button follows on the same row. "at_x" >= 0: the
// divider starts there (window x), e.g. to push the next group to the right;
// ui_toolbar_divider_width_cai() is its whole width.
inline constexpr float k_toolbar_divider_gap   = 3.0f;
inline constexpr float k_toolbar_divider_thick = 2.0f;
void ui_toolbar_divider_cai(float at_x = -1.0f);
inline float ui_toolbar_divider_width_cai() { return 2.0f * k_toolbar_divider_gap + k_toolbar_divider_thick; }

// The room the window's own minimize button takes at the top right of the first row
// (FIXES D62): a panel puts its own top-right buttons left of it. 0 when there is none
// (the test app, VR, popped out, minimized). xp_window sets it around each panel draw.
float ui_top_right_reserve_cai();
void  set_top_right_reserve_cai(float width);

// A small rounded label with a coloured background (category / grade chip).
void ui_chip_cai(const char* text, const ImVec4& bg);

// Width of ui_chip_cai(text).
float chip_width_cai(const char* text);

// Three-state checkbox: all ticked, none, or some (drawn with a dash, orange).
// `locked` draws it grey and not clickable. Returns true when clicked.
enum class tri_state { none, some, all };
bool ui_tristate_box_cai(const char* id, tri_state state, bool locked);

// Positions and sizes the next popup inside the current window (call before BeginPopupModal).
void ui_popup_center_next_cai();

// The answer of a confirm popup.
enum class confirm_result { none, yes, no };

// "Are you sure" popup: a message with a Yes and a No button. Open it with
// ImGui::OpenPopup(id) and call it every frame; it returns yes / no once, when a button is
// pressed. "danger": the Yes button is red (for Discard, Delete, ...).
confirm_result ui_popup_confirm_cai(const char* id, const std::string& message, const char* yes_label,
                                    const char* no_label, bool danger = false);

// A message with a single Close button. Open it with ImGui::OpenPopup(id), call every frame.
void ui_popup_message_cai(const char* id, const std::string& message, const char* close_label = "Close");

// build 89 fix1: a small delete button that needs a second click within k_delete_arm_sec
// ("Delete? click again"). "key" names the row; "armed_key" / "armed_at" are the caller's state.
// True on the second click. "blocked_why" set: shown disabled, the reason in its tooltip.
inline constexpr double k_delete_arm_sec = 4.0;
bool ui_delete_button_cai(const std::string& key, std::string& armed_key, double& armed_at, const std::string& blocked_why = {});

} // namespace mx::ui
