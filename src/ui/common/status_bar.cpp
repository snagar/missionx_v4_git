// =====================================================================================
// ui/common/status_bar.cpp
// Developer: Snagar.Dev
// build 80: see status_bar.hpp.
// =====================================================================================

#include "ui/common/status_bar.hpp"

#include <algorithm>
#include <cmath>

#include <IconsFontAwesome5.h>
#include <fmt/format.h>
#include <imgui.h>

#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"

namespace mx::ui
{
namespace
{
constexpr float k_bar_line_gap  = 3.0f;
constexpr float k_bar_padding_y = 5.0f;

std::string elapsed_text_cai(double seconds)
{
  const int total = static_cast<int>(seconds);
  return fmt::format("{}:{:02}", total / 60, total % 60);
}

int lines_of_cai(const mx::util::status_view& view, bool has_idle_text)
{
  const int lines = view.line_count();
  return lines > 0 ? std::min(lines, k_status_bar_max_lines) : (has_idle_text ? 1 : 0);
}

void ui_history_popup_cai(mx::util::status_board_cai& board)
{
  if (!ImGui::BeginPopup("##status_history"))
    return;
  // build 91: a fixed warm dark panel with warm bright text (the same in every theme)
  ImGui::PushStyleColor(ImGuiCol_ChildBg, k_history_bg);
  ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, ImGui::GetFontSize() * 0.4f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(ImGui::GetFontSize() * 0.7f, ImGui::GetFontSize() * 0.5f));
  ImGui::BeginChild("##history_list", ImVec2(ImGui::GetFontSize() * 34.0f, ImGui::GetFontSize() * 16.0f), ImGuiChildFlags_AlwaysUseWindowPadding);
  ImGui::TextColored(k_history_info, "Last messages");
  ImGui::PushStyleColor(ImGuiCol_Separator, k_history_time);
  ImGui::Separator();
  ImGui::PopStyleColor();
  const auto   history = board.history_cai();
  const double now     = board.now_sec_cai();
  if (history.empty())
    ImGui::TextColored(k_history_time, "No messages yet.");
  for (auto entry = history.rbegin(); entry != history.rend(); ++entry)
  {
    const ImVec4& color = entry->kind == mx::util::status_kind::warning ? k_history_warn
                          : entry->kind == mx::util::status_kind::error  ? k_history_error
                                                                         : k_history_info;
    ImGui::TextColored(k_history_time, "%s ago", elapsed_text_cai(now - entry->at_sec).c_str());
    ImGui::SameLine();
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(color, "%s", entry->text.c_str());
    ImGui::PopTextWrapPos();
  }
  ImGui::EndChild();
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor();
  ImGui::EndPopup();
}
} // namespace

float status_bar_height_cai(const mx::util::status_view& view, bool has_idle_text)
{
  const int lines = lines_of_cai(view, has_idle_text);
  if (lines == 0)
    return 0.0f;
  return static_cast<float>(lines) * ImGui::GetFrameHeight() + static_cast<float>(lines - 1) * k_bar_line_gap + k_bar_padding_y * 2.0f;
}

