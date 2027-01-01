// =====================================================================================
// ui/common/settings_panel.cpp
// Developer: Snagar.Dev
//
// Role:
//   Draws the Settings window (see settings_panel.hpp).
// =====================================================================================

#include "ui/common/settings_panel.hpp"
#include "ui/common/plane_type_combo.hpp"

#include <algorithm>

#include <IconsFontAwesome5.h>
#include <fmt/format.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include "core/activation/features.hpp"
#include "core/db/xp_db_service.hpp"
#include "core/flightplan/simbrief.hpp"
#include "core/generate/overpass_servers.hpp"
#include "core/generate/overpass_source.hpp"
#include "core/log/log.hpp"
#include "core/util/utf8_path.hpp"
#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"

namespace mx::ui
{
namespace
{
constexpr double k_servers_reset_arm_sec = 4.0;   // 102 fix3: "Use the default list" needs a second click within this

namespace ms = mx::settings;

// Narrower than this (the outline window), the map cue options are stacked, not a table.
constexpr float k_settings_wide_px = 480.0f;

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

std::string group_thousands_cai(std::uint64_t value)
{
  std::string digits = std::to_string(value);
  std::string out;
  const int   n = static_cast<int>(digits.size());
  for (int i = 0; i < n; ++i)
  {
    if (i > 0 && (n - i) % 3 == 0)
      out += ',';
    out += digits[static_cast<std::size_t>(i)];
  }
  return out;
}

std::string database_status_line_cai(const mx::db::xp_db_service_cai& service)
{
  const auto s = service.status_cai();
  switch (s.stage)
  {
    case mx::db::build_stage::idle:
    case mx::db::build_stage::checking: return "Airport database: checking for scenery changes...";
    case mx::db::build_stage::reading_airports:
      return fmt::format("Building the airport database: {} airports, file {} of {} ({:.0f} s)", group_thousands_cai(s.airports),
                         std::min(s.files_done + 1, s.files_total), s.files_total, s.seconds);
    case mx::db::build_stage::reading_navaids:
      return fmt::format("Building the airport database: {} airports, {} ILS ({:.0f} s)", group_thousands_cai(s.airports), group_thousands_cai(s.ils),
                         s.seconds);
    case mx::db::build_stage::indexing:
    case mx::db::build_stage::swapping:
      return fmt::format("Building the airport database: {} ({:.0f} s)", mx::db::build_stage_text_cai(s.stage), s.seconds);
    case mx::db::build_stage::ready:
      return fmt::format("Airport database: {} airports, {} ILS{}", group_thousands_cai(s.airports), group_thousands_cai(s.ils),
                         s.built_now ? fmt::format(", built in {:.0f} s", s.seconds) : std::string());
    case mx::db::build_stage::failed: return "Airport database: the build failed (see Settings > Database)";
    case mx::db::build_stage::stopped: return "Airport database: the build was stopped";
  }
  return {};
}

void settings_panel_cai::ui_draw_cai()
{
  if (!ImGui::BeginTabBar("##settings_tabs"))
    return;
  if (ImGui::BeginTabItem("General"))
  {
    ui_general_cai();
    ImGui::EndTabItem();
  }
  if (ImGui::BeginTabItem("Appearance"))   // build 80 fix1
  {
    ui_appearance_cai();
    ImGui::EndTabItem();
  }
  if (ImGui::BeginTabItem("External sources"))   // build 88; 100 fix1: was "Generate"; 102 fix1: after Appearance
  {
    ui_generate_cai();
    ImGui::EndTabItem();
  }
  // 102 fix1: "Map cues" and "Mission map" in one tab
  if (ImGui::BeginTabItem("Maps"))
  {
    ui_separator_help_cai("Mission map", "The Map page and the Flight page's map: layers, details, the weather card.", true);
    ui_mission_map_cai();
    ImGui::Spacing();
    ui_separator_help_cai("Map cues", "What a mission draws on the maps: routes, targets, task areas (the Pilot and the Designer).", true);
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
  if (ImGui::BeginTabItem("Database"))
  {
    ui_database_cai();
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
  ImGui::Checkbox("Show the windows when X-Plane starts", &m_settings.show_windows_on_start);
  ImGui::SameLine();
  ui_help_marker_cai("Off (default): the windows stay hidden until you open them from the menu.\n"
                     "On: the windows that were open last time open again.");

  // build 98: when the target markers show up (in X-Plane)
  ui_separator_help_cai("Flying", nullptr, true);
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Show target markers within");
  for (const int nm : ms::k_marker_show_choices_nm)
  {
    ImGui::SameLine();
    const std::string label = fmt::format("{} nm##marker_show", nm);
    if (ImGui::RadioButton(label.c_str(), m_settings.marker_show_nm == nm))
      m_settings.marker_show_nm = nm;
  }
  ImGui::SameLine();
  ui_help_marker_cai("A leg's target markers and rings appear in X-Plane only when you are this close (2 nm by default). "
                     "A mission's designer can set its own distance; that one wins. Other 3D objects keep their own distance "
                     "(10 nm when none is set). Applies at once, also during a mission.");

  // 111 fix3: the nav bar's direction arrow
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Direction arrow");
  ImGui::SameLine();
  if (ImGui::RadioButton("Map north##nav_arrow", !m_settings.nav_arrow_turn))
    m_settings.nav_arrow_turn = false;
  ImGui::SameLine();
  if (ImGui::RadioButton("Turn (from the nose)##nav_arrow", m_settings.nav_arrow_turn))
    m_settings.nav_arrow_turn = true;
  ImGui::SameLine();
  ui_help_marker_cai("Map north (default): the arrow points to the target the way the map shows it (north up).\n"
                     "Turn: the arrow points from your nose (up = ahead, left = turn left); a ring with a tick marks the nose.");

  // 102 fix11: Generate's distance step
  ui_separator_help_cai("Generate", nullptr, true);
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Distance step");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6.0f);
  if (ImGui::BeginCombo("##generate_step", fmt::format("{} nm", m_settings.generate_step_nm).c_str()))
  {
    for (const int step_nm : ms::k_generate_step_choices_nm)
      if (ImGui::Selectable(fmt::format("{} nm##generate_step_{}", step_nm, step_nm).c_str(), step_nm == m_settings.generate_step_nm))
        m_settings.generate_step_nm = step_nm;
    ImGui::EndCombo();
  }
  ImGui::SameLine();
  ui_help_marker_cai("How much the - and + buttons change the distances on the Generate page (5 nm by default). "
                     "The step you pick there is kept until the mission or plane type changes.");

  // build 42: the plane type the map uses for ramps (Mission info > plane type wins)
  ui_separator_help_cai("Plane type", nullptr, true);
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Force plane type");
  ImGui::SameLine();
  ui_plane_type_combo_cai("##forced_plane", m_settings.forced_plane_type, "Auto (the plane in X-Plane)", ImGui::GetFontSize() * 14.0f);
  ImGui::SameLine();
  ui_help_marker_cai("Which ramps suit your plane (the map, random ramps).\n"
                     "Auto: read from the plane in X-Plane. In the test app there is no plane: props first.\n"
                     "A mission's own plane type (Mission info) wins over this.");
  {
    // build 45 fix1: what the plugin read from the plane
    const std::string guess = plane_type_guess ? plane_type_guess() : std::string{};
    ImGui::TextColored(theme::k_text_dim, "The plane in X-Plane: %s%s", guess.empty() ? "not known" : plane_type_label_cai(guess, "").c_str(),
                       m_settings.forced_plane_type.empty() ? (guess.empty() ? " (props first)" : " (used)") : " (not used: forced)");
  }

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
    ImGui::TextColored(ImVec4(0.75f, 0.05f, 0.05f, 1.0f), ICON_FA_EXCLAMATION_TRIANGLE " Trace writes a lot and slows the sim. Turn it off when you are done.");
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

void settings_panel_cai::ui_appearance_cai()
{
  // build 80 fix1: the look of every Mission-X window in one tab
  ui_separator_help_cai("Text", nullptr, true);
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Text size");
  ImGui::SameLine();
  ui_text_size_combo_cai("##text_size", m_settings.text_size);

  // the Mission-X window's default size (the first time, Reset, and in VR)
  ui_separator_help_cai("Mission-X window", nullptr, true);
  {
    // 102 fix1: no size choice here: every X-Plane start is the normal size; the header's size
    // button makes it smaller for this run only (lit amber while smaller)
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(m_settings.main_window_size == "smaller" ? "Size: smaller" : "Size: normal");
    ImGui::SameLine();
    ui_help_marker_cai("Normal: about three quarters of the screen (never the whole screen); every X-Plane start.\n"
                       "Smaller (two thirds): the size button in the window's header (kept for the next start).");
    if (reset_main_window)
    {
      ImGui::SameLine();
      if (ui_button_cai("Reset the window"))
        reset_main_window();
    }
    // 100 fix1: what the header shows beside Notes
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Header shows");
    ImGui::SameLine();
    ImGui::Checkbox("Frame rate (FPS)", &m_settings.header_show_fps);
    ImGui::SameLine();
    ImGui::Checkbox("PC time", &m_settings.header_show_pc_time);
    ImGui::SameLine();
    ImGui::Checkbox("Sim time", &m_settings.header_show_sim_time);
    ImGui::SameLine();
    ui_help_marker_cai("The text in the top right corner of the Mission-X window, left of the size button. "
                       "FPS: X-Plane's frame rate, updated twice a second.");
  }

  // build 80: the colour theme (every Mission-X window follows at once)
  ui_separator_help_cai("Colours", nullptr, true);
  {
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 18.0f);
    const std::size_t count   = std::size(theme::k_theme_keys);
    std::size_t       current = 0;
    for (std::size_t index = 0; index < count; ++index)
      if (m_settings.theme == theme::k_theme_keys[index])
        current = index;
    if (ImGui::BeginCombo("Theme##theme", theme::k_theme_labels[current]))
    {
      for (std::size_t index = 0; index < count; ++index)
        if (ImGui::Selectable(theme::k_theme_labels[index], index == current) && index != current)
        {
          m_settings.theme = theme::k_theme_keys[index];
          theme::set_theme_cai(m_settings.theme);
          LOG_INFO("ui: theme: {}", m_settings.theme);
        }
      ImGui::EndCombo();
    }
  }

  // build 54: the tooltips' colours
  ui_separator_help_cai("Tooltips", nullptr, true);
  {
    struct style
    {
      const char* key;
      const char* label;
    };
    const style k_styles[] = { { "yellow_black", "Yellow on black" }, { "blue", "White on blue" }, { "note", "Black on pale yellow" } };
    for (const auto& st : k_styles)
    {
      if (ImGui::RadioButton(st.label, m_settings.tooltip_style == st.key))
        m_settings.tooltip_style = st.key;
      ImGui::SameLine();
    }
    ui_help_marker_cai("Tooltips show when the mouse rests on an item, stay where they appear, and hide after a while "
                       "(or when you scroll or drag).");
    // build 77: how long they stay
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Stay for");
    for (std::size_t index = 0; index < std::size(k_tooltip_time_keys); ++index)
    {
      ImGui::SameLine();
      if (ImGui::RadioButton(k_tooltip_time_labels[index], m_settings.tooltip_time == k_tooltip_time_keys[index]))
        m_settings.tooltip_time = k_tooltip_time_keys[index];
    }
    // build 78
    ImGui::Checkbox("Focus follows the mouse", &m_settings.focus_follows_mouse);
    ImGui::SameLine();
    ui_help_marker_cai("In X-Plane: a Mission-X window comes to the front when the mouse rests on it for a second "
                       "(not while a mouse button is held). Off: click a window to bring it to the front.");
    // build 91: the end of a mission: the Mission-X window opens on its result; this pauses too
    ImGui::Checkbox("Pause X-Plane when a mission ends", &m_settings.pause_at_mission_end);
    ImGui::SameLine();
    ui_help_marker_cai("When a mission ends, the Mission-X window opens on the Flight page with the result. "
                       "This also pauses X-Plane, so you can read it in peace. Never in VR.");
    // build 88: the floating deck lets the sky show through (112 fix2: each slider its own width)
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.0f);
    if (ImGui::SliderInt("Deck opacity (%)", &m_settings.deck_opacity, ms::k_min_deck_opacity, ms::k_max_deck_opacity) && on_deck_opacity_changed)
      on_deck_opacity_changed();   // 88 fix2: the deck shows for a moment, so the change is seen
    ImGui::SameLine();
    ui_help_marker_cai("How much the floating flight deck covers the view: lower lets the sky show through. The text stays fully readable. "
                       "During a flight the deck shows for a moment while you move the slider.");
    // 112 fix2: folded to its header: see-through by default (50%)
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.0f);
    ImGui::SliderInt("Folded deck opacity (%)", &m_settings.deck_folded_opacity, ms::k_min_folded_opacity, ms::k_max_deck_opacity);
    ImGui::SameLine();
    ui_help_marker_cai("The deck folded to its header line: 50% by default, so the view shows through it.");
  }

}

void settings_panel_cai::set_overpass_cai(mx::generate::overpass_source_cai* source, mx::generate::overpass_server_tester_cai* tester,
                                          std::filesystem::path v3_preferences)
{
  m_overpass        = source;
  m_overpass_tester = tester;
  m_v3_preferences  = std::move(v3_preferences);
  apply_overpass_cai();
}

void settings_panel_cai::apply_overpass_cai()
{
  mx::generate::drop_repeated_servers_cai(m_settings.overpass_servers);   // build 91: no repeats (an older import)
  if (m_overpass != nullptr)
    m_overpass->set_options_cai(mx::generate::options_from_settings_cai(m_settings));
}

// build 88: the Overpass servers and how they are asked
void settings_panel_cai::ui_generate_cai()
{
  namespace gen = mx::generate;
  constexpr ImVec4 k_good_colour(0.30f, 0.75f, 0.35f, 1.0f);
  constexpr ImVec4 k_bad_colour(0.90f, 0.45f, 0.30f, 1.0f);
  bool             changed = false;
  ui_wrapped_text_cai("Online services Mission-X asks for data. Each one can be turned off.", &theme::k_text_dim);

  // 100 fix1: the internet METAR (also the globe button in the map's weather card)
  ui_separator_help_cai("Weather (METAR)", nullptr, true);
  changed |= ImGui::Checkbox("Read the METAR from the internet too (aviationweather.gov)", &m_settings.metar_internet);
  ImGui::SameLine();
  ui_help_marker_cai("Beside X-Plane's own weather: the real METAR of nearby stations, for the map's weather card and "
                     "the weather layer. Off: X-Plane's weather only.");

  // 107: SimBrief (the Flight plan page); the Pilot ID is never written to the log
  ui_separator_help_cai("SimBrief (flight plans)", nullptr, true);
  ImGui::Checkbox("Fetch my latest SimBrief flight plan (simbrief.com)", &m_settings.simbrief_on);
  ImGui::SameLine();
  ui_help_marker_cai("The Flight plan page's SimBrief button. Your Pilot ID is on simbrief.com, under Account Settings.");
  ImGui::BeginDisabled(!m_settings.simbrief_on);
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Pilot ID");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.0f);
  ImGui::InputTextWithHint("##simbrief_pilot_id", "digits", &m_settings.simbrief_pilot_id, ImGuiInputTextFlags_CharsDecimal);
  if (m_settings.simbrief_pilot_id.size() > mx::flightplan::k_simbrief_id_max_chars)
    m_settings.simbrief_pilot_id.resize(mx::flightplan::k_simbrief_id_max_chars);
  ImGui::EndDisabled();

  ui_separator_help_cai("Overpass (generated missions)", nullptr, true);
  ui_wrapped_text_cai("Buildings, roads and helipads near a generated mission's spots.", &theme::k_text_dim);

  // v3's list, offered once when its preferences file is there
  if (!m_settings.overpass_v3_import_asked && !m_v3_preferences.empty())
  {
    std::error_code error;
    if (std::filesystem::is_regular_file(m_v3_preferences, error))
    {
      ui_wrapped_text_cai("Mission-X v3's Overpass servers were found. Copy them here?");
      if (ui_button_cai(ICON_FA_FILE_IMPORT " Copy v3's servers"))
      {
        const auto imported = gen::read_v3_overpass_servers_cai(m_v3_preferences);
        if (imported.found)
        {
          m_settings.overpass_servers    = imported.servers;
          m_settings.overpass_only_first = imported.only_first;
          m_generate_note                = fmt::format("Copied {} server(s) from v3.", imported.servers.size());
          changed                        = true;
        }
        else
          m_generate_note = "v3's file has no Overpass servers.";
        m_settings.overpass_v3_import_asked = true;
      }
      ImGui::SameLine();
      if (ui_button_cai("No, thanks"))
        m_settings.overpass_v3_import_asked = true;
      ImGui::Separator();
    }
  }
  if (!m_generate_note.empty())
    ui_wrapped_text_cai(m_generate_note.c_str());

  ImGui::TextUnformatted("Overpass servers");
  ImGui::SameLine();
  ui_help_marker_cai("Generate asks these servers for roads and hospitals near a target when the local OSM files have none. "
                     "They are asked in this order; unticked servers are skipped. Test sends a tiny question and shows the answer.");

  auto& servers   = m_settings.overpass_servers;
  int   move_up   = -1;
  int   move_down = -1;
  int   remove    = -1;
  if (ImGui::BeginTable("##overpass_servers", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingFixedFit))
  {
    ImGui::TableSetupColumn("Use");
    ImGui::TableSetupColumn("Server", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("Test");
    ImGui::TableSetupColumn("Order");
    ImGui::TableHeadersRow();
    for (int row = 0; row < static_cast<int>(servers.size()); ++row)
    {
      auto& server = servers[static_cast<std::size_t>(row)];
      // 100 fix1: the rows in their own ID group: TableHeadersRow pushes the column number, so row 2's
      // "Test" had the same ID as the column header "Test" (column 2)
      ImGui::PushID("##server_rows");
      ImGui::PushID(row);
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      changed |= ImGui::Checkbox("##use", &server.use);
      ImGui::TableNextColumn();
      ImGui::BeginDisabled(!server.use);
      ImGui::TextUnformatted(server.url.c_str());
      ImGui::EndDisabled();
      if (m_overpass_tester != nullptr)
      {
        const auto state = m_overpass_tester->state_cai(server.url);
        if (!state.text.empty())
          ImGui::TextColored(state.running ? ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled) : (state.ok ? k_good_colour : k_bad_colour), "%s",
                             state.text.c_str());
      }
      ImGui::TableNextColumn();
      ImGui::BeginDisabled(m_overpass_tester == nullptr);
      if (ui_button_cai("Test##test") && m_overpass_tester != nullptr)
        m_overpass_tester->start_cai(server.url);
      ImGui::EndDisabled();
      ImGui::TableNextColumn();
      ImGui::BeginDisabled(row == 0);
      if (ui_button_cai(ICON_FA_ARROW_UP "##up"))
        move_up = row;
      ImGui::EndDisabled();
      ImGui::SameLine();
      ImGui::BeginDisabled(row + 1 >= static_cast<int>(servers.size()));
      if (ui_button_cai(ICON_FA_ARROW_DOWN "##down"))
        move_down = row;
      ImGui::EndDisabled();
      ImGui::SameLine();
      if (ui_button_cai(ICON_FA_TRASH "##remove"))
        remove = row;
      ImGui::PopID();
      ImGui::PopID();
    }
    ImGui::EndTable();
  }
  if (move_up > 0)
    std::swap(servers[static_cast<std::size_t>(move_up)], servers[static_cast<std::size_t>(move_up - 1)]);
  if (move_down >= 0 && move_down + 1 < static_cast<int>(servers.size()))
    std::swap(servers[static_cast<std::size_t>(move_down)], servers[static_cast<std::size_t>(move_down + 1)]);
  if (remove >= 0)
    servers.erase(servers.begin() + remove);
  changed |= move_up > 0 || move_down >= 0 || remove >= 0;

  // add a server
  const float add_w = ImGui::CalcTextSize(ICON_FA_PLUS " Add").x + ImGui::GetStyle().FramePadding.x * 2.0f + ImGui::GetStyle().ItemSpacing.x;
  ImGui::SetNextItemWidth(-add_w);
  ImGui::InputTextWithHint("##new_server", "https://.../api/interpreter", &m_new_server);
  ImGui::SameLine();
  const bool url_ok = m_new_server.rfind("http://", 0) == 0 || m_new_server.rfind("https://", 0) == 0;
  // build 91: the same address written another way counts as known too
  const bool known  = std::any_of(servers.begin(), servers.end(),
                                  [this](const auto& server) { return gen::same_server_key_cai(server.url) == gen::same_server_key_cai(m_new_server); });
  ImGui::BeginDisabled(!url_ok || known);
  if (ui_button_cai(ICON_FA_PLUS " Add"))
  {
    servers.push_back({ m_new_server, true });
    m_new_server.clear();
    changed = true;
  }
  ImGui::EndDisabled();
  if (!m_new_server.empty() && !url_ok)
    ImGui::TextDisabled("Start the address with http:// or https://");
  else if (url_ok && known)
    ImGui::TextDisabled("This server is in the list already.");

  if (std::none_of(servers.begin(), servers.end(), [](const auto& server) { return server.use; }))
    ImGui::TextColored(k_bad_colour, ICON_FA_EXCLAMATION_TRIANGLE " No server is ticked: Generate will not ask Overpass.");

  changed |= ImGui::Checkbox("Use only the first ticked server", &m_settings.overpass_only_first);
  ImGui::SameLine();
  ui_help_marker_cai("For example your own local server: the others are not asked when it fails (v3: lock to my pick).");

  // 102 fix3: back to the default list (two clicks)
  const bool reset_armed = ImGui::GetTime() - m_servers_reset_at < k_servers_reset_arm_sec;
  if (reset_armed ? ui_color_button_cai(ICON_FA_UNDO " Use the default list?##servers_default", ImVec2(0, 0), theme::k_changed)
                  : ui_button_cai(ICON_FA_UNDO " Use the default list##servers_default"))
  {
    if (reset_armed)
    {
      servers            = ms::default_overpass_servers_cai();
      m_servers_reset_at = -100.0;
      changed            = true;
      LOG_INFO("settings: Overpass servers: the default list");
    }
    else
      m_servers_reset_at = ImGui::GetTime();
  }
  if (ImGui::IsItemHovered())
    ui_tooltip_cai(reset_armed ? "Click again: the list above is replaced by Mission-X's default list"
                               : "Replace the list above with Mission-X's default list (click twice). Your own servers are removed.");

  // 102 fix3: other services (in a box)
  ImGui::Spacing();
  if (ImGui::BeginChild("##overpass_more", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding))
  {
    ImGui::TextUnformatted(ICON_FA_INFO_CIRCLE " More Overpass services");
    ui_wrapped_text_cai("The public servers above are free but busy, and some may not answer. A paid service with your own key answers "
                        "more reliably, for example Geofabrik Overpass:", &theme::k_text_dim);
    ImGui::TextUnformatted(ms::k_overpass_paid_example_url);
    ImGui::SameLine();
    if (ui_button_cai(ICON_FA_COPY "##copy_geofabrik"))
      ImGui::SetClipboardText(ms::k_overpass_paid_example_url);
    if (ImGui::IsItemHovered())
      ui_tooltip_cai("Copy (replace YOUR_API_KEY with your key, then Add it above)");
    ui_wrapped_text_cai("Other services may need no payment, only a free registration (an API key) to work well. "
                        "The OpenStreetMap wiki lists them: search for \"Overpass API public instances\".", &theme::k_text_dim);
  }
  ImGui::EndChild();

  ImGui::Separator();
  ImGui::TextUnformatted("When a server does not answer");
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.0f);
  changed |= ImGui::SliderInt("Tries per server", &m_settings.overpass_tries, 1, 3);
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.0f);
  changed |= ImGui::SliderInt("Wait after \"too many requests\" (s)", &m_settings.overpass_retry_wait_sec, 0, 30);
  ImGui::SameLine();
  ui_help_marker_cai("A busy server answers 429 \"too many requests\". Generate waits this long before asking it again.");
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.0f);
  changed |= ImGui::SliderInt("Time limit for one search (s)", &m_settings.overpass_search_limit_sec, 10, 120);
  ImGui::SameLine();
  ui_help_marker_cai("After this time Generate stops asking Overpass and uses the next kind of place (an airport, a helipad). "
                     "The review then says that Overpass did not answer.");

  ImGui::Separator();
  if (ui_button_cai("Reset settings to defaults##generate"))
  {
    const mx::settings::settings_data defaults;
    m_settings.overpass_servers          = defaults.overpass_servers;
    m_settings.overpass_only_first       = defaults.overpass_only_first;
    m_settings.overpass_tries            = defaults.overpass_tries;
    m_settings.overpass_retry_wait_sec   = defaults.overpass_retry_wait_sec;
    m_settings.overpass_search_limit_sec = defaults.overpass_search_limit_sec;
    m_generate_note.clear();
    changed = true;
  }
  if (changed)
  {
    LOG_INFO("settings: Overpass: {} server(s), {} ticked{}, {} tries, {} s wait, {} s limit", servers.size(),
             std::count_if(servers.begin(), servers.end(), [](const auto& server) { return server.use; }),
             m_settings.overpass_only_first ? " (first only)" : "", m_settings.overpass_tries, m_settings.overpass_retry_wait_sec,
             m_settings.overpass_search_limit_sec);
    apply_overpass_cai();
  }
}

