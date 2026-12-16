// =====================================================================================
// ui/common/settings_panel.cpp
// Developer: Snagar.Dev
//
// Role:
//   Draws the Settings window (see settings_panel.hpp).
// =====================================================================================

#include "ui/common/settings_panel.hpp"

#include <algorithm>

#include <IconsFontAwesome5.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include "core/activation/features.hpp"
#include "core/log/log.hpp"
#include "core/util/utf8_path.hpp"
#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"

namespace mx::ui
{
namespace
{

namespace ms = mx::settings;

// One row of the map cue table: a label (with help) and a checkbox per column.
// "designer" / "pilot" nullptr = that column has no such choice ("-").
void ui_cue_row_cai(const char* label, const char* help, bool* designer, bool* pilot, bool show_designer, bool show_pilot)
{
  ImGui::TableNextRow();
  ImGui::TableNextColumn();
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(label);
  if (help != nullptr)
  {
    ImGui::SameLine();
    ui_help_marker_cai(help);
  }
  ImGui::PushID(label);
  if (show_designer)
  {
    ImGui::TableNextColumn();
    if (designer != nullptr)
      ImGui::Checkbox("##d", designer);
    else
      ImGui::TextColored(theme::k_text_dim, "-");
  }
  if (show_pilot)
  {
    ImGui::TableNextColumn();
    if (pilot != nullptr)
      ImGui::Checkbox("##p", pilot);
    else
      ImGui::TextColored(theme::k_text_dim, "-");
  }
  ImGui::PopID();
}

} // namespace

void settings_panel_cai::ui_draw_cai()
{
  if (!ImGui::BeginTabBar("##settings_tabs"))
    return;
  if (ImGui::BeginTabItem("General"))
  {
    ui_general_cai();
    ImGui::EndTabItem();
  }
  if (ImGui::BeginTabItem("Map cues"))
  {
    ui_map_cues_cai();
    ImGui::EndTabItem();
  }
  if (ImGui::BeginTabItem("Sound"))
  {
    ui_sound_cai();
    ImGui::EndTabItem();
  }
  if (mx::activation::has_feature_cai(mx::activation::feature::designer) && ImGui::BeginTabItem("Designer"))
  {
    ui_designer_cai();
    ImGui::EndTabItem();
  }
  ImGui::EndTabBar();
}

void settings_panel_cai::ui_general_cai()
{
  ui_separator_help_cai("Display", nullptr, true);
  if (ImGui::RadioButton("Metric (m)", m_settings.units == ms::unit_system::metric))
    m_settings.units = ms::unit_system::metric;
  ImGui::SameLine();
  if (ImGui::RadioButton("Imperial (ft)", m_settings.units == ms::unit_system::imperial))
    m_settings.units = ms::unit_system::imperial;
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Text size");
  ImGui::SameLine();
  ui_text_size_combo_cai("##text_size", m_settings.text_size);
  ImGui::Checkbox("Show the windows when X-Plane starts", &m_settings.show_windows_on_start);
  ImGui::SameLine();
  ui_help_marker_cai("Off (default): the windows stay hidden until you open them from the menu.\n"
                     "On: the windows that were open last time open again.");

  ui_separator_help_cai("Missions folder", nullptr, true);
  if (!m_folder_loaded)
  {
    m_folder_edit   = m_settings.missions_folder.empty() ? mx::util::to_utf8_cai(m_default_folder) : m_settings.missions_folder;
    m_folder_loaded = true;
  }
  ImGui::SetNextItemWidth(-90.0f);
  ImGui::InputText("##folder", &m_folder_edit);
  ImGui::SameLine();
  auto lmbda_set = [&](const std::string& folder) {
    m_settings.missions_folder = folder;
    if (on_missions_folder_changed)
      on_missions_folder_changed();
  };
  if (ui_button_cai("Use", ImVec2(80, 0)))
    lmbda_set(mx::util::from_utf8_cai(m_folder_edit) == m_default_folder ? std::string{} : m_folder_edit);
  if (ui_button_cai("Default folder"))
  {
    m_folder_edit = mx::util::to_utf8_cai(m_default_folder);
    lmbda_set({});
  }

  ui_separator_help_cai("Log", nullptr, true);
  if (ImGui::Checkbox("Copy warnings to X-Plane's Log.txt", &m_settings.log_to_xplane))
    mx::log::set_mirror_to_xplane_cai(m_settings.log_to_xplane);

  // the level, and with "trace" the categories to trace (applied at once)
  namespace ml = mx::log;
  const ml::level levels[] = { ml::level::error, ml::level::warning, ml::level::info, ml::level::debug, ml::level::trace };
  const char*     names[]  = { "error", "warning", "info (default)", "debug", "trace" };
  const auto      current  = ml::level_from_key_cai(m_settings.log_level);
  int             index    = 2;
  for (int i = 0; i < 5; ++i)
    if (levels[i] == current)
      index = i;
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Log level");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(200.0f);
  if (ImGui::Combo("##log_level", &index, names, 5))
  {
    m_settings.log_level = ml::level_key_cai(levels[index]);
    ms::apply_log_cai(m_settings);
  }
  ImGui::SameLine();
  ui_help_marker_cai("info: the normal log. debug: more detail.\n"
                     "trace: step by step, only for the ticked areas below. Trace makes the log\n"
                     "large: turn it back to info when you are done.");
  if (current == ml::level::trace)
  {
    bool changed = false;
    if (ui_button_cai("All"))
    {
      m_settings.trace_categories.clear();
      for (const auto cat : ml::k_trace_cats)
        m_settings.trace_categories.emplace_back(ml::trace_cat_key_cai(cat));
      changed = true;
    }
    ImGui::SameLine();
    if (ui_button_cai("None"))
    {
      m_settings.trace_categories.clear();
      changed = true;
    }
    auto& list = m_settings.trace_categories;
    int   n    = 0;
    for (const auto cat : ml::k_trace_cats)
    {
      const std::string key = ml::trace_cat_key_cai(cat);
      bool              on  = std::find(list.begin(), list.end(), key) != list.end();
      if (n++ % 2 == 1)
        ImGui::SameLine(ImGui::GetFontSize() * 14.0f);   // two columns
      if (ImGui::Checkbox(ml::trace_cat_name_cai(cat), &on))
      {
        if (on)
          list.push_back(key);
        else
          list.erase(std::remove(list.begin(), list.end(), key), list.end());
        changed = true;
      }
    }
    if (changed)
      ms::apply_log_cai(m_settings);
  }
}

void settings_panel_cai::ui_map_cues_cai()
{
  const bool show_designer = mx::activation::has_feature_cai(mx::activation::feature::designer);
  const bool show_pilot    = mx::activation::has_feature_cai(mx::activation::feature::map_cues);
  ui_wrapped_text_cai("The mission drawn on X-Plane's map (layer \"Mission-X v4\"). "
                      "The command missionx_v4/toggle_map_cues turns the cues on and off.");
  if (!show_designer && !show_pilot)
  {
    ui_wrapped_text_cai("Map cues need a Pro activation code.");
    return;
  }

  auto& d = m_settings.map_cue_designer;
  auto& p = m_settings.map_cue_pilot;
  const int columns = 1 + (show_designer ? 1 : 0) + (show_pilot ? 1 : 0);
  if (!ImGui::BeginTable("##cues", columns, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp))
    return;
  ImGui::TableSetupColumn("Show on the map", ImGuiTableColumnFlags_WidthStretch, 3.0f);
  if (show_designer)
    ImGui::TableSetupColumn("Designer", ImGuiTableColumnFlags_WidthStretch, 1.0f);
  if (show_pilot)
    ImGui::TableSetupColumn("Pilot", ImGuiTableColumnFlags_WidthStretch, 1.0f);
  ImGui::TableHeadersRow();

  ui_cue_row_cai("Map cues on", "The master switch (the command flips it).\nDesigner: on by default. Pilot: off until you turn it on.",
                 &m_settings.map_cues_designer, &m_settings.map_cues_flight, show_designer, show_pilot);
  ui_cue_row_cai("Leg targets", "A point and the leg's name.", &d.targets, &p.targets, show_designer, show_pilot);
  ui_cue_row_cai("Mandatory task areas", nullptr, &d.mandatory_tasks, &p.mandatory_tasks, show_designer, show_pilot);
  ui_cue_row_cai("Optional task areas", nullptr, &d.optional_tasks, &p.optional_tasks, show_designer, show_pilot);
  ui_cue_row_cai("Land / hover rings", nullptr, &d.rings, &p.rings, show_designer, show_pilot);
  ui_cue_row_cai("Markers", nullptr, &d.markers, &p.markers, show_designer, show_pilot);
  ui_cue_row_cai("3D instances", nullptr, &d.instances, &p.instances, show_designer, show_pilot);
  ui_cue_row_cai("Trigger areas", "Designer only: triggers are often surprises for the pilot.", &d.triggers, nullptr, show_designer, show_pilot);
  ui_cue_row_cai("Lines to the open tasks", "A line from the plane to each task that can be done now.\n"
                                            "Tasks that wait for other tasks get their line later.",
                 &d.task_lines, &p.task_lines, show_designer, show_pilot);
  ui_cue_row_cai("Route between legs", "A line from the start through each leg's target, in order.\n"
                                       "The pilot's route leaves out hidden legs.",
                 &d.route, &p.route, show_designer, show_pilot);

  // the line width, per column
  ImGui::TableNextRow();
  ImGui::TableNextColumn();
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Line width (px)");
  auto lmbda_width = [](const char* id, int& px) {
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::SliderInt(id, &px, ms::k_map_cue_line_px_min, ms::k_map_cue_line_px_max);
    px = std::clamp(px, ms::k_map_cue_line_px_min, ms::k_map_cue_line_px_max);
  };
  if (show_designer)
  {
    ImGui::TableNextColumn();
    lmbda_width("##dw", d.line_px);
  }
  if (show_pilot)
  {
    ImGui::TableNextColumn();
    lmbda_width("##pw", p.line_px);
  }
  ImGui::EndTable();

  if (ui_button_cai("Back to the defaults"))
  {
    d = ms::k_default_map_cue_designer;
    p = ms::k_default_map_cue_pilot;
  }
}

void settings_panel_cai::ui_sound_cai()
{
  bool        changed    = false;
  int         backend    = m_settings.sound_backend == "miniaudio" ? 1 : 0;
  const char* backends[] = { "X-Plane's sound (.wav)", "miniaudio (not in this build yet)" };
  ImGui::SetNextItemWidth(280.0f);
  if (ImGui::Combo("Player", &backend, backends, 2))
  {
    m_settings.sound_backend = backend == 1 ? "miniaudio" : "xplane";
    changed                  = true;
  }
  changed |= ImGui::Checkbox("Play messages on the COM1 radio", &m_settings.sound_on_com);
  float vol = static_cast<float>(m_settings.sound_volume);
  ImGui::SetNextItemWidth(280.0f);
  if (ImGui::SliderFloat("Volume", &vol, 0.0f, 1.0f, "%.2f"))
  {
    m_settings.sound_volume = vol;
    changed                 = true;
  }
  if (changed && on_sound_changed)
    on_sound_changed();
  ImGui::TextColored(theme::k_text_dim, "Sound changes apply to the next mission.");
}

void settings_panel_cai::ui_designer_cai()
{
  ui_separator_help_cai("New legs", nullptr, true);
  ImGui::Checkbox("Suggest a title (\"Leg 2\")", &m_settings.designer_suggest_names);
  ImGui::Checkbox("Add a marker at the target", &m_settings.designer_auto_markers);
  ImGui::SameLine();
  ui_help_marker_cai("One marker at the leg's target when the leg is made, or when its target\n"
                     "task (a location task) is picked. Once per leg: a marker you deleted\n"
                     "does not come back. Land / hover tasks always get their markers.");
}

} // namespace mx::ui
