// =====================================================================================
// ui/user/user_panel.cpp
// Developer: Snagar.Dev
//
// Role:
//   The pilot's window (see user_panel.hpp).
// =====================================================================================

#include "ui/user/user_panel.hpp"

#include <fstream>
#include <sstream>

#include <IconsFontAwesome5.h>
#include <fmt/format.h>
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

namespace mm = mx::mission;

// Big buttons for VR: the height of two text lines.
ImVec2 big_cai(float width)
{
  return ImVec2(width * ImGui::GetFontSize() / theme::k_body_font_size, ImGui::GetFrameHeight() * 1.6f);
}

// "label: value" when the value is there.
void ui_fact_cai(const char* label, const std::optional<std::string>& value)
{
  if (!value || value->empty())
    return;
  ImGui::TextColored(theme::k_text_dim, "%s", label);
  ImGui::SameLine(130.0f * ImGui::GetFontSize() / theme::k_body_font_size);
  ImGui::TextWrapped("%s", value->c_str());
}

} // namespace

user_panel_cai::user_panel_cai(mx::settings::settings_data& settings, mx::engine::flight_session_cai& flight, mx::sim::sim_interface_cai& sim,
                               const mx::mission::io::schema_checker_cai& checker, const mx::mission::io::object_finder_cai* finder,
                               std::filesystem::path default_missions_folder)
  : m_settings(settings), m_flight(flight), m_sim(sim), m_checker(checker), m_finder(finder), m_default_folder(std::move(default_missions_folder))
{
}

std::filesystem::path user_panel_cai::missions_folder_cai() const
{
  return m_settings.missions_folder.empty() ? m_default_folder : mx::util::from_utf8_cai(m_settings.missions_folder);
}

void user_panel_cai::refresh_cai()
{
  m_list   = mx::designer::list_missions_cai(missions_folder_cai());
  m_listed = true;
}

void user_panel_cai::open_cai(const std::filesystem::path& file)
{
  m_file   = file;
  m_loaded = mx::mission::io::load_mission_cai(file, m_checker, m_finder);
  m_note.clear();
  m_saves_listed = false;
  m_page         = page::briefing;
  LOG_INFO("user: opened {} ({} errors)", mx::util::to_utf8_cai(file), m_loaded->report.error_count());
}

