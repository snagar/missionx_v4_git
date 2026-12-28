#pragma once
// =====================================================================================
// ui/common/settings_panel.hpp
// Developer: Snagar.Dev
//
// Role:
//   The Settings page (FIXES M3; build 26: a page, not a window). The Designer's outline
//   and the Missions window draw it in place of their content while their ⚙ / Settings
//   toggle is on ("← Back" returns). Works in VR (big controls). Narrow (the outline), the
//   map cue options are stacked: a Designer section, then a Pilot section.
//   The Designer tab and the Designer map cue options need the Designer screens (a Designer
//   access code); the Pilot map cue options are open to everybody (build 100).
//
// Tabs:
//   General   units, text size, show the windows at X-Plane start, missions folder, log
//   Map cues  the on/off switches and what X-Plane's map shows: a Designer column
//             (Designer screens) and a Pilot column (everybody); line width
//   Mission map  targets and moving the plane on the Mission-X map (build 87)
//   Generate  the Overpass servers (Use, add, remove, order, Test), tries, waits and the
//             time limit; v3's list offered once (build 88)
//   Sound     player, COM1, volume (next mission)
//   Designer  new-leg helpers (Designer feature)
//   Database  the X-Plane data (airports, ILS, navaids): status, live progress, Rebuild (DB1b)
//
// Callbacks (set by the host):
//   on_sound_changed            - a sound setting changed (the plugin makes a new player)
//   on_missions_folder_changed  - the missions folder changed (the Missions list reloads)
// Settings are saved by the host (plugin: at disable; the toggle command saves at once).
// =====================================================================================

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>

#include "core/settings/settings.hpp"
#include "ui/common/panel.hpp"

namespace mx::db
{
class xp_db_service_cai;
}

namespace mx::generate
{
class overpass_source_cai;
class overpass_server_tester_cai;
}

namespace mx::ui
{

// "38112" -> "38,112" (not locale dependent)
std::string group_thousands_cai(std::uint64_t value);
// One short line for the database's state ("Airport database: 38,112 airports, ..."), used
// by the Settings page and the Missions window.
std::string database_status_line_cai(const mx::db::xp_db_service_cai& service);

// settings_panel_cai
// Role: see the file comment.
class settings_panel_cai : public panel_cai
{
public:
  settings_panel_cai(mx::settings::settings_data& settings, std::filesystem::path default_missions_folder)
    : m_settings(settings), m_default_folder(std::move(default_missions_folder))
  {
  }

  static constexpr const char* k_id = "settings";

  const char* id_cai() const override { return k_id; }
  std::string title_cai() const override { return "Mission-X Settings"; }
  ImVec2      default_size_cai() const override { return ImVec2(560.0f, 560.0f); }
  ImVec2      min_size_cai() const override { return ImVec2(420.0f, 360.0f); }

  void ui_draw_cai() override;

  std::function<void()> on_sound_changed;
  // build 80 fix1: "Apply now" for the Mission-X window size (puts it back to its default size and place)
  std::function<void()> reset_main_window;
  std::function<void()> on_missions_folder_changed;
  // 88 fix2: the Deck opacity slider moved (the host shows the floating deck for a moment)
  std::function<void()> on_deck_opacity_changed;
  // build 39: drawn at the top of the Database tab (the test app's folders). Not set in X-Plane.
  std::function<void()> ui_database_extra;
  // build 45 fix1: the plane type read from the plane in X-Plane ("" = none: the test app)
  std::function<std::string()> plane_type_guess;

  // build 88: the Generate tab: the Overpass source gets the servers and tries each time they
  // change; the tester runs the "Test" buttons; the v3 preferences file is offered once
  // ("" = none). nullptr source: the tab still edits the settings.
  void set_overpass_cai(mx::generate::overpass_source_cai* source, mx::generate::overpass_server_tester_cai* tester,
                        std::filesystem::path v3_preferences);
  // Sends the settings' servers and tries to the Overpass source (the host calls it at start).
  void apply_overpass_cai();

  // The database worker (nullptr: the Database tab says it is not available, test app).
  void set_database_cai(mx::db::xp_db_service_cai* service) { m_database = service; }

private:
  void ui_general_cai();
  void ui_appearance_cai();   // build 80 fix1
  void ui_map_cues_cai();
  void ui_mission_map_cai();   // build 87
  void ui_generate_cai();      // build 88
  void ui_sound_cai();
  void ui_designer_cai();
  void ui_database_cai();

  mx::settings::settings_data& m_settings;
  std::filesystem::path        m_default_folder;
  std::string                  m_folder_edit;
  bool                         m_folder_loaded{ false };
  mx::db::xp_db_service_cai*   m_database{ nullptr };
  // build 88: Generate
  mx::generate::overpass_source_cai*        m_overpass{ nullptr };
  mx::generate::overpass_server_tester_cai* m_overpass_tester{ nullptr };
  std::filesystem::path                     m_v3_preferences;
  std::string                               m_new_server;
  double      m_servers_reset_at{ -100.0 };   // 102 fix3: "Use the default list" armed (ImGui time)
  std::string                               m_generate_note;   // e.g. Copied 4 servers from v3
};

} // namespace mx::ui