void ui_status_bar_cai(const mx::util::status_view& view, const std::string& idle_text, mx::util::status_board_cai& board)
{
  const float height = status_bar_height_cai(view, !idle_text.empty());
  if (height <= 0.0f)
    return;
  const auto& pal = theme::palette_cai();
  ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.bar_bg);
  ImGui::PushStyleColor(ImGuiCol_Text, pal.bar_text);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(ImGui::GetStyle().FramePadding.x * 1.5f, k_bar_padding_y));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, k_bar_line_gap));
  if (ImGui::BeginChild("##status_bar", ImVec2(0.0f, height), ImGuiChildFlags_AlwaysUseWindowPadding,
                        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
  {
    // the top line in the theme's accent
    const ImVec2 top = ImGui::GetWindowPos();
    ImGui::GetWindowDrawList()->AddRectFilled(top, ImVec2(top.x + ImGui::GetWindowWidth(), top.y + 2.0f), ImGui::GetColorU32(pal.bar_line));
    const float right_edge = ImGui::GetContentRegionMax().x;
    bool        any        = false;
    if (view.job)
    {
      any = true;
      ImGui::AlignTextToFramePadding();
      static constexpr const char* k_spinner[] = { "|", "/", "-", "\\" };
      const auto frame = static_cast<std::size_t>(ImGui::GetTime() * 8.0) % std::size(k_spinner);
      // build 86 fix3: the spinner turns in a box of fixed width ("|" is narrower than "-"), so
      // the text after it never moves
      const float  slot  = ImGui::CalcTextSize("W").x;
      const ImVec2 at    = ImGui::GetCursorScreenPos();
      const float  glyph = ImGui::CalcTextSize(k_spinner[frame]).x;
      ImGui::GetWindowDrawList()->AddText(ImVec2(at.x + (slot - glyph) * 0.5f, at.y + ImGui::GetStyle().FramePadding.y), ImGui::GetColorU32(pal.bar_line),
                                          k_spinner[frame]);
      ImGui::Dummy(ImVec2(slot, ImGui::GetFrameHeight()));
      ImGui::SameLine();
      ImGui::TextUnformatted(view.job->task.c_str());
      if (!view.job->stage.empty())
      {
        ImGui::SameLine();
        ImGui::TextColored(pal.bar_dim, "%s", view.job->stage.c_str());
      }
      if (view.other_jobs > 0)
      {
        ImGui::SameLine();
        ImGui::TextColored(pal.bar_dim, "(+%d more)", view.other_jobs);
      }
      const std::string time   = elapsed_text_cai(view.job->elapsed_sec);
      const char*       cancel = view.job->cancel_asked ? "Stopping..." : "Cancel";
      const float       want   = ImGui::CalcTextSize(time.c_str()).x + (view.job->can_cancel ? ImGui::CalcTextSize(cancel).x + ImGui::GetStyle().FramePadding.x * 2.0f + ImGui::GetStyle().ItemSpacing.x : 0.0f);
      ImGui::SameLine(std::max(ImGui::GetCursorPosX() + ImGui::GetStyle().ItemSpacing.x, right_edge - want));
      ImGui::TextColored(pal.bar_dim, "%s", time.c_str());
      if (view.job->can_cancel)
      {
        ImGui::SameLine();
        ImGui::BeginDisabled(view.job->cancel_asked);
        if (ImGui::Button(fmt::format("{}##job_cancel", cancel).c_str()))
          board.cancel_job_cai(view.job->id);
        ImGui::EndDisabled();
      }
    }
    if (view.info)
    {
      any = true;
      ImGui::AlignTextToFramePadding();
      ImGui::TextColored(theme::k_saved, "%s", ICON_FA_CHECK);
      ImGui::SameLine();
      ImGui::TextColored(pal.bar_dim, "%s", view.info->text.c_str());
    }
    if (view.warn)
    {
      any = true;
      const ImVec4& color = view.warn->kind == mx::util::status_kind::error ? theme::k_error : pal.bar_warn;
      ImGui::AlignTextToFramePadding();
      ImGui::TextColored(color, "%s", ICON_FA_EXCLAMATION_TRIANGLE);
      ImGui::SameLine();
      ImGui::TextColored(color, "%s", view.warn->text.c_str());
    }
    if (!any)
    {
      ImGui::AlignTextToFramePadding();
      ImGui::TextColored(pal.bar_dim, "%s", idle_text.c_str());
    }
    // "Last messages" at the right of the last line
    {
      const char* label = ICON_FA_HISTORY "##status_history_button";
      const float width = ImGui::GetFrameHeight();
      ImGui::SameLine(std::max(ImGui::GetCursorPosX(), right_edge - width));
      ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
      if (ImGui::Button(label, ImVec2(width, 0.0f)))
        ImGui::OpenPopup("##status_history");
      ImGui::PopStyleColor();
      if (ImGui::IsItemHovered())
        ui_tooltip_cai("Last messages (the newest first)");
      ImGui::PushStyleColor(ImGuiCol_Text, theme::k_text);
      ui_history_popup_cai(board);
      ImGui::PopStyleColor();
    }
  }
  ImGui::EndChild();
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor(2);
}

} // namespace mx::ui
