#pragma once
// =====================================================================================
// ui/designer/designer_session.hpp
// Developer: Snagar.Dev
//
// Role:
//   What the Designer windows share: the document being edited, the sim, the settings,
//   the missions folder, and the actions that more than one window offers (new, open,
//   save, save as, discard, reload). One session; the outline, the capture toolbar and
//   (later) the inspector all use it.
//
// Functions:
//   doc_cai()             - the document (mission, undo / redo, selection, checks).
//   sim_cai(), settings_cai()
//   missions_folder_cai() - the settings' folder, or <X-Plane>/Custom Scenery/missionx_v4.
//   open_cai()            - opens a mission file (and puts it first in the recent list).
//   open_last_cai()       - opens the last mission once, when the Designer is first shown.
//   new_mission_cai()     - a new mission at the plane's position.
//   save_cai()            - saves to the current file.
//   save_as_cai()         - saves to <missions folder>/<folder name>/mission/<folder name>.json.
//   discard_cai()         - goes back to the saved file (the caller asks first).
//   status_cai()          - the last action's result, for the status strip (shown 5 s).
//   ui_popups_cai()       - draws the Open, New and Save as popups when requested.
//   request_open_cai(), request_new_cai(), request_save_as_cai(), request_discard_cai()
//                         - ask for a popup; it opens in the next frame of the window
//                           that calls ui_popups_cai(). Open and New ask first
//                           ("Unsaved changes") when there are changes.
//   ui_shortcuts_cai()    - Ctrl+S, Ctrl+Z, Ctrl+Y (Ctrl+Shift+Z), Ctrl+O, Ctrl+N in the
//                           calling window (not while typing in a text field).
//   save_recovery_cai()   - unsaved changes at shutdown go to
//                           <missions folder>/_recovery/<id>_<time>.json (never lost).
// =====================================================================================

#include <filesystem>
#include <cstdint>
#include <functional>
#include <optional>
#include <utility>
#include <set>
#include <string>
#include <vector>

#include "core/designer/document.hpp"
#include "core/engine/flight_session.hpp"
#include "ui/common/window_list.hpp"
#include "core/designer/mission_list.hpp"
#include "core/settings/settings.hpp"
#include "core/sim/sim_interface.hpp"

namespace mx::db
{
class xp_db_service_cai;
}

namespace mx::ui
{

// designer_session_cai
// Role: what the Designer windows share (see the file comment).
class designer_session_cai
{
public:
  // All arguments must live longer than the session. "finder" may be nullptr.
  // "default_missions_folder" is used when the settings name no folder.
  designer_session_cai(mx::settings::settings_data& settings, const mx::sim::sim_interface_cai& sim,
                       const mx::mission::io::schema_checker_cai& checker, const mx::mission::io::object_finder_cai* finder,
                       std::filesystem::path default_missions_folder);

  mx::designer::document_cai&             doc_cai() { return m_doc; }
  const mx::sim::sim_interface_cai&       sim_cai() const { return m_sim; }
  mx::settings::settings_data&            settings_cai() { return m_settings; }

  // The missions folder: the settings' folder, or the default one.
  std::filesystem::path missions_folder_cai() const;

  // Opens a mission file. Returns false when it could not be read at all.
  bool open_cai(const std::filesystem::path& file);

  // True once a mission was made or opened (build 26): before that the Designer shows its
  // start page and everything that edits is disabled. close_cai() goes back to it.
  bool has_mission_cai() const { return m_has_mission; }
  void request_close_cai();   // asks first when there are changes
  void close_cai();

  // Opens the last mission once (the first time the Designer is shown). When there is
  // none, starts a new mission at the plane.
  void open_last_cai();

  // A new mission at the plane's position.
  void new_mission_cai(const std::string& id, const std::string& title);

  // Saves to the current file. A new mission opens the Save as popup instead.
  void save_cai();

  // Saves to <missions folder>/<folder_name>/mission/<folder_name>.json (build 32).
  bool save_as_cai(const std::string& folder_name);

  // Goes back to the saved file (the caller asked the user first).
  void discard_cai();

  // The last action's result for the status strip ("" when there is none, or older than 5 s).
  std::string status_cai() const;

  // True when the last status is an error (shown in red).
  bool status_is_error_cai() const { return m_status_error; }

  // Ask for a popup; it opens in the next frame.
  void request_open_cai();
  void request_new_cai();
  void request_save_as_cai()
  {
    m_want_save_as = true;
    show_popup_host_cai();
  }
  void request_discard_cai()
  {
    m_want_discard = true;
    show_popup_host_cai();
  }

  // The windows the Designer may open (FIXES D3, D4). nullptr = none.
  void             set_windows_cai(const window_list_cai* windows) { m_windows = windows; }
  const window_list_cai* windows_cai() const { return m_windows; }

  // The window ids the Designer uses.
  static constexpr const char* k_outline_id   = "designer_outline";
  static constexpr const char* k_inspector_id = "designer_inspector";
  static constexpr const char* k_object_browser_id = "object_browser";   // step 14a
  static constexpr const char* k_map_id = "designer_map";   // step M1a-1

  // build 32: a leg's Map icon (outline, Inspector). Set by the host: opens the Map window
  // and centres it on the leg's target.
  std::function<void(const std::string& leg_id)> show_leg_on_map;

  // build 33: called before a mission is opened or test-flown (the host makes sure the
  // random pack is there).
  std::function<void()> before_mission_use;