std::string user_panel_cai::text_of_cai(const mm::text_block& tb) const
{
  if (tb.how != mm::text_block::form::file)
  {
    std::string out;
    for (std::size_t i = 0; i < tb.lines.size(); ++i)
      out += (i ? "\n" : "") + tb.lines[i];
    return out;
  }
  std::ifstream in(m_file.parent_path() / "text" / mx::util::from_utf8_cai(tb.file), std::ios::binary);
  if (!in)
    return "(text file missing: text/" + tb.file + ")";
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

void user_panel_cai::ui_draw_cai()
{
  // step 1: follow the flight (a Test fly from the Designer shows here too)
  if (auto* r = m_flight.runner_cai())
  {
    if (m_page != page::settings)
      m_page = r->is_finished_cai() ? page::end : page::flying;
  }
  else if (m_page == page::flying || m_page == page::end)
    m_page = page::missions;

  // step 2: the top row
  if (m_page != page::settings)
  {
    if (ui_button_cai(ICON_FA_COG " Settings", big_cai(110)))
    {
      m_before_settings = m_page;
      m_page            = page::settings;
      m_folder_edit     = mx::util::to_utf8_cai(missions_folder_cai());
    }
    ImGui::SameLine();
    ui_version_line_cai();
    ImGui::Separator();
  }

  switch (m_page)
  {
    case page::missions: ui_missions_cai(); break;
    case page::briefing: ui_briefing_cai(); break;
    case page::flying:   ui_flying_cai(); break;
    case page::end:      ui_end_cai(); break;
    case page::settings: ui_settings_cai(); break;
  }
}

void user_panel_cai::ui_missions_cai()
{
  if (!m_listed)
    refresh_cai();
  ImGui::TextColored(theme::k_text_dim, "%s", mx::util::to_utf8_cai(missions_folder_cai()).c_str());
  if (ui_button_cai(ICON_FA_SYNC_ALT " Refresh", big_cai(110)))
    refresh_cai();

  ImGui::BeginChild("##list", ImVec2(0, 0), ImGuiChildFlags_Borders);
  if (m_list.empty())
    ui_wrapped_text_cai("No missions here yet. Missions are folders with a mission.json in the missions folder (see Settings).");
  for (const auto& e : m_list)
  {
    ImGui::PushID(mx::util::to_utf8_cai(e.file).c_str());
    const std::string label = e.readable ? fmt::format("{}\n{} legs   {}", e.title.empty() ? e.name : e.title, e.legs, e.name)
                                         : e.name + "\n(cannot be read)";
    if (ImGui::Selectable(label.c_str(), false, ImGuiSelectableFlags_None, ImVec2(0, ImGui::GetTextLineHeightWithSpacing() * 2.2f)) && e.readable)
      open_cai(e.file);
    ImGui::Separator();
    ImGui::PopID();
  }
  ImGui::EndChild();
}

void user_panel_cai::ui_briefing_cai()
{
  if (!m_loaded)
  {
    m_page = page::missions;
    return;
  }
  const auto& m      = m_loaded->data;
  const auto& report = m_loaded->report;

  if (ui_button_cai(ICON_FA_ARROW_LEFT " Missions", big_cai(110)))
  {
    m_page = page::missions;
    return;
  }

  ImGui::BeginChild("##brief", ImVec2(0, -(big_cai(0).y + ImGui::GetStyle().ItemSpacing.y * 2)), ImGuiChildFlags_None);
  ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase + 5.0f);
  ImGui::TextWrapped("%s", m.info.title.c_str());
  ImGui::PopFont();

  // step 1: facts
  ui_fact_cai("Written by", m.info.written_by);
  ui_fact_cai("Plane", m.info.plane_type);
  ui_fact_cai("Difficulty", m.info.difficulty);
  ui_fact_cai("Time", m.info.estimate_time);
  ui_fact_cai("Weather", m.info.weather_notes);
  ui_fact_cai("Scenery", m.info.scenery_notes);
  std::string start = m.start.icao.value_or("");
  if (m.start.name)
    start += (start.empty() ? "" : "  ") + *m.start.name;
  start += fmt::format("  ({:.4f}, {:.4f})", m.start.lat, m.start.lon);
  ui_fact_cai("Start", start);
  ImGui::Text("%zu legs", m.flight_plan.legs.size());

  // step 2: the briefing text
  if (m.briefer)
  {
    ui_separator_help_cai("Briefing", nullptr, true);
    ImGui::PushFont(nullptr, theme::help_font_size_cai());
    ui_wrapped_text_cai(text_of_cai(m.briefer->text));
    ImGui::PopFont();
  }

  // step 3: problems (errors stop the start; "to fill in" notes are for the designer only)
  if (report.error_count() + report.warning_count() > 0)
  {
    ui_separator_help_cai("Problems", nullptr, true);
    for (const auto& r : report.results)
    {
      if (r.level == mm::io::severity::info)
        continue;
      const bool err = r.level == mm::io::severity::error;
      ImGui::TextColored(err ? theme::k_error_text : theme::k_warn_text, "%s %s  %s", err ? ICON_FA_TIMES_CIRCLE : ICON_FA_EXCLAMATION_TRIANGLE,
                         r.path.c_str(), r.text.c_str());
    }
  }
  // step 3b: checkpoints of this mission
  if (!m_saves_folder.empty())
  {
    if (!m_saves_listed)
    {
      m_saves        = mx::engine::list_checkpoints_cai(m_saves_folder, m.info.id);
      m_saves_listed = true;
    }
    if (!m_saves.empty())
    {
      ui_separator_help_cai("Checkpoints", nullptr, true);
      for (const auto& e : m_saves)
      {
        ImGui::PushID(mx::util::to_utf8_cai(e.file).c_str());
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%s   %d min   %s", e.saved_at.c_str(), static_cast<int>(e.elapsed_sec / 60), e.active_leg.c_str());
        ImGui::SameLine();
        if (ui_button_cai(ICON_FA_PLAY " Go on from here", ImVec2(0, 0), !report.has_errors()))
        {
          mx::engine::checkpoint_file c;
          std::string                 error;
          if (mx::engine::load_checkpoint_cai(e.file, c, error))
            m_flight.restore_cai(m, m_file, c, m_datarefs);
          else
            m_note = "Could not read the checkpoint: " + error;
        }
        ImGui::PopID();
      }
    }
  }

  if (!m_note.empty())
    ui_wrapped_text_cai(m_note);
  ImGui::EndChild();

  // step 4: buttons
  if (ui_button_cai(ICON_FA_PLANE " Move the plane to the start", big_cai(230)))
  {
    std::optional<double> elev;
    if (m.start.elev_ft)
      elev = *m.start.elev_ft * 0.3048;
    bool ok = m_sim.place_plane_cai(m.start.lat, m.start.lon, elev, m.start.heading_deg.value_or(0.0), elev ? 60.0 : 0.0);
    if (!ok && m.start.icao)
      ok = m_sim.place_at_airport_cai(*m.start.icao);
    m_note = ok ? "The plane was moved to the start." : "Could not move the plane there (the scenery is not loaded): fly closer or set the start's elevation.";
  }
  ImGui::SameLine();
  const bool can_start = !report.has_errors() && m_sim.is_ready_cai();   // not before X-Plane loaded the world
  if (ui_color_button_cai(ICON_FA_PLAY " Start the mission", big_cai(200), theme::k_saved, can_start))
    m_flight.start_cai(m, m_file.parent_path(), false, m_file);
  if (!can_start)
  {
    ImGui::SameLine();
    ImGui::TextColored(theme::k_error_text, "Errors: open it in the Designer.");
  }
}

