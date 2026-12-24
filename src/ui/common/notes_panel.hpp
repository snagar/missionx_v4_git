#pragma once
// =====================================================================================
// ui/common/notes_panel.hpp
// Developer: Snagar.Dev
//
// Role:
//   build 79: the Notes card: one Markdown file (assets/notes.md) to write and read, shown as a
//   card inside a host window (the Designer, the Map, the Inspector, the Mission-X window).
//   - One text for every host; the card shows in ONE host at a time: opening it in another
//     host hides it in the first.
//   - Three views: Editor, Preview (ImGee Markdown), Both (side by side when wide, else
//     stacked). The view is kept per host in the settings (notes_views); in VR the first view
//     is Preview (typing there needs the VR keyboard).
//   - Saved a few seconds after the last change, when the editor loses focus and on close.
//   - The card can be moved (drag its title) and resized (the corner grip). It can lose focus
//     like the plate cards.
//   Never logs the notes' text, only sizes and times.
// =====================================================================================

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>

#include <imgui.h>

namespace mx::settings
{
struct settings_data;
}

namespace mx::ui
{

enum class notes_view
{
  editor,
  preview,
  both
};

inline constexpr const char* k_notes_file             = "notes.md";   // in the assets folder
inline constexpr double      k_notes_autosave_sec     = 3.0;          // after the last change
inline constexpr float       k_notes_card_width_frac  = 0.45f;        // the first size: part of the host
inline constexpr float       k_notes_card_height_frac = 0.60f;
inline constexpr float       k_notes_min_width_em     = 16.0f;        // the smallest card (x the font size)
inline constexpr float       k_notes_min_height_em    = 8.0f;
inline constexpr float       k_notes_side_by_side_em  = 36.0f;        // "Both" side by side from this width
inline constexpr double      k_notes_saved_note_sec   = 2.0;          // fix2: the "saved" check shows this long
inline constexpr float       k_notes_scroll_epsilon   = 0.002f;       // fix2: a smaller scroll change is not a scroll
inline constexpr const char* k_notes_first_text       = "# Notes\n\nWrite here. **Bold**, *italic*, lists with `-`, headers with `#`.\n";

class notes_panel_cai
{
public:
  // the file (call once at start); the settings keep the views per host
  void set_file_cai(std::filesystem::path file);
  void set_settings_cai(mx::settings::settings_data* settings) { m_settings = settings; }
  // fix2: the preview's fonts (regular, bold, bold italic; nullptr = the window's). Headings
  // and **bold** need the bold font: without it they drew nothing.
  void set_markdown_fonts_cai(ImFont* regular, ImFont* bold, ImFont* bold_italic);

  // fix2: draws Markdown with these fonts (the preview; tests)
  void ui_markdown_cai(const std::string& text) const;

  // is the card shown in this host?
  bool is_open_in_cai(std::string_view host) const { return m_owner == host; }
  // opens it in this host (hides it elsewhere), or closes it when it is open here
  void toggle_in_cai(std::string_view host);
  void close_cai();
  // the host that shows it ("" = none): the X-Plane command opens it in the last one
  const std::string& owner_cai() const { return m_owner; }
  const std::string& last_owner_cai() const { return m_last_owner; }

  // a toolbar button: "Notes" (highlighted when the card is open here)
  void ui_toggle_button_cai(std::string_view host, bool icon_only = false);

  // draws the card when it is open in this host: call at the end of the host's frame, in its
  // window. Returns the card's screen rectangle (min, max) when drawn (the map blocks it).
  std::optional<std::pair<ImVec2, ImVec2>> ui_card_cai(std::string_view host);

  // saves now when there are changes (the plugin's stop calls it)
  void save_if_dirty_cai();

  // for tests
  const std::string& text_cai() const { return m_text; }
  bool               is_dirty_cai() const { return m_dirty; }
  notes_view         view_cai(std::string_view host) const;
  void               set_view_cai(std::string_view host, notes_view view);

private:
  struct card_place
  {
    ImVec2 offset{ -1.0f, -1.0f };   // from the host window's top-left; < 0 = not placed yet
    ImVec2 size{ 0.0f, 0.0f };
  };

  void load_cai();
  bool save_cai();
  void ui_body_cai(notes_view view, ImVec2 size);
  void ui_editor_cai(ImVec2 size);
  void ui_preview_cai(ImVec2 size);
  bool sync_scroll_cai() const;

  std::filesystem::path             m_file;
  mx::settings::settings_data*      m_settings{ nullptr };
  std::string                       m_owner;
  std::string                       m_last_owner;
  std::string                       m_text;
  bool                              m_loaded{ false };
  bool                              m_dirty{ false };
  double                            m_edited_at{ 0.0 };
  double                            m_saved_at{ -100.0 };   // fix2: the "saved" check
  ImFont*                           m_font_regular{ nullptr };
  ImFont*                           m_font_bold{ nullptr };
  ImFont*                           m_font_bold_italic{ nullptr };
  // fix2: synced scrolling in "Both": the last scroll (0..1) of each side, -1 = not known
  float                             m_editor_scroll{ -1.0f };
  float                             m_preview_scroll{ -1.0f };
  std::optional<float>              m_editor_scroll_to;    // applied next frame
  std::optional<float>              m_preview_scroll_to;
  bool                              m_syncing{ false };
  // fix3: sync only while both sides have a scrollbar (last frame); else each scrolls on its own
  bool                              m_editor_can_scroll{ false };
  bool                              m_preview_can_scroll{ false };   // this frame draws "Both" with sync on
  std::map<std::string, card_place, std::less<>> m_places;
};

// the one Notes card of the plugin / test app
notes_panel_cai& notes_cai();

// "designer=both;map=preview" <-> per host views (settings notes_views)
std::map<std::string, notes_view, std::less<>> parse_notes_views_cai(std::string_view text);
std::string                                    notes_views_text_cai(const std::map<std::string, notes_view, std::less<>>& views);

} // namespace mx::ui
