// =====================================================================================
// ui/common/notes_panel.cpp
// Developer: Snagar.Dev
// build 79: see notes_panel.hpp.
// =====================================================================================

#include "ui/common/notes_panel.hpp"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <sstream>
#include <system_error>

#include <IconsFontAwesome5.h>
#include <fmt/format.h>
#include <imgui_internal.h>   // the host's CursorMaxPos: the card never makes the host scroll
#include <imgui_markdown_ext.h>   // ImGee Markdown (BSD 3-Clause), ImgWindow contrib
#include <misc/cpp/imgui_stdlib.h>

#include "core/log/log.hpp"
#include "core/settings/settings.hpp"
#include "core/util/utf8_path.hpp"
#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"

namespace mx::ui
{
namespace
{
constexpr const char* k_view_keys[]   = { "editor", "preview", "both" };
constexpr const char* k_view_icons[]  = { ICON_FA_PEN, ICON_FA_EYE, ICON_FA_COLUMNS };   // fix2: small icon buttons
constexpr const char* k_view_ids[]    = { "##notes_editor", "##notes_preview_view", "##notes_both" };
constexpr const char* k_view_tips[]   = { "Editor: write the notes (Markdown)", "Preview: read the notes as formatted text",
                                          "Both: the editor and the preview (side by side when wide, else one above the other)" };
constexpr notes_view  k_views[]       = { notes_view::editor, notes_view::preview, notes_view::both };
constexpr float       k_grip_px       = 14.0f;

long long elapsed_ms_cai(std::chrono::steady_clock::time_point start)
{
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
}
} // namespace

notes_panel_cai& notes_cai()
{
  static notes_panel_cai notes;
  return notes;
}

std::map<std::string, notes_view, std::less<>> parse_notes_views_cai(std::string_view text)
{
  std::map<std::string, notes_view, std::less<>> views;
  std::size_t                                     start = 0;
  while (start < text.size())
  {
    const std::size_t end   = std::min(text.find(';', start), text.size());
    const auto        entry = text.substr(start, end - start);
    const std::size_t equal = entry.find('=');
    if (equal != std::string_view::npos)
    {
      const auto host = entry.substr(0, equal);
      const auto key  = entry.substr(equal + 1);
      for (std::size_t index = 0; index < std::size(k_view_keys); ++index)
        if (key == k_view_keys[index] && !host.empty())
          views[std::string(host)] = k_views[index];
    }
    start = end + 1;
  }
  return views;
}

std::string notes_views_text_cai(const std::map<std::string, notes_view, std::less<>>& views)
{
  std::string text;
  for (const auto& [host, view] : views)
  {
    if (!text.empty())
      text += ';';
    text += host + "=" + k_view_keys[static_cast<int>(view)];
  }
  return text;
}

void notes_panel_cai::set_file_cai(std::filesystem::path file)
{
  m_file   = std::move(file);
  m_loaded = false;
}

notes_view notes_panel_cai::view_cai(std::string_view host) const
{
  if (m_settings != nullptr)
  {
    const auto views = parse_notes_views_cai(m_settings->notes_views);
    if (const auto found = views.find(host); found != views.end())
      return found->second;
  }
  return ui_in_vr_cai() ? notes_view::preview : notes_view::both;
}

void notes_panel_cai::set_view_cai(std::string_view host, notes_view view)
{
  if (m_settings == nullptr)
    return;
  auto views                 = parse_notes_views_cai(m_settings->notes_views);
  views[std::string(host)]   = view;
  m_settings->notes_views    = notes_views_text_cai(views);
}

void notes_panel_cai::toggle_in_cai(std::string_view host)
{
  if (m_owner == host)
  {
    close_cai();
    return;
  }
  if (!m_loaded)
    load_cai();
  if (!m_owner.empty())
    LOG_DEBUG("ui: notes: moved from \"{}\" to \"{}\"", m_owner, host);
  m_owner      = std::string(host);
  m_last_owner = m_owner;
}

void notes_panel_cai::close_cai()
{
  save_if_dirty_cai();
  m_owner.clear();
}

void notes_panel_cai::save_if_dirty_cai()
{
  if (m_dirty)
    save_cai();
}

void notes_panel_cai::load_cai()
{
  m_loaded = true;
  m_dirty  = false;
  const auto      start = std::chrono::steady_clock::now();
  std::error_code error;
  if (m_file.empty() || !std::filesystem::exists(m_file, error))
  {
    m_text = k_notes_first_text;
    LOG_INFO("ui: notes: no file yet at \"{}\": starting a new one", mx::util::to_utf8_cai(m_file));
    return;
  }
  std::ifstream     in(m_file, std::ios::binary);
  std::stringstream buffer;
  buffer << in.rdbuf();
  m_text = buffer.str();
  LOG_INFO("ui: notes: read {} bytes from \"{}\" in {} ms", m_text.size(), mx::util::to_utf8_cai(m_file), elapsed_ms_cai(start));
}

void notes_panel_cai::set_markdown_fonts_cai(ImFont* regular, ImFont* bold, ImFont* bold_italic)
{
  m_font_regular     = regular;
  m_font_bold        = bold;
  m_font_bold_italic = bold_italic;
}

void notes_panel_cai::ui_markdown_cai(const std::string& text) const
{
  // the regular font is the window's when not set; bold falls back to it (never "no font")
  ImFont* const regular = m_font_regular != nullptr ? m_font_regular : ImGui::GetFont();
  ImFont* const bold    = m_font_bold != nullptr ? m_font_bold : regular;
  ImGui::MarkdownConfig config;
  config.regularFont    = regular;
  config.boldFont       = bold;
  config.boldItalicFont = m_font_bold_italic != nullptr ? m_font_bold_italic : bold;
  config.h1Font         = bold;
  config.h2Font         = bold;
  config.h3Font         = bold;
  for (auto& heading : config.headingFormats)
    heading.font = bold;
  ImGui::MarkdownExt(text, &config);
}

bool notes_panel_cai::sync_scroll_cai() const
{
  return m_settings == nullptr || m_settings->notes_sync_scroll;
}

bool notes_panel_cai::save_cai()
{
  if (m_file.empty())
    return false;
  const auto      start = std::chrono::steady_clock::now();
  std::error_code error;
  std::filesystem::create_directories(m_file.parent_path(), error);
  // written next to it first, then put in place: a stop in the middle never loses the notes
  auto temp = m_file;
  temp += ".tmp";
  {
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    out << m_text;
    if (!out)
    {
      LOG_WARN("ui: notes: could not write \"{}\"", mx::util::to_utf8_cai(temp));
      return false;
    }
  }
  std::filesystem::rename(temp, m_file, error);
  if (error)
  {
    LOG_WARN("ui: notes: could not save \"{}\": {}", mx::util::to_utf8_cai(m_file), error.message());
    return false;
  }
  m_dirty    = false;
  m_saved_at = ui_clock_now_cai();
  LOG_DEBUG("ui: notes: saved {} bytes to \"{}\" in {} ms", m_text.size(), mx::util::to_utf8_cai(m_file), elapsed_ms_cai(start));
  return true;
}

void notes_panel_cai::ui_toggle_button_cai(std::string_view host, bool icon_only)
{
  const bool  open  = is_open_in_cai(host);
  const char* label = icon_only ? ICON_FA_STICKY_NOTE "##notes_toggle" : ICON_FA_STICKY_NOTE " Notes##notes_toggle";
  if (open)
    ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
  if (ui_button_cai(label))
    toggle_in_cai(host);
  if (open)
    ImGui::PopStyleColor();
  if (ImGui::IsItemHovered())
    ui_tooltip_cai(open ? "Close the notes" : "Notes: your own text (Markdown), one file for every window. Opening it here hides it elsewhere.");
}

void notes_panel_cai::ui_editor_cai(ImVec2 size)
{
  ImGuiWindow* const parent      = ImGui::GetCurrentWindow();
  const int          child_count = parent->DC.ChildWindows.Size;
  if (ImGui::InputTextMultiline("##notes_edit", &m_text, size, ImGuiInputTextFlags_AllowTabInput))
  {
    m_dirty     = true;
    m_edited_at = ui_clock_now_cai();
  }
  if (ImGui::IsItemDeactivated())
    save_if_dirty_cai();
  // fix2: the editor's scroll (its text area is the child window it just added)
  if (!m_syncing || parent->DC.ChildWindows.Size <= child_count)
    return;
  ImGuiWindow* const area = parent->DC.ChildWindows.back();
  m_editor_can_scroll     = area->ScrollMax.y > 0.0f;
  if (!m_editor_can_scroll || !m_preview_can_scroll)
  {
    m_editor_scroll = -1.0f;   // fix3: sync starts again from where each side is (no jump)
    m_editor_scroll_to.reset();
    return;
  }
  if (m_editor_scroll_to)
  {
    ImGui::SetScrollY(area, *m_editor_scroll_to * area->ScrollMax.y);
    m_editor_scroll = *m_editor_scroll_to;
    m_editor_scroll_to.reset();
    return;
  }
  const float fraction = area->ScrollMax.y > 0.0f ? area->Scroll.y / area->ScrollMax.y : 0.0f;
  if (m_editor_scroll >= 0.0f && std::abs(fraction - m_editor_scroll) > k_notes_scroll_epsilon)
    m_preview_scroll_to = fraction;   // the editor moved: the preview follows
  m_editor_scroll = fraction;
}

void notes_panel_cai::ui_preview_cai(ImVec2 size)
{
  if (ImGui::BeginChild("##notes_preview", size, ImGuiChildFlags_Borders))
  {
    ui_markdown_cai(m_text);
    // fix2: the preview's scroll
    m_preview_can_scroll = ImGui::GetScrollMaxY() > 0.0f;
    if (m_syncing && (!m_editor_can_scroll || !m_preview_can_scroll))
    {
      m_preview_scroll = -1.0f;   // fix3: a side with no scrollbar: each scrolls on its own
      m_preview_scroll_to.reset();
    }
    else if (m_syncing)
    {
      if (m_preview_scroll_to)
      {
        ImGui::SetScrollY(*m_preview_scroll_to * ImGui::GetScrollMaxY());
        m_preview_scroll = *m_preview_scroll_to;
        m_preview_scroll_to.reset();
      }
      else
      {
        const float max      = ImGui::GetScrollMaxY();
        const float fraction = max > 0.0f ? ImGui::GetScrollY() / max : 0.0f;
        if (m_preview_scroll >= 0.0f && std::abs(fraction - m_preview_scroll) > k_notes_scroll_epsilon)
          m_editor_scroll_to = fraction;   // the preview moved: the editor follows
        m_preview_scroll = fraction;
      }
    }
  }
  ImGui::EndChild();
}

void notes_panel_cai::ui_body_cai(notes_view view, ImVec2 size)
{
  const float spacing = ImGui::GetStyle().ItemSpacing.x;
  m_syncing           = view == notes_view::both && sync_scroll_cai();
  if (!m_syncing)
  {
    m_editor_scroll = m_preview_scroll = -1.0f;
    m_editor_scroll_to.reset();
    m_preview_scroll_to.reset();
  }
  switch (view)
  {
    case notes_view::editor: ui_editor_cai(size); break;
    case notes_view::preview: ui_preview_cai(size); break;
    case notes_view::both:
      if (size.x >= k_notes_side_by_side_em * ImGui::GetFontSize())
      {
        const float half = (size.x - spacing) * 0.5f;
        ui_editor_cai(ImVec2(half, size.y));
        ImGui::SameLine();
        ui_preview_cai(ImVec2(half, size.y));
      }
      else
      {
        const float half = (size.y - ImGui::GetStyle().ItemSpacing.y) * 0.5f;
        ui_editor_cai(ImVec2(size.x, half));
        ui_preview_cai(ImVec2(size.x, half));
      }
      break;
  }
}

std::optional<std::pair<ImVec2, ImVec2>> notes_panel_cai::ui_card_cai(std::string_view host)
{
  if (!is_open_in_cai(host))
    return std::nullopt;
  if (!m_loaded)
    load_cai();
  if (m_dirty && ui_clock_now_cai() - m_edited_at > k_notes_autosave_sec && !ImGui::IsAnyItemActive())
    save_cai();

  ImGuiWindow* host_window = ImGui::GetCurrentWindow();
  const ImVec2 saved_max   = host_window->DC.CursorMaxPos;
  const ImVec2 saved_pos   = ImGui::GetCursorScreenPos();
  const ImVec2 win_pos     = ImGui::GetWindowPos();
  const ImVec2 win_size    = ImGui::GetWindowSize();
  const float  font        = ImGui::GetFontSize();
  const ImVec2 min_size(k_notes_min_width_em * font, k_notes_min_height_em * font);

  auto [place_it, added] = m_places.try_emplace(std::string(host));
  card_place& place      = place_it->second;
  if (place.offset.x < 0.0f)
  {
    place.size   = ImVec2(std::max(min_size.x, win_size.x * k_notes_card_width_frac), std::max(min_size.y, win_size.y * k_notes_card_height_frac));
    place.offset = ImVec2(std::max(0.0f, win_size.x - place.size.x - font), font * 3.0f);
  }
  // kept inside the host
  place.size.x   = std::clamp(place.size.x, min_size.x, std::max(min_size.x, win_size.x));
  place.size.y   = std::clamp(place.size.y, min_size.y, std::max(min_size.y, win_size.y));
  place.offset.x = std::clamp(place.offset.x, 0.0f, std::max(0.0f, win_size.x - place.size.x));
  place.offset.y = std::clamp(place.offset.y, 0.0f, std::max(0.0f, win_size.y - place.size.y));

  const ImVec2 at(win_pos.x + place.offset.x, win_pos.y + place.offset.y);
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_WindowBg));
  ImGui::PushStyleColor(ImGuiCol_Border, theme::k_changed);
  const bool shown = ui_begin_floating_child_cai("##notes_card", at, place.size, ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding,
                                                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
  ImGui::PopStyleColor(2);
  if (shown)
  {
    // the title row: drag it to move the card. fix2: small icon buttons with tooltips
    const ImVec2 title_at = ImGui::GetCursorScreenPos();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(ICON_FA_STICKY_NOTE);
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("Notes: saved by themselves (a few seconds after you stop typing, when you click outside the "
                     "editor, on close). Drag this row to move the card; the corner grip resizes it.");
    ImGui::SameLine();
    if (m_dirty)
    {
      ImGui::TextColored(theme::k_changed, "%s", ICON_FA_CIRCLE);
      if (ImGui::IsItemHovered())
        ui_tooltip_cai("Not saved yet: saved a few seconds after you stop typing, when you click outside the editor, or on close");
    }
    else if (ui_clock_now_cai() - m_saved_at < k_notes_saved_note_sec)
    {
      ImGui::TextColored(theme::k_saved, "%s", ICON_FA_CHECK);
      if (ImGui::IsItemHovered())
        ui_tooltip_cai("Saved");
    }
    else
      ImGui::Dummy(ImVec2(ImGui::GetFontSize(), 1.0f));
    notes_view view = view_cai(host);
    for (std::size_t index = 0; index < std::size(k_views); ++index)
    {
      ImGui::SameLine();
      if (ui_icon_button_cai(k_view_ids[index], k_view_icons[index], theme::k_button, view == k_views[index]))
      {
        view = k_views[index];
        set_view_cai(host, view);
      }
      if (ImGui::IsItemHovered())
        ui_tooltip_cai(k_view_tips[index]);
    }
    if (view == notes_view::both && m_settings != nullptr)
    {
      ImGui::SameLine();
      const bool possible = m_editor_can_scroll && m_preview_can_scroll;   // fix3
      if (!possible)
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.5f);
      if (ui_icon_button_cai("##notes_sync", ICON_FA_LINK, theme::k_button, m_settings->notes_sync_scroll))
        m_settings->notes_sync_scroll = !m_settings->notes_sync_scroll;
      if (!possible)
        ImGui::PopStyleVar();
      if (ImGui::IsItemHovered())
        ui_tooltip_cai(!m_settings->notes_sync_scroll ? "The editor and the preview scroll on their own (click: together)"
                       : possible ? "The editor and the preview scroll together (click: each on its own)"
                                  : "Scroll sync starts when both sides have a scrollbar; until then each scrolls on its own");
    }
    const float close_w = ui_icon_button_width_cai(ICON_FA_TIMES);
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetContentRegionMax().x - close_w));
    if (ui_icon_button_cai("##notes_close", ICON_FA_TIMES))
      close_cai();
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("Close the notes (they are saved)");
    // the drag area: the free part of the title row, under the items above
    {
      const ImVec2 after = ImGui::GetCursorScreenPos();
      ImGui::SetCursorScreenPos(title_at);
      ImGui::SetNextItemAllowOverlap();
      ImGui::InvisibleButton("##notes_drag", ImVec2(ImGui::GetContentRegionAvail().x, ImGui::GetFrameHeight()));
      if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f))
      {
        place.offset.x += ImGui::GetIO().MouseDelta.x;
        place.offset.y += ImGui::GetIO().MouseDelta.y;
      }
      ImGui::SetCursorScreenPos(after);
    }
    ImGui::Separator();
    ImVec2 body = ImGui::GetContentRegionAvail();
    body.y -= k_grip_px * 0.5f;
    ui_body_cai(view, ImVec2(std::max(1.0f, body.x), std::max(1.0f, body.y)));

    // the corner grip: drag to resize
    const ImVec2 card_min = ImGui::GetWindowPos();
    const ImVec2 card_max(card_min.x + place.size.x, card_min.y + place.size.y);
    ImGui::SetCursorScreenPos(ImVec2(card_max.x - k_grip_px, card_max.y - k_grip_px));
    ImGui::InvisibleButton("##notes_grip", ImVec2(k_grip_px, k_grip_px));
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f))
    {
      place.size.x += ImGui::GetIO().MouseDelta.x;
      place.size.y += ImGui::GetIO().MouseDelta.y;
    }
    if (ImGui::IsItemHovered() || ImGui::IsItemActive())
      ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNWSE);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImU32 grip = ImGui::GetColorU32(ImGui::IsItemActive() ? ImGuiCol_ResizeGripActive : ImGuiCol_ResizeGrip);
    draw->AddTriangleFilled(ImVec2(card_max.x - 2.0f, card_max.y - k_grip_px), ImVec2(card_max.x - 2.0f, card_max.y - 2.0f),
                            ImVec2(card_max.x - k_grip_px, card_max.y - 2.0f), grip);
  }
  ImGui::EndChild();
  const ImVec2 rect_min = ImGui::GetItemRectMin();
  const ImVec2 rect_max = ImGui::GetItemRectMax();
  // the host never scrolls because of the card
  // build 79 fix1: no SetCursorScreenPos "extends the window" check at the host's End():
  // the cursor goes back where it was, with no item after it (X-Plane asserted here)
  host_window->DC.CursorPos    = saved_pos;
  host_window->DC.CursorMaxPos = saved_max;
  host_window->DC.IsSetPos     = false;
  return std::make_pair(rect_min, rect_max);
}

} // namespace mx::ui