void user_panel_cai::ui_flying_cai()
{
  auto* r = m_flight.runner_cai();
  if (r == nullptr)
    return;
  ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase + 5.0f);
  ImGui::TextWrapped("%s", r->mission_cai().info.title.c_str());
  ImGui::PopFont();
  if (const auto* ls = r->active_leg_cai())
  {
    const mm::leg* def = nullptr;
    for (const auto& l : r->mission_cai().flight_plan.legs)
      if (l.id == ls->id)
        def = &l;
    ImGui::Text("Now: %s", def != nullptr && def->title ? def->title->c_str() : ls->id.c_str());
    int done = 0;
    for (const auto& ts : ls->tasks)
      done += ts.state == mx::engine::task_state::done ? 1 : 0;
    ImGui::Text("%d of %zu tasks done", done, ls->tasks.size());
  }
  ui_wrapped_text_cai("Tasks and messages are in the Mission window.");
  if (ui_color_button_cai(ICON_FA_STOP " Stop the mission", big_cai(180), theme::k_error))
    m_flight.stop_cai();
}

void user_panel_cai::ui_end_cai()
{
  auto* r = m_flight.runner_cai();
  if (r == nullptr)
    return;
  const bool ok = r->state_cai() == mx::engine::run_state::success;
  ui_status_strip_cai(ok ? ICON_FA_CHECK "  Mission complete" : ICON_FA_TIMES "  Mission " + std::string(mx::engine::run_state_name_cai(r->state_cai())),
                      ok ? theme::k_saved : theme::k_error, theme::k_text_on_color);

  const auto& em = r->mission_cai().end_mission;
  if (em)
  {
    const auto& screen = ok ? em->success : em->fail;
    if (screen && screen->text)
    {
      ImGui::PushFont(nullptr, theme::help_font_size_cai());
      ui_wrapped_text_cai(text_of_cai(*screen->text));
      ImGui::PopFont();
    }
  }
  ImGui::Text("Time: %d min %d s", static_cast<int>(r->elapsed_sec_cai()) / 60, static_cast<int>(r->elapsed_sec_cai()) % 60);
  if (r->score_cai().used)
    ImGui::Text("Score: %.0f%%", r->score_cai().percent);

  if (ui_button_cai(ICON_FA_ARROW_LEFT " Back to the missions", big_cai(200)))
  {
    m_flight.clear_cai();
    m_page = page::missions;
  }
}