// build 87: the Mission-X window's map during a flight
void settings_panel_cai::ui_mission_map_cai()
{
  ui_wrapped_text_cai("The map in the Mission-X window (not X-Plane's map) during a flight.");
  ImGui::Checkbox("Show the mission's targets on the map", &m_settings.map_flight_targets);
  ImGui::SameLine();
  ui_help_marker_cai("The active target with its landing area and the 2 nm ring, the next targets you may see, the legs done "
                     "(grey), and the route. Legs that are not shown yet stay hidden. A map button and the command "
                     "missionx_v4/toggle_map_targets hide and show them.");
  ImGui::Checkbox("Allow moving the plane from the map", &m_settings.map_move_plane);
  ImGui::SameLine();
  ui_help_marker_cai("Click a target (or long-press any point) on the map: move the plane there on the ground, above it, or "
                     "2 nm before it, heading to it. Moves into the air pause X-Plane. A move during a mission is written "
                     "to the log and the flight's events.");
  ImGui::BeginDisabled(!m_settings.map_move_plane);
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.0f);
  ImGui::SliderInt("Approach height, planes (ft above the ground)", &m_settings.move_approach_agl_ft_plane, 300, 5000);
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.0f);
  ImGui::SliderInt("Approach height, helicopters (ft above the ground)", &m_settings.move_approach_agl_ft_helo, 100, 3000);
  ImGui::EndDisabled();
}

