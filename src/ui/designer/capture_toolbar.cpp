// =====================================================================================
// ui/designer/capture_toolbar.cpp
// Developer: Snagar.Dev
//
// Role:
//   Draws the Designer's toolbar window (see capture_toolbar.hpp).
//
// Flow of Reload:
//   no changes  -> open the file again (picks up edits made in a text editor)
//   changes     -> the Discard confirm popup (owned by the session, drawn by the outline)
// =====================================================================================

#include "ui/designer/capture_toolbar.hpp"

#include <IconsFontAwesome5.h>
#include <fmt/format.h>
#include <imgui.h>

#include "core/activation/features.hpp"
#include "ui/common/clipboard.hpp"
#include "ui/common/fields.hpp"
#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"

namespace mx::ui
{
namespace
{

// "120 m" or "394 ft", with the other unit in the tooltip of the caller.
std::string height_text_cai(double meters, bool imperial)
{
  return imperial ? fmt::format("{:.0f} ft", meters * 3.28084) : fmt::format("{:.0f} m", meters);
}

// One position row: label, text, copy button.
void ui_position_row_cai(const char* id, const char* icon, const char* label, const std::string& text, const std::string& copy_text)
{
  ImGui::PushID(id);
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(icon);
  ImGui::SameLine();
  ImGui::TextColored(theme::k_text_dim, "%s", label);
  ImGui::SameLine(80.0f * ImGui::GetFontSize() / theme::k_body_font_size);
  ImGui::TextUnformatted(text.c_str());
  ImGui::SameLine(ImGui::GetContentRegionMax().x - (ImGui::GetFontSize() + 8.0f));
  if (ui_icon_button_cai("##copy", ICON_FA_COPY, theme::k_button, false, can_copy_cai()))
    copy_cai(copy_text);
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(can_copy_cai() ? "Copy lat, lon" : ("Copying needs " + copy_needs_cai()).c_str());
  ImGui::PopID();
}

} // namespace

std::string position_text_cai(double lat, double lon)
{
  return fmt::format("{:.6f}, {:.6f}", lat, lon);
}

// Draws the rows. See capture_toolbar.hpp.
void capture_toolbar_cai::ui_draw_cai()
{
  if (!mx::activation::has_feature_cai(mx::activation::feature::designer))
  {
    ui_wrapped_text_cai("The Designer is a Pro feature.");
    return;
  }

  m_session.ui_shortcuts_cai();
  auto&      doc      = m_session.doc_cai();
  auto&      settings = m_session.settings_cai();
  const bool imperial = settings.units == mx::settings::unit_system::imperial;

  // step 1: file and edit buttons
  if (ui_icon_button_cai("##reload", ICON_FA_SYNC_ALT, theme::k_button, false, !doc.file_cai().empty()))
  {
    if (doc.is_dirty_cai())
      m_session.request_discard_cai();
    else
      m_session.open_cai(doc.file_cai());
  }
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(doc.file_cai().empty() ? "A new mission has no file yet" : "Reload the file (picks up edits made in a text editor)");
  ImGui::SameLine();
  if (ui_icon_button_cai("##save", ICON_FA_SAVE, theme::k_button, false, doc.is_dirty_cai() || doc.file_cai().empty()))
    m_session.save_cai();
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("Save");
  ImGui::SameLine();
  if (ui_icon_button_cai("##undo", ICON_FA_UNDO, theme::k_button, false, doc.can_undo_cai()))
    doc.undo_cai();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(doc.can_undo_cai() ? ("Undo: " + doc.undo_label_cai()).c_str() : "Nothing to undo");
  ImGui::SameLine();
  if (ui_icon_button_cai("##redo", ICON_FA_REDO, theme::k_button, false, doc.can_redo_cai()))
    doc.redo_cai();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai(doc.can_redo_cai() ? ("Redo: " + doc.redo_label_cai()).c_str() : "Nothing to redo");

  // step 2: units, larger text, map
  ImGui::SameLine(0.0f, 16.0f);
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Units");
  ImGui::SameLine();
  int units = imperial ? 1 : 0;
  if (ImGui::RadioButton("metric", units == 0))
    settings.units = mx::settings::unit_system::metric;
  ImGui::SameLine();
  if (ImGui::RadioButton("imperial", units == 1))
    settings.units = mx::settings::unit_system::imperial;
  ImGui::SameLine(0.0f, 16.0f);
  ImGui::Checkbox("Larger text", &settings.large_text);
  if (ImGui::IsItemHovered())
    ui_tooltip_cai("All text 2 px larger (saved in the settings)");
  ImGui::SameLine(0.0f, 16.0f);
  ui_icon_button_cai("##map", ICON_FA_MAP, theme::k_button, false, false);
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai("Map: comes in a later version");

  ImGui::Separator();

  // step 3: where the plane and the camera are
  const auto& sim   = m_session.sim_cai();
  const auto  plane = sim.plane_cai();
  const auto  cam   = sim.camera_cai();
  ui_position_row_cai("plane", ICON_FA_PLANE, "Plane",
                      fmt::format("{}   {} AGL   hdg {:.0f}   {}", position_text_cai(plane.lat, plane.lon), height_text_cai(plane.agl_m, imperial),
                                  plane.heading_deg, plane.on_ground ? "on the ground" : "in the air"),
                      position_text_cai(plane.lat, plane.lon));
  ui_position_row_cai("camera", ICON_FA_EYE, "Camera",
                      fmt::format("{}   {} AGL   hdg {:.0f}", position_text_cai(cam.lat, cam.lon), height_text_cai(cam.agl_m, imperial),
                                  cam.heading_deg),
                      position_text_cai(cam.lat, cam.lon));
  if (!sim.is_live_cai())
    ImGui::TextColored(theme::k_text_dim, "Test sim: positions come from the Fake sim window.");
}

} // namespace mx::ui