void user_panel_cai::ui_settings_cai()
{
  if (ui_button_cai(ICON_FA_ARROW_LEFT " Back", big_cai(110)))
  {
    m_page = m_before_settings;
    return;
  }
  ui_separator_help_cai("Display", nullptr, true);
  int units = m_settings.units == mx::settings::unit_system::imperial ? 1 : 0;
  if (ImGui::RadioButton("Metric (m)", units == 0))
    m_settings.units = mx::settings::unit_system::metric;
  ImGui::SameLine();
  if (ImGui::RadioButton("Imperial (ft)", units == 1))
    m_settings.units = mx::settings::unit_system::imperial;
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Text size");
  ImGui::SameLine();
  ui_text_size_combo_cai("##text_size", m_settings.text_size);

  ImGui::Checkbox("Show the windows when X-Plane starts", &m_settings.show_windows_on_start);
  ImGui::SameLine();
  ui_help_marker_cai("Off (default): the windows stay hidden until you open them from the menu.\n"
                     "On: the windows that were open last time open again.");

  // 2D map cues in a flight: Pro, opt-in (step 15)
  if (mx::activation::has_feature_cai(mx::activation::feature::map_cues))
  {
    ImGui::Checkbox("Show the mission on X-Plane's map", &m_settings.map_cues_flight);
    ImGui::SameLine();
    ui_help_marker_cai("Off (default): X-Plane's map shows nothing of the mission.\n"
                       "On: the active leg's target, task areas and markers, and the route.\n"
                       "The command missionx_v4/toggle_map_cues turns it on and off too.");
  }

  ui_separator_help_cai("Sound", nullptr, true);
  bool       sound_changed = false;
  int        backend       = m_settings.sound_backend == "miniaudio" ? 1 : 0;
  const char* backends[]   = { "X-Plane's sound (.wav)", "miniaudio (not in this build yet)" };
  ImGui::SetNextItemWidth(280.0f);
  if (ImGui::Combo("Player", &backend, backends, 2))
  {
    m_settings.sound_backend = backend == 1 ? "miniaudio" : "xplane";
    sound_changed            = true;
  }
  sound_changed |= ImGui::Checkbox("Play messages on the COM1 radio", &m_settings.sound_on_com);
  float vol = static_cast<float>(m_settings.sound_volume);
  ImGui::SetNextItemWidth(280.0f);
  if (ImGui::SliderFloat("Volume", &vol, 0.0f, 1.0f, "%.2f"))
  {
    m_settings.sound_volume = vol;
    sound_changed           = true;
  }
  if (sound_changed && on_sound_changed)
    on_sound_changed();
  ImGui::TextColored(theme::k_text_dim, "Sound changes apply to the next mission.");

  ui_separator_help_cai("Missions folder", nullptr, true);
  ImGui::SetNextItemWidth(-90.0f);
  ImGui::InputText("##folder", &m_folder_edit);
  ImGui::SameLine();
  if (ui_button_cai("Use", ImVec2(80, 0)))
  {
    const auto f               = mx::util::from_utf8_cai(m_folder_edit);
    m_settings.missions_folder = f == m_default_folder ? std::string{} : m_folder_edit;
    m_listed                   = false;
  }
  if (ui_button_cai("Default folder"))
  {
    m_settings.missions_folder.clear();
    m_folder_edit = mx::util::to_utf8_cai(m_default_folder);
    m_listed      = false;
  }

  ui_separator_help_cai("Log", nullptr, true);
  if (ImGui::Checkbox("Copy warnings to X-Plane's Log.txt", &m_settings.log_to_xplane))
    mx::log::set_mirror_to_xplane_cai(m_settings.log_to_xplane);
}

} // namespace mx::ui
