// =====================================================================================
// ui/common/designer_access.cpp
// Developer: Snagar.Dev
//
// Role: access to the Designer screens. See designer_access.hpp.
// =====================================================================================

#include "ui/common/designer_access.hpp"

#include "core/activation/activation.hpp"
#include "core/settings/settings.hpp"
#include "core/util/utf8_path.hpp"
#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"

#include "IconsFontAwesome5.h"
#include "imgui.h"

#include <fmt/format.h>

#include <array>
#include <string>

namespace mx::ui
{

namespace
{

constexpr float k_field_width_em = 22.0f;   // the e-mail and code fields

// what was typed (kept while the window is open; never saved until it works)
std::array<char, 128> g_email{};
std::array<char, 256> g_code{};
std::string           g_note;   // the last result, for the pilot

} // namespace

void ui_designer_access_cai(mx::settings::settings_data& settings)
{
  namespace ma = mx::activation;
  ImGui::PushID("##designer_access");
  ImGui::TextColored(theme::k_button, ICON_FA_DRAFTING_COMPASS "  Access to the Designer screens");
  if (ma::internal_build_cai())
  {
    ImGui::TextColored(theme::k_warn_text, ICON_FA_TOOLS "  INTERNAL BUILD: the Designer screens are open (never publish this build).");
    ImGui::PopID();
    return;
  }
  if (ma::activated_cai())
  {
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(theme::k_saved_text, ICON_FA_CHECK "  Open for %s. Thank you for your donation!", ma::activated_for_cai().c_str());
    ImGui::SameLine();
    if (ui_button_cai("Remove access"))
    {
      ma::remove_cai(settings);
      g_note.clear();
    }
    if (ImGui::IsItemHovered())
      ui_tooltip_cai(fmt::format("Forgets the code on this computer. Delete {} from the plugin folder too, or it is used again at the next start.",
                                 ma::k_key_file_name).c_str());
    ImGui::PopID();
    return;
  }
  ui_wrapped_text_cai(fmt::format("The Designer screens need a Designer access code. Make a donation and e-mail the proof to {}: "
                                  "you will get a code for your e-mail address.",
                                  ma::k_proof_email).c_str());
  ImGui::Spacing();
  // the file: nothing to type (VR friendly)
  ui_wrapped_text_cai(fmt::format("Got the file {}? Put it in the plugin folder and press:", ma::k_key_file_name), &theme::k_text_dim);
  if (ui_button_cai(ICON_FA_FILE_IMPORT "  Activate from the file"))
  {
    ma::check_result result;
    if (!ma::activate_from_file_cai(settings, result))
      g_note = fmt::format("No {} in {}", ma::k_key_file_name, mx::util::to_utf8_cai(ma::key_file_path_cai().parent_path()));
    else
      g_note = result.ok ? std::string{} : "Not activated: " + result.why;
  }
  if (ImGui::IsItemHovered())
    ui_tooltip_cai(mx::util::to_utf8_cai(ma::key_file_path_cai()).c_str());
  ImGui::Spacing();
  ui_wrapped_text_cai("Or type the e-mail address and the code:", &theme::k_text_dim);
  const float field_w = ImGui::GetFontSize() * k_field_width_em;
  ImGui::SetNextItemWidth(field_w);
  ImGui::InputTextWithHint("##designer_email", "the e-mail address the code was made for", g_email.data(), g_email.size());
  ImGui::SetNextItemWidth(field_w);
  ImGui::InputTextWithHint("##designer_code", "MX-...", g_code.data(), g_code.size());
  ImGui::SameLine();
  if (ui_button_cai(ICON_FA_KEY "  Activate", ImVec2(0.0f, 0.0f), g_email[0] != '\0' && g_code[0] != '\0'))
  {
    const ma::check_result result = ma::activate_cai(settings, g_email.data(), g_code.data());
    g_note = result.ok ? std::string{} : "Not activated: " + result.why;
    if (result.ok)
    {
      g_email.fill('\0');
      g_code.fill('\0');
    }
  }
  if (!g_note.empty())
    ImGui::TextColored(theme::k_error_text, "%s", g_note.c_str());
  ImGui::PopID();
}

} // namespace mx::ui
