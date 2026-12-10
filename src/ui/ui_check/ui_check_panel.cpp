// =====================================================================================
// ui/ui_check/ui_check_panel.cpp
// Developer: Snagar.Dev
//
// Role:
//   Draws the UI samples (see ui_check_panel.hpp).
// =====================================================================================

#include "ui/ui_check/ui_check_panel.hpp"

#include <IconsFontAwesome5.h>
#include <fmt/format.h>

#include "ui/common/fields.hpp"
#include "ui/common/fonts.hpp"
#include "ui/common/widgets.hpp"

#include <misc/cpp/imgui_stdlib.h>
#include <vector>

namespace mx::ui
{

// Draws all samples.
void ui_check_panel_cai::ui_draw_cai()
{
  using mx::settings::unit_system;

  ImGui::BeginChild("##samples", ImVec2(0, 0));

  // step 0: the running build, and the text size option
  ui_version_line_cai();
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Text size");
  ImGui::SameLine();
  ui_text_size_combo_cai("##text_size", m_settings.text_size);
  ImGui::SameLine();
  ui_help_marker_cai("Body text: Small 14, Normal 16, Large 18, Extra large 20 px.\n"
                     "Help, tooltips and messages are 2 px larger; open windows grow by the same ratio.");

  // step 1: fonts and icons
  ui_separator_help_cai("Fonts", "Noto Sans Regular / Bold / Bold Italic, and Font Awesome on its own.\n"
                                 "Missing Noto Sans files fall back to X-Plane's DejaVu Sans.");
  ImGui::TextUnformatted("Regular: Z\xC3\xBCrich \xE2\x80\x94 Gen\xC3\xA8ve, Caf\xC3\xA9, \xC3\x85" "re   " ICON_FA_PLANE " " ICON_FA_SAVE " (merged icons)");
  ImGui::PushFont(fonts::font_or_regular_cai(fonts::bold));
  ImGui::TextUnformatted("Bold: Mission-X Designer");
  ImGui::PopFont();
  ImGui::PushFont(fonts::font_or_regular_cai(fonts::bold_italic ? fonts::bold_italic : fonts::bold));
  ImGui::TextUnformatted("Bold italic: leg_1 \xE2\x80\xBA land_at_ge99");
  ImGui::PopFont();
  ImGui::PushFont(fonts::font_or_regular_cai(fonts::icons));
  ImGui::TextUnformatted(ICON_FA_PLANE " " ICON_FA_EYE " " ICON_FA_MAP " " ICON_FA_UNDO " " ICON_FA_REDO " " ICON_FA_SYNC);
  ImGui::PopFont();
  ImGui::SameLine();
  ImGui::TextColored(theme::k_text_dim, "(icon font alone)");

  // step 2: buttons
  ui_separator_help_cai("Buttons", "Standard, coloured, disabled, icon-only, and Donate.");
  ui_button_cai(ICON_FA_FOLDER_OPEN "  Open");
  ImGui::SameLine();
  ui_color_button_cai(ICON_FA_SAVE "  Save", ImVec2(0, 0), theme::k_saved);
  ImGui::SameLine();
  ui_button_cai("Disabled", ImVec2(0, 0), false);
  ImGui::SameLine();
  ui_icon_button_cai("##plane", ICON_FA_PLANE);
  ImGui::SameLine();
  ui_icon_button_cai("##camera", ICON_FA_EYE);
  ImGui::SameLine();
  ui_donate_button_cai("ui_check");

  // step 3: pills, chips, status strips
  ui_separator_help_cai("Status", "Counts in the problems list, item states, and the bottom status strip.");
  ui_badge_cai("1 error", theme::k_error);
  ImGui::SameLine();
  ui_badge_cai("8 warnings", theme::k_warn_yellow, theme::k_text_on_warn);
  ImGui::SameLine();
  ui_chip_cai("location", theme::k_button);
  ImGui::SameLine();
  ui_chip_cai("hidden", theme::k_text_dim);
  ImGui::TextColored(theme::k_error_text, ICON_FA_TIMES_CIRCLE " legs/1: leg can never be reached");
  ImGui::TextColored(theme::k_warn_text, ICON_FA_EXCLAMATION_TRIANGLE " objects/marker: never used");
  ImGui::TextColored(theme::k_saved_text, ICON_FA_CHECK " No problems");
  if (m_dirty)
    ui_status_strip_cai("Not saved yet", theme::k_changed, theme::k_text_on_color);
  else
    ui_status_strip_cai(ICON_FA_CHECK "  Saved", theme::k_saved, theme::k_text_on_color);
  if (ui_button_cai(m_dirty ? "Mark as saved" : "Mark as changed"))
    m_dirty = !m_dirty;

  // step 4: fields with units
  ui_separator_help_cai("Fields", "Edits are kept when you press Enter, Tab or click elsewhere (one undo step each).\n"
                                  "Lengths show in the unit system you pick; the file keeps its own unit.");
  bool imperial = m_settings.units == unit_system::imperial;
  if (ImGui::Checkbox("Imperial (ft) instead of metric (m)", &imperial))
    m_settings.units = imperial ? unit_system::imperial : unit_system::metric;

  const float w = 110.0f;
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Text      ");
  ImGui::SameLine();
  if (ui_text_field_cai("##text", m_text, 260.0f))
    m_last_commit = "text: " + m_text;

  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Radius    ");
  ImGui::SameLine();
  if (ui_length_field_cai("radius_m", m_radius_m, length_unit::m, m_settings.units, w))
    m_last_commit = m_radius_m ? fmt::format("radius_m = {} (in the file)", *m_radius_m) : "radius_m: not set";

  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Elevation ");
  ImGui::SameLine();
  if (ui_length_field_cai("elev_ft", m_elev_ft, length_unit::ft, m_settings.units, w))
    m_last_commit = fmt::format("elev_ft = {} (in the file)", m_elev_ft);

  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Distance  ");
  ImGui::SameLine();
  if (ui_length_field_cai("radius_nm", m_radius_nm, length_unit::nm, m_settings.units, w))
    m_last_commit = m_radius_nm ? fmt::format("radius_nm = {}", *m_radius_nm) : "radius_nm: not set";

  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Hold      ");
  ImGui::SameLine();
  if (ui_number_field_cai("hold", m_hold_sec, "sec", w))
    m_last_commit = m_hold_sec ? fmt::format("hold_sec = {}", *m_hold_sec) : "hold_sec: not set";

  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("On ground ");
  ImGui::SameLine();
  if (ui_optional_bool_cai("##on_ground", m_on_ground, "Any (does not matter)", "On the ground", "In the air", 200.0f))
    m_last_commit = !m_on_ground ? "on_ground: not set" : (*m_on_ground ? "on_ground: true" : "on_ground: false");
  ImGui::SameLine();
  ui_help_marker_cai("Any: the key is left out of the file. On the ground: true. In the air: false.");

  ImGui::TextColored(theme::k_text_dim, "Last commit: %s", m_last_commit.empty() ? "-" : m_last_commit.c_str());

  // step 5: popups
  ui_separator_help_cai("Popups", "The message popup (the confirm popup comes with the Designer).");
  if (ui_button_cai("Show a message"))
    ImGui::OpenPopup("Message##ui_check");
  ui_popup_message_cai("Message##ui_check", "This is the shared message popup.\nIt fits inside the window.");

  // step 6: datarefs (the plugin only): read any dataref, write a value
  if (m_datarefs != nullptr)
  {
    ui_separator_help_cai("Datarefs", "Type a dataref name. sim/a/b[3] = one element, sim/a/b[2:4] = 4 elements from 2.\n"
                                      "Write: one number, or numbers with commas for arrays.");
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputText("##dref", &m_dref_name);
    auto* ref = m_datarefs->get_cai(m_dref_name);
    if (ref != nullptr)
    {
      ImGui::TextWrapped("%s", ref->to_text_cai().c_str());
      ImGui::TextColored(theme::k_text_dim, "types %d, array size %d, %s", ref->types_cai(), ref->array_size_cai(),
                         ref->is_writable_cai() ? "writable" : "read only");
      ImGui::SetNextItemWidth(200.0f);
      ImGui::InputTextWithHint("##dval", "value to write", &m_dref_value);
      ImGui::SameLine();
      if (ui_button_cai("Write", ImVec2(0, 0), ref->is_writable_cai()))
      {
        if (ref->is_text_cai())
          ref->set_text_cai(m_dref_value);
        else
        {
          std::vector<double> values;
          std::string         part;
          for (char c : m_dref_value + ",")
          {
            if (c == ',')
            {
              try
              {
                if (!part.empty())
                  values.push_back(std::stod(part));
              }
              catch (...)
              {
              }
              part.clear();
            }
            else
              part += c;
          }
          ref->set_numbers_cai(values);
        }
      }
      ImGui::SameLine();
      if (ui_button_cai("Find again"))
        ref->refresh_cai();
    }
  }

  ImGui::EndChild();
}

} // namespace mx::ui