void settings_panel_cai::ui_map_cues_cai()
{
  const bool show_designer = mx::activation::has_feature_cai(mx::activation::feature::designer);
  const bool show_pilot    = true;   // build 100: open to everybody
  ui_wrapped_text_cai("The mission drawn on X-Plane's map (layer \"Mission-X v4\"). "
                      "The command missionx_v4/toggle_map_cues turns the cues on and off.");

  auto& d = m_settings.map_cue_designer;
  auto& p = m_settings.map_cue_pilot;
  struct cue_row
  {
    const char* label;
    const char* help;
    bool*       designer;   // nullptr: not a choice for that column
    bool*       pilot;
  };
  const cue_row rows[] = {
    { "Map cues on", "The master switch (the command flips it).\nDesigner: on by default. Pilot: off until you turn it on.",
      &m_settings.map_cues_designer, &m_settings.map_cues_flight },
    { "Leg targets", "A point and the leg's name.", &d.targets, &p.targets },
    { "Mandatory task areas", nullptr, &d.mandatory_tasks, &p.mandatory_tasks },
    { "Optional task areas", nullptr, &d.optional_tasks, &p.optional_tasks },
    { "Land / hover rings", nullptr, &d.rings, &p.rings },
    { "Markers", nullptr, &d.markers, &p.markers },
    { "3D instances", nullptr, &d.instances, &p.instances },
    { "Trigger areas", "Designer only: triggers are often surprises for the pilot.", &d.triggers, nullptr },
    { "Lines to the open tasks", "A line from the plane to each task that can be done now.\nTasks that wait for other tasks get their line later.",
      &d.task_lines, &p.task_lines },
    { "Route between legs", "A line from the start through each leg's target, in order.\nThe pilot's route leaves out hidden legs.", &d.route,
      &p.route },
  };
  auto lmbda_width = [](const char* id, int& px) {
    ImGui::SetNextItemWidth(std::min(220.0f, ImGui::GetContentRegionAvail().x));
    ImGui::SliderInt(id, &px, ms::k_map_cue_line_px_min, ms::k_map_cue_line_px_max);
    px = std::clamp(px, ms::k_map_cue_line_px_min, ms::k_map_cue_line_px_max);
  };

  // narrow (the Designer's outline window): one section per column, stacked
  if (ImGui::GetContentRegionAvail().x < k_settings_wide_px)
  {
    auto lmbda_section = [&](const char* title, bool designer_column, int& line_px) {
      ui_separator_help_cai(title, nullptr, true);
      for (const auto& r : rows)
      {
        bool* v = designer_column ? r.designer : r.pilot;
        if (v == nullptr)
          continue;
        ImGui::PushID(designer_column ? "d" : "p");
        ImGui::Checkbox(r.label, v);
        ImGui::PopID();
        if (r.help != nullptr)
        {
          ImGui::SameLine();
          ui_help_marker_cai(r.help);
        }
      }
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted("Line width (px)");
      ImGui::SameLine();
      lmbda_width(designer_column ? "##dw" : "##pw", line_px);
    };
    if (show_designer)
      lmbda_section("Designer", true, d.line_px);
    if (show_pilot)
      lmbda_section("Pilot", false, p.line_px);   // 107: the label without a tier word
  }
  else
  {
    // wide (the Missions window): a table, one column each
    const int columns = 1 + (show_designer ? 1 : 0) + (show_pilot ? 1 : 0);
    if (ImGui::BeginTable("##cues", columns, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp))
    {
      ImGui::TableSetupColumn("Show on the map", ImGuiTableColumnFlags_WidthStretch, 3.0f);
      if (show_designer)
        ImGui::TableSetupColumn("Designer", ImGuiTableColumnFlags_WidthStretch, 1.0f);
      if (show_pilot)
        ImGui::TableSetupColumn("Pilot", ImGuiTableColumnFlags_WidthStretch, 1.0f);
      ImGui::TableHeadersRow();
      for (const auto& r : rows)
        ui_cue_row_cai(r.label, r.help, r.designer, r.pilot, show_designer, show_pilot);
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted("Line width (px)");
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
    }
  }

  if (ui_button_cai("Reset settings to defaults"))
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
  // build 97: read aloud at once (no restart)
  ImGui::Checkbox("Read messages aloud (those without a sound file)", &m_settings.read_messages_aloud);
  ImGui::SameLine();
  ui_help_marker_cai("X-Plane's own speech reads the mission's messages that have no sound file, and the leg and mission results. "
                     "It speaks on Windows and macOS; on Linux X-Plane has no speech. A designer can mark a message \"text only\".");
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

void settings_panel_cai::ui_database_cai()
{
  namespace mdb = mx::db;
  if (ui_database_extra)
    ui_database_extra();
  ui_separator_help_cai("Airport database", nullptr, true);
  ui_wrapped_text_cai("Airports, runways, ramps, ILS and other navaids, read from X-Plane's apt.dat and earth_nav.dat files. "
                      "The random missions use it. It is built again by itself when your scenery changes.");
  if (m_database == nullptr)
  {
    ImGui::TextColored(theme::k_text_dim, "Not available here.");
    return;
  }
  const auto s = m_database->status_cai();
  ImGui::Spacing();
  ImGui::Text("Status: %s", mdb::build_stage_text_cai(s.stage));
  if (s.busy && s.stage == mdb::build_stage::reading_airports && s.files_total > 0)
  {
    const float fraction = static_cast<float>(s.files_done) / static_cast<float>(s.files_total);
    ImGui::ProgressBar(fraction, ImVec2(-1.0f, 0.0f), fmt::format("file {} of {}", std::min(s.files_done + 1, s.files_total), s.files_total).c_str());
    if (!s.current_pack.empty())
      ui_text_ellipsis_cai(s.current_pack, ImGui::GetContentRegionAvail().x, &theme::k_text_dim);
  }
  else if (s.busy && s.stage != mdb::build_stage::checking)
  {
    ImGui::ProgressBar(-1.0f * static_cast<float>(ImGui::GetTime()), ImVec2(-1.0f, 0.0f), mdb::build_stage_text_cai(s.stage));
  }

  if (ImGui::BeginTable("##db_counts", 2, ImGuiTableFlags_SizingFixedFit))
  {
    const auto row = [](const char* label, const std::string& value) {
      ImGui::TableNextRow();
      ImGui::TableSetColumnIndex(0);
      ImGui::TextColored(theme::k_text_dim, "%s", label);
      ImGui::TableSetColumnIndex(1);
      ImGui::TextUnformatted(value.c_str());
    };
    row("Airports", group_thousands_cai(s.airports));
    row("ILS / LOC", group_thousands_cai(s.ils));
    row("All navaids", group_thousands_cai(s.navaids));
    if (s.busy || s.built_now)
      row("Duplicates skipped", group_thousands_cai(s.duplicates));
    if (s.seconds > 0.0)
      row(s.busy ? "Time so far" : "Build time", fmt::format("{:.1f} s", s.seconds));
    if (!s.built_utc.empty())
      row("Built (UTC)", s.built_utc);
    ImGui::EndTable();
  }
  if (s.stage == mdb::build_stage::failed && !s.error.empty())
    ui_wrapped_text_cai(s.error, &theme::k_error_text);

  ImGui::Spacing();
  if (ui_button_cai(ICON_FA_SYNC " Rebuild", ImVec2(140.0f, 0.0f), !s.busy))
    m_database->start_cai(true);
  ImGui::SameLine();
  ui_help_marker_cai("Reads every apt.dat (your Custom Scenery packs in scenery_packs.ini order, then the global airports) "
                     "and earth_nav.dat again. Use it if an airport looks wrong or missing. X-Plane keeps running while it builds.");
  const std::string file = mx::util::to_utf8_cai(m_database->db_file_cai());
  if (ui_button_cai(ICON_FA_COPY " Copy path", ImVec2(140.0f, 0.0f)))
    ImGui::SetClipboardText(file.c_str());
  ui_wrapped_text_cai("File: " + file, &theme::k_text_dim);
}

} // namespace mx::ui
