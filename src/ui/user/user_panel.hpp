#pragma once
// =====================================================================================
// ui/user/user_panel.hpp
// Developer: Snagar.Dev
//
// Role:
//   The pilot's window "Mission-X" (UI_GUIDELINES 6; works in VR: big buttons, every
//   piece of information visible without hovering). Free feature.
//
// Pages:
//   missions  - the missions in the missions folder; pick one
//   briefing  - title, facts, start, the briefer text, problems (errors block the start),
//               [Move the plane to the start] [Start the mission]
//   flying    - the leg now, [Stop]; tasks and messages are in the Mission window
//   end       - success / fail, the end screen text, the score, [Back to the missions]
//   (Settings: the shared Settings window, ui/common/settings_panel; FIXES M3)
//
// Functions:
//   ui_draw_cai()   - the page.
//   on_sound_changed - called after a sound setting changed (the plugin makes a new backend).
// =====================================================================================

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "core/designer/mission_list.hpp"
#include "core/engine/flight_session.hpp"
#include "core/mission/io/mission_io.hpp"
#include "core/settings/settings.hpp"
#include "ui/common/panel.hpp"
#include "ui/common/settings_panel.hpp"

namespace mx::ui
{

// user_panel_cai
// Role: the pilot's window (see the file comment).
class user_panel_cai : public panel_cai
{
public:
  user_panel_cai(mx::settings::settings_data& settings, mx::engine::flight_session_cai& flight, mx::sim::sim_interface_cai& sim,
                 const mx::mission::io::schema_checker_cai& checker, const mx::mission::io::object_finder_cai* finder,
                 std::filesystem::path default_missions_folder);

  const char* id_cai() const override { return "user"; }
  bool hosts_notes_cai() const override { return true; }   // build 79
  std::string title_cai() const override { return "Mission-X"; }
  ImVec2      default_size_cai() const override { return ImVec2(620.0f, 560.0f); }
  ImVec2      min_size_cai() const override { return ImVec2(420.0f, 320.0f); }

  void ui_draw_cai() override;

  // The Settings page drawn in this window while Settings is on (build 26). nullptr = no button.
  void set_settings_page_cai(settings_panel_cai* settings_page) { m_settings_page = settings_page; }
  // The airport database worker: while it builds (or when it failed) one line shows under
  // the top row (DB1b). nullptr = no line.
  void set_database_cai(const mx::db::xp_db_service_cai* service) { m_database = service; }
  // build 33: called before a mission is flown (the host makes sure the random pack is there)
  std::function<void()> before_mission_use;

  // The missions folder changed: list it again next frame.
  void reload_missions_cai() { m_listed = false; }

  // Where checkpoints are, and the datarefs to restore (registry may be nullptr).
  void set_checkpoints_cai(std::filesystem::path saves_folder, mx::sim::dataref_registry_cai* datarefs)
  {
    m_saves_folder = std::move(saves_folder);
    m_datarefs     = datarefs;
  }

private:
  enum class page { missions, briefing, flying, end };

  void ui_missions_cai();
  void ui_briefing_cai();
  void ui_flying_cai();
  void ui_end_cai();

  std::filesystem::path missions_folder_cai() const;
  void                  refresh_cai();
  void                  open_cai(const std::filesystem::path& file);
  std::string           text_of_cai(const mx::mission::text_block& tb) const;

  mx::settings::settings_data&              m_settings;
  mx::engine::flight_session_cai&           m_flight;
  mx::sim::sim_interface_cai&               m_sim;
  const mx::mission::io::schema_checker_cai& m_checker;
  const mx::mission::io::object_finder_cai* m_finder;
  std::filesystem::path                     m_default_folder;

  page                                      m_page{ page::missions };
  bool                                      m_listed{ false };
  std::vector<mx::designer::mission_entry>  m_list;
  std::filesystem::path                     m_file;
  std::optional<mx::mission::io::load_result> m_loaded;
  std::string                               m_note;          // the result of "Move the plane"
  std::filesystem::path                     m_saves_folder;
  mx::sim::dataref_registry_cai*            m_datarefs{ nullptr };
  std::vector<mx::engine::checkpoint_entry> m_saves;
  bool                                      m_saves_listed{ false };
  settings_panel_cai* m_settings_page{ nullptr };
  const mx::db::xp_db_service_cai* m_database{ nullptr };
  bool                m_show_settings{ false };   // the Settings toggle is on
};

} // namespace mx::ui