  // M1a-2: the airport database, for the start page's status line (set by the host).
  const mx::db::xp_db_service_cai* database{ nullptr };

  // Draws the Open, New, Save as and Discard popups (call once per frame, from one window).
  void ui_popups_cai();

  // The Designer's keyboard shortcuts, for the window being drawn.
  void ui_shortcuts_cai();

  // Writes unsaved changes to the recovery folder. Returns the file ("" when nothing to save).
  std::filesystem::path save_recovery_cai();

  // The flight session for "Test fly" (nullptr = no Test fly button).
  void                            set_flight_cai(mx::engine::flight_session_cai* flight) { m_flight = flight; }
  mx::engine::flight_session_cai* flight_cai() { return m_flight; }

  // Flies the mission being edited (a copy; no need to save first). False when it has errors.
  bool test_fly_cai();

  // Opt-in helpers (settings designer_suggest_names / designer_auto_markers), called inside
  // an apply_cai() lambda: a new leg gets "Leg <n>" and one marker at its target; a leg
  // whose target task changed gets the marker. A leg gets an auto marker once only.
  static std::string suggested_leg_title_cai(const mx::mission::mission& m, const std::string& leg_id);
  void               after_new_leg_cai(mx::mission::mission& m, const std::string& leg_id);
  void               after_target_change_cai(mx::mission::mission& m, const std::string& leg_id);

  // Sets the status line (shown for 5 seconds; errors in red).
  void set_status_cai(std::string text, bool is_error);

  // build 40: "Pick on map" for a lat, lon field. The field asks (with its ImGui id), the
  // host opens the map (open_map), a click on the map finishes it, and the field takes
  // the result on its next frame (then the normal edit path keeps an undo step).
  struct map_pick_request
  {
    std::uint32_t field{ 0 };
    std::string   prompt;   // "Click the start position"
  };
  void request_map_pick_cai(std::uint32_t field, std::string prompt)
  {
    m_pick = map_pick_request{ field, std::move(prompt) };
    m_pick_result.reset();
    if (open_map)
      open_map();
  }
  void cancel_map_pick_cai() { m_pick.reset(); }
  [[nodiscard]] const std::optional<map_pick_request>& map_pick_cai() const { return m_pick; }
  void finish_map_pick_cai(double lat, double lon)
  {
    if (!m_pick)
      return;
    m_pick_result = pick_result{ m_pick->field, lat, lon };
    m_pick.reset();
  }
  // The result for this field, once (std::nullopt = none).
  std::optional<std::pair<double, double>> take_map_pick_cai(std::uint32_t field)
  {
    if (!m_pick_result || m_pick_result->field != field)
      return std::nullopt;
    const auto out = std::make_pair(m_pick_result->lat, m_pick_result->lon);
    m_pick_result.reset();
    return out;
  }
  // build 40: opens the Map window (set by the host).
  std::function<void()> open_map;

  // build 42: opens the Map window and centres it on a point, marked with its label (set by
  // the host). The outline's and the Inspector's map icons use it.
  std::function<void(double lat, double lon, const std::string& label)> show_point_on_map;
  // build 62: the Start / leg targets at a ramp that may not suit the plane type (filled by
  // the map, which has the airport database): the outline marks them
  std::vector<std::pair<mx::designer::item_ref, std::string>> ramp_warnings;

private:
  struct pick_result
  {
    std::uint32_t field{ 0 };
    double        lat{ 0.0 };
    double        lon{ 0.0 };
  };
  std::optional<map_pick_request> m_pick;
  std::optional<pick_result>      m_pick_result;

  // The popups.
  void ui_open_popup_cai();
  void ui_new_popup_cai();
  void ui_save_as_popup_cai();
  void ui_discard_popup_cai();
  void ui_unsaved_popup_cai();

  // The popups live in the outline window: make sure it is open (FIXES D4).
  void show_popup_host_cai() const
  {
    if (m_windows != nullptr)
      m_windows->set_open_cai(k_outline_id, true);
  }

  const window_list_cai* m_windows{ nullptr };
  std::set<std::string>  m_auto_marked;   // legs that got their auto marker (never again)

  // What waits behind the "Unsaved changes" popup.
  enum class pending_action { none, open, new_mission, close };
  pending_action m_pending{ pending_action::none };
  bool           m_has_mission{ false };   // a mission is open (else: the start page)
  bool           m_want_unsaved{ false };

  mx::settings::settings_data&              m_settings;
  const mx::sim::sim_interface_cai&         m_sim;
  mx::designer::document_cai                m_doc;
  std::filesystem::path                     m_default_folder;

  bool        m_opened_last{ false };
  std::string m_status;
  bool        m_status_error{ false };
  double      m_status_time{ -100.0 };

  mx::engine::flight_session_cai* m_flight{ nullptr };

  bool m_want_open{ false };
  bool m_want_new{ false };
  bool m_want_save_as{ false };
  bool m_want_discard{ false };

  std::vector<mx::designer::mission_entry> m_open_list;     // filled when the Open popup opens
  std::string                              m_delete_armed;  // build 89 fix1: the row asked to delete (two clicks)
  double                                   m_delete_armed_at{ 0.0 };
  std::string                              m_open_path;     // the "other file" field
  std::string                              m_new_id{ "my_mission" };
  std::string                              m_new_title{ "My mission" };
  std::string                              m_save_folder;
  std::vector<std::string>                 m_save_folders;   // the folders that exist (Save as)
};

} // namespace mx::ui
