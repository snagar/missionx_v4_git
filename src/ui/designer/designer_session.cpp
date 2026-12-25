// =====================================================================================
// ui/designer/designer_session.cpp
// Developer: Snagar.Dev
//
// Role:
//   The Designer's shared state and actions, and its popups (see designer_session.hpp).
// =====================================================================================

#include "ui/designer/designer_session.hpp"

#include "core/mission/io/paths.hpp"

#include <algorithm>
#include <cfloat>
#include "core/designer/edit_ops.hpp"

#include <chrono>

#include "core/mission/io/mission_io.hpp"

#include <system_error>

#include <IconsFontAwesome5.h>
#include <fmt/format.h>
#include <imgui.h>
#include <misc/cpp/imgui_stdlib.h>

#include "core/log/log.hpp"
#include "core/util/utf8_path.hpp"
#include "ui/common/fields.hpp"
#include "ui/common/theme.hpp"
#include "ui/common/widgets.hpp"

namespace mx::ui
{
namespace
{

constexpr double      k_status_seconds = 5.0;
constexpr const char* k_popup_open     = "Open mission##designer";
constexpr const char* k_popup_new      = "New mission##designer";
constexpr const char* k_popup_save_as  = "Save mission as##designer";
constexpr const char* k_popup_discard  = "Discard changes##designer";
constexpr const char* k_popup_unsaved  = "Unsaved changes##designer";

// True for a folder or id name made of lowercase letters, digits and _ (as mission ids).
bool is_plain_name_cai(const std::string& name)
{
  if (name.empty())
    return false;
  for (char c : name)
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'))
      return false;
  return true;
}

} // namespace


// Keeps the shared objects. See designer_session.hpp.
designer_session_cai::designer_session_cai(mx::settings::settings_data& settings, const mx::sim::sim_interface_cai& sim,
                                           const mx::mission::io::schema_checker_cai& checker,
                                           const mx::mission::io::object_finder_cai* finder,
                                           std::filesystem::path default_missions_folder)
  : m_settings(settings), m_sim(sim), m_doc(checker, finder), m_default_folder(std::move(default_missions_folder))
{
}

// The missions folder.
std::filesystem::path designer_session_cai::missions_folder_cai() const
{
  return m_settings.missions_folder.empty() ? m_default_folder : mx::util::from_utf8_cai(m_settings.missions_folder);
}

// Opens a mission file.
bool designer_session_cai::open_cai(const std::filesystem::path& file)
{
  if (before_mission_use)
    before_mission_use();
  const auto& report = m_doc.open_cai(file);
  const auto  name   = mx::util::to_utf8_cai(file);
  m_opened_last      = true;

  // A file that is not even JSON opens empty: say so.
  if (report.has_errors() && m_doc.mission_cai().flight_plan.legs.empty())
  {
    set_status_cai("Could not read " + mx::util::to_utf8_cai(file.filename()) + ": " + report.results.front().text, true);
    LOG_WARN("designer: open {}: {}", name, report.results.front().text);
    m_has_mission = false;   // nothing usable: back to the start page
    return false;
  }

  m_settings.add_recent_cai(name);
  m_has_mission = true;
  set_status_cai(fmt::format("Opened {} ({} errors, {} warnings)", mx::util::to_utf8_cai(file.filename()), report.error_count(),
                             report.warning_count()),
                 false);
  LOG_INFO("designer: opened {} ({} errors, {} warnings)", name, report.error_count(), report.warning_count());
  // build 32: the pack layout (<pack>/mission/<pack>.json)
  if (const auto layout = mx::mission::io::layout_warning_cai(file); !layout.empty())
  {
    set_status_cai("Opened, but " + layout, true);
    LOG_WARN("designer: {}: {}", name, layout);
  }
  return true;
}

// Build 26: nothing is opened by itself; the start page offers the last mission first
// (marked "last open") with the recent ones.
void designer_session_cai::open_last_cai()
{
  m_opened_last = true;
}

// Close: asks first when there are changes.
void designer_session_cai::request_close_cai()
{
  if (!m_has_mission)
    return;
  show_popup_host_cai();
  if (m_doc.is_dirty_cai())
  {
    m_pending      = pending_action::close;
    m_want_unsaved = true;
  }
  else
    close_cai();
}

// Back to the start page. The last mission is forgotten, so it is not marked "last open".
void designer_session_cai::close_cai()
{
  m_has_mission = false;
  m_settings.last_mission.clear();
  m_doc.new_mission_cai(m_sim.plane_cai(), "my_mission", "My mission");   // an empty, unseen document
  m_auto_marked.clear();
  set_status_cai("Mission closed", false);
  LOG_INFO("designer: mission closed");
}

// A new mission at the plane.
void designer_session_cai::new_mission_cai(const std::string& id, const std::string& title)
{
  m_doc.new_mission_cai(m_sim.plane_cai(), id, title);
  m_auto_marked.clear();
  if (m_settings.designer_suggest_names || m_settings.designer_auto_markers)
    m_doc.apply_cai("new leg setup", [&](mx::mission::mission& m) {
      if (!m.flight_plan.legs.empty())
        after_new_leg_cai(m, m.flight_plan.legs.front().id);
    });
  m_opened_last = true;
  m_has_mission = true;
  set_status_cai("New mission at the plane's position", false);
  LOG_INFO("designer: new mission '{}'", id);
}

// "Leg <n>" for the leg's place in the flight plan.
std::string designer_session_cai::suggested_leg_title_cai(const mx::mission::mission& m, const std::string& leg_id)
{
  const auto& legs = m.flight_plan.legs;
  for (std::size_t i = 0; i < legs.size(); ++i)
    if (legs[i].id == leg_id)
      return "Leg " + std::to_string(i + 1);
  return "Leg";
}

// The Designer's opt-in helpers for a new leg (settings). See designer_session.hpp.
void designer_session_cai::after_new_leg_cai(mx::mission::mission& m, const std::string& leg_id)
{
  if (m_settings.designer_suggest_names)
    for (auto& l : m.flight_plan.legs)
      if (l.id == leg_id && !l.title)
        l.title = suggested_leg_title_cai(m, leg_id);
  after_target_change_cai(m, leg_id);
}

// The auto marker: once per leg, never again after the designer deleted it (FIXES D40).
void designer_session_cai::after_target_change_cai(mx::mission::mission& m, const std::string& leg_id)
{
  if (!m_settings.designer_auto_markers || m_auto_marked.count(leg_id) != 0)
    return;
  if (mx::designer::ops::add_target_marker_cai(m, leg_id))
    m_auto_marked.insert(leg_id);
}

// Saves to the current file.
void designer_session_cai::save_cai()
{
  if (!m_has_mission)
    return;
  if (m_doc.file_cai().empty())
  {
    request_save_as_cai();
    return;
  }
  const auto r = m_doc.save_cai();
  if (r.has_errors())
  {
    set_status_cai("Save failed: " + r.results.front().text, true);
    LOG_WARN("designer: save failed: {}", r.results.front().text);
  }
  else
  {
    set_status_cai("Saved " + mx::util::to_utf8_cai(m_doc.file_cai().filename()), false);
    LOG_INFO("designer: saved {}", mx::util::to_utf8_cai(m_doc.file_cai()));
  }
}

// Saves to <missions folder>/<folder_name>/mission/<folder_name>.json (build 32).
bool designer_session_cai::save_as_cai(const std::string& folder_name)
{
  // step 1: the folder (a reserved or odd name is refused)
  if (const auto why = mx::designer::folder_name_problem_cai(folder_name); !why.empty())
  {
    set_status_cai(why, true);
    return false;
  }
  const auto      folder = missions_folder_cai() / mx::util::from_utf8_cai(folder_name);
  std::error_code ec;
  std::filesystem::create_directories(folder / mx::mission::io::k_mission_subfolder, ec);
  if (ec)
  {
    set_status_cai("Cannot create " + mx::util::to_utf8_cai(folder) + ": " + ec.message(), true);
    return false;
  }

  // step 2: save, and remember it
  const auto file = mx::mission::io::pack_mission_file_cai(folder);
  const auto r    = m_doc.save_as_cai(file);
  if (r.has_errors())
  {
    set_status_cai("Save failed: " + r.results.front().text, true);
    return false;
  }
  m_settings.add_recent_cai(mx::util::to_utf8_cai(file));
  set_status_cai("Saved " + folder_name + "/mission/" + folder_name + ".json", false);
  LOG_INFO("designer: saved as {}", mx::util::to_utf8_cai(file));
  return true;
}

// Goes back to the saved file.
void designer_session_cai::discard_cai()
{
  if (m_doc.file_cai().empty())
    return;
  const auto file = m_doc.file_cai();
  open_cai(file);
  set_status_cai("Changes discarded", false);
}

// Open: asks first when there are changes.
void designer_session_cai::request_open_cai()
{
  show_popup_host_cai();
  if (m_doc.is_dirty_cai())
  {
    m_pending      = pending_action::open;
    m_want_unsaved = true;
  }
  else
    m_want_open = true;
}

// New: asks first when there are changes.
void designer_session_cai::request_new_cai()
{
  show_popup_host_cai();
  if (m_doc.is_dirty_cai())
  {
    m_pending      = pending_action::new_mission;
    m_want_unsaved = true;
  }
  else
    m_want_new = true;
}

// The keyboard shortcuts. See designer_session.hpp.
void designer_session_cai::ui_shortcuts_cai()
{
  const auto& io = ImGui::GetIO();
  if (!m_has_mission || !ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) || io.WantTextInput)
    return;   // no mission open: nothing to save or undo
  if (!(io.KeyCtrl || io.KeySuper))
    return;
  if (ImGui::IsKeyPressed(ImGuiKey_S, false))
    save_cai();
  else if (ImGui::IsKeyPressed(ImGuiKey_Z, false))
  {
    if (io.KeyShift)
      m_doc.redo_cai();
    else
      m_doc.undo_cai();
  }
  else if (ImGui::IsKeyPressed(ImGuiKey_Y, false))
    m_doc.redo_cai();
  else if (ImGui::IsKeyPressed(ImGuiKey_O, false))
    request_open_cai();
  else if (ImGui::IsKeyPressed(ImGuiKey_N, false))
    request_new_cai();
}

// Writes unsaved changes to the recovery folder. See designer_session.hpp.
std::filesystem::path designer_session_cai::save_recovery_cai()
{
  if (!m_doc.is_dirty_cai())
    return {};
  const auto      folder = missions_folder_cai() / "_recovery";
  std::error_code ec;
  std::filesystem::create_directories(folder, ec);
  const auto now  = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
  const auto name = fmt::format("{}_{}.json", m_doc.mission_cai().info.id.empty() ? "mission" : m_doc.mission_cai().info.id,
                                static_cast<long long>(now));
  const auto file = folder / name;
  const auto r    = mx::mission::io::save_mission_cai(m_doc.mission_cai(), file);
  if (r.has_errors())
  {
    LOG_WARN("designer: recovery save failed: {}", r.results.front().text);
    return {};
  }
  LOG_WARN("designer: unsaved changes written to {}", mx::util::to_utf8_cai(file));
  return file;
}

// Test fly. See designer_session.hpp.
bool designer_session_cai::test_fly_cai()
{
  if (m_flight == nullptr || !m_has_mission)
    return false;
  if (!m_sim.is_ready_cai())
  {
    set_status_cai("X-Plane is still loading the world", true);
    return false;
  }
  if (m_doc.report_cai().has_errors())
  {
    set_status_cai("Fix the errors first (see Problems)", true);
    return false;
  }
  if (before_mission_use)
    before_mission_use();
  const auto folder = m_doc.file_cai().empty() ? missions_folder_cai() : mx::mission::io::pack_folder_cai(m_doc.file_cai());
  m_flight->start_cai(m_doc.mission_cai(), folder, true, m_doc.file_cai());
  set_status_cai("Test fly started", false);
  return true;
}

// The status line.
std::string designer_session_cai::status_cai() const
{
  return ImGui::GetTime() - m_status_time < k_status_seconds ? m_status : std::string{};
}

// Sets the status line.
void designer_session_cai::set_status_cai(std::string text, bool is_error)
{
  m_status       = std::move(text);
  m_status_error = is_error;
  m_status_time  = ImGui::GetCurrentContext() != nullptr ? ImGui::GetTime() : 0.0;
}

// Draws the popups. See designer_session.hpp.
void designer_session_cai::ui_popups_cai()
{
  // step 1: open what was asked for (popups must open inside the window that draws them)
  if (m_want_open)
  {
    m_open_list = mx::designer::list_missions_cai(missions_folder_cai());
    ImGui::OpenPopup(k_popup_open);
  }
  if (m_want_new)
    ImGui::OpenPopup(k_popup_new);
  if (m_want_save_as)
  {
    m_save_folder  = m_doc.mission_cai().info.id;
    m_save_folders = mx::designer::list_folders_cai(missions_folder_cai());
    ImGui::OpenPopup(k_popup_save_as);
  }
  if (m_want_discard)
    ImGui::OpenPopup(k_popup_discard);
  if (m_want_unsaved)
    ImGui::OpenPopup(k_popup_unsaved);
  m_want_open = m_want_new = m_want_save_as = m_want_discard = m_want_unsaved = false;

  // step 2: draw them
  ui_open_popup_cai();
  ui_new_popup_cai();
  ui_save_as_popup_cai();
  ui_discard_popup_cai();
  ui_unsaved_popup_cai();
}

// "Unsaved changes": save first, continue without saving, or cancel.
void designer_session_cai::ui_unsaved_popup_cai()
{
  ui_popup_center_next_cai();
  if (!ImGui::BeginPopupModal(k_popup_unsaved, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove))
    return;
  ImGui::TextUnformatted("This mission has changes that are not saved.");
  ImGui::Spacing();

  auto lmbda_continue = [&]() {
    if (m_pending == pending_action::open)
      m_want_open = true;
    else if (m_pending == pending_action::new_mission)
      m_want_new = true;
    else if (m_pending == pending_action::close)
      close_cai();
    m_pending = pending_action::none;
    ImGui::CloseCurrentPopup();
  };

  const bool has_file = !m_doc.file_cai().empty();
  if (ui_color_button_cai(ICON_FA_SAVE " Save, then continue", ImVec2(0, 0), theme::k_saved, has_file))
  {
    save_cai();
    if (!m_doc.is_dirty_cai())
      lmbda_continue();
  }
  if (!has_file && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ui_tooltip_cai("A new mission has no file yet: use Save as first, or continue without saving.");
  ImGui::SameLine();
  if (ui_color_button_cai("Continue without saving", ImVec2(0, 0), theme::k_error))
    lmbda_continue();
  ImGui::SameLine();
  if (ui_button_cai("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape))
  {
    m_pending = pending_action::none;
    ImGui::CloseCurrentPopup();
  }
  ImGui::EndPopup();
}

// The Open popup: the missions in the folder, recent files, and any other file.
void designer_session_cai::ui_open_popup_cai()
{
  ui_popup_center_next_cai();
  if (!ImGui::BeginPopupModal(k_popup_open, nullptr, ImGuiWindowFlags_NoMove))
    return;

  // step 1: the missions folder
  ImGui::TextColored(theme::k_text_dim, "Folder: %s", mx::util::to_utf8_cai(missions_folder_cai()).c_str());
  ImGui::SameLine();
  ui_help_marker_cai("Missions are <folder>/mission/<folder>.json in this folder.\nThe folder can be changed in the settings.");

  // step 2: the list
  ImGui::BeginChild("##missions", ImVec2(0, ImGui::GetTextLineHeightWithSpacing() * 10.0f), ImGuiChildFlags_Borders);
  if (m_open_list.empty())
    ImGui::TextColored(theme::k_text_dim, "No missions found in this folder.");
  std::filesystem::path chosen;
  bool                  deleted = false;   // build 89 fix1: the list is read again after the loop
  for (const auto& e : m_open_list)
  {
    ImGui::PushID(mx::util::to_utf8_cai(e.file).c_str());
    const std::string label = e.readable ? fmt::format("{}   {}   ({} legs){}", e.name, e.title, e.legs, e.same_format ? "" : "   [other format]")
                                         : e.name + "   (cannot be read)";
    // build 89 fix1: a generated mission can be deleted here too (never a hand-made one)
    const bool  generated = mx::designer::is_generated_entry_cai(e);
    const float delete_w  = generated ? ImGui::CalcTextSize(ICON_FA_TRASH " Delete? click again").x + ImGui::GetStyle().FramePadding.x * 2.0f +
                                         ImGui::GetStyle().ItemSpacing.x
                                      : 0.0f;
    if (ImGui::Selectable(label.c_str(), false, ImGuiSelectableFlags_AllowDoubleClick, ImVec2(ImGui::GetContentRegionAvail().x - delete_w, 0.0f)))
      chosen = e.file;
    if (generated)
    {
      ImGui::SameLine();
      std::error_code   same_error;
      const auto        pack     = mx::mission::io::pack_folder_cai(e.file);
      const bool        open_now = !m_doc.file_cai().empty() && std::filesystem::equivalent(mx::mission::io::pack_folder_cai(m_doc.file_cai()), pack, same_error);
      const bool        flown    = m_flight != nullptr && m_flight->flies_from_cai(pack);
      const std::string why      = flown ? "It is being flown: stop it first" : open_now ? "It is open in the Designer: open another mission first" : std::string{};
      if (ui_delete_button_cai(mx::util::to_utf8_cai(e.file), m_delete_armed, m_delete_armed_at, why))
      {
        const auto done = mx::designer::delete_generated_cai(e, missions_folder_cai());
        set_status_cai(done.text, !done.ok);
        deleted = true;
      }
    }
    if (!e.note.empty())   // build 32: a layout remark (old layout, name, several files)
      ImGui::TextColored(theme::k_warn_text, "    " ICON_FA_EXCLAMATION_TRIANGLE " %s", e.note.c_str());
    ImGui::PopID();
  }
  ImGui::EndChild();
  if (deleted)
    m_open_list = mx::designer::list_missions_cai(missions_folder_cai());

  // step 3: recent files and any other file
  if (!m_settings.recent_missions.empty() && ImGui::BeginCombo("Recent", "Pick a recent mission"))
  {
    for (const auto& r : m_settings.recent_missions)
      if (ImGui::Selectable(r.c_str()))
        chosen = mx::util::from_utf8_cai(r);
    ImGui::EndCombo();
  }
  ImGui::SetNextItemWidth(-90.0f);
  ImGui::InputTextWithHint("##path", "Other file: full path to a mission .json", &m_open_path);
  ImGui::SameLine();
  if (ui_button_cai("Open file", ImVec2(80.0f, 0)) && !m_open_path.empty())
    chosen = mx::util::from_utf8_cai(m_open_path);

  ImGui::Spacing();
  if (ui_button_cai("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape))
    ImGui::CloseCurrentPopup();

  if (!chosen.empty())
  {
    open_cai(chosen);
    ImGui::CloseCurrentPopup();
  }
  ImGui::EndPopup();
}

// The New mission popup: id and title; the mission starts at the plane.
void designer_session_cai::ui_new_popup_cai()
{
  ui_popup_center_next_cai();
  if (!ImGui::BeginPopupModal(k_popup_new, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove))
    return;

  ImGui::SetNextItemWidth(220.0f);
  ImGui::InputText("Id", &m_new_id, ImGuiInputTextFlags_CallbackCharFilter, id_char_filter_cai);   // build 49: lower case as typed
  ImGui::SameLine();
  ui_help_marker_cai("Lowercase letters, digits and _ only. It is also the folder name when you save.");
  ImGui::SetNextItemWidth(220.0f);
  ImGui::InputText("Title", &m_new_title);

  const auto plane = m_sim.plane_cai();
  ImGui::TextColored(theme::k_text_dim, ICON_FA_PLANE " Starts at the plane: %.5f %.5f", plane.lat, plane.lon);

  const bool ok = is_plain_name_cai(m_new_id) && !m_new_title.empty();
  if (!ok)
    ImGui::TextColored(theme::k_error_text, "The id needs lowercase letters, digits or _; the title cannot be empty.");

  if (ui_button_cai("Create", ImVec2(100.0f, 0), ok))
  {
    new_mission_cai(m_new_id, m_new_title);
    ImGui::CloseCurrentPopup();
  }
  ImGui::SameLine();
  if (ui_button_cai("Cancel", ImVec2(100.0f, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
    ImGui::CloseCurrentPopup();
  ImGui::EndPopup();
}

// The Save as popup: the folder name inside the missions folder.
void designer_session_cai::ui_save_as_popup_cai()
{
  // build 36: the popup fits the window it opens from (the Designer window can be narrow)
  const float host_w = ImGui::GetWindowWidth();
  const float wrap_w = std::max(ImGui::GetFontSize() * 14.0f, std::min(ImGui::GetFontSize() * 30.0f, host_w - ImGui::GetStyle().WindowPadding.x * 4.0f));
  ui_popup_center_next_cai();
  ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(wrap_w + ImGui::GetStyle().WindowPadding.x * 2.0f, FLT_MAX));
  if (!ImGui::BeginPopupModal(k_popup_save_as, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove))
    return;

  // step 1: what happens (wrapped)
  const std::string root = mx::util::to_utf8_cai(missions_folder_cai());
  const std::string name = m_save_folder.empty() ? "<name>" : m_save_folder;
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wrap_w);
  ImGui::TextWrapped("Each mission has its own folder. The name you type is the folder's name:");
  ImGui::PushStyleColor(ImGuiCol_Text, theme::k_text_dim);
  ImGui::TextWrapped("%s/%s/mission/%s.json", root.c_str(), name.c_str(), name.c_str());
  ImGui::PopStyleColor();
  ImGui::TextWrapped("The folder is created when it does not exist yet. Put the mission's sounds, 3D objects, "
                     "images and texts in its sound/, obj/, images/ and text/ folders: paths in the mission start at "
                     "this folder (\"obj/car.obj\").");
  ImGui::PopTextWrapPos();
  ImGui::Spacing();

  // step 2: the name
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Folder name");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(240.0f);
  ImGui::InputText("##folder", &m_save_folder);

  std::error_code   ec;
  const std::string problem      = mx::designer::folder_name_problem_cai(m_save_folder);
  const bool        ok           = problem.empty();
  const bool        folder_there = ok && std::filesystem::exists(missions_folder_cai() / m_save_folder, ec);
  const bool        exists       = ok && std::filesystem::exists(mx::mission::io::pack_mission_file_cai(missions_folder_cai() / m_save_folder), ec);
  if (!ok)
    ImGui::TextColored(theme::k_error_text, ICON_FA_TIMES_CIRCLE " %s", problem.c_str());
  else if (exists)
    ImGui::TextColored(theme::k_warn_text, ICON_FA_EXCLAMATION_TRIANGLE " This folder already has this mission file: it will be replaced.");
  else if (folder_there)
    ImGui::TextColored(theme::k_text_dim, "The folder exists; the mission file will be added to it.");
  else
    ImGui::TextColored(theme::k_saved_text, ICON_FA_FOLDER_PLUS " A new folder will be created.");

  // step 3: the folders that exist (click = use the name)
  ImGui::Spacing();
  ImGui::TextColored(theme::k_text_dim, "Folders in the missions folder (%zu):", m_save_folders.size());
  ImGui::BeginChild("##folders", ImVec2(wrap_w, ImGui::GetTextLineHeightWithSpacing() * 6.0f), ImGuiChildFlags_Borders);
  if (m_save_folders.empty())
    ImGui::TextColored(theme::k_text_dim, "(none yet)");
  for (const auto& f : m_save_folders)
  {
    const bool reserved = !mx::designer::folder_name_problem_cai(f).empty();
    if (reserved)
      ImGui::TextColored(theme::k_text_dim, ICON_FA_LOCK " %s  (kept for the plugin)", f.c_str());
    else if (ImGui::Selectable((ICON_FA_FOLDER " " + f).c_str(), f == m_save_folder))
      m_save_folder = f;
  }
  ImGui::EndChild();

  // build 37: the button says what it does (FIXES D79)
  const char* save_label = exists ? ICON_FA_SAVE " Replace the mission" : (folder_there ? ICON_FA_SAVE " Save into this folder" : ICON_FA_FOLDER_PLUS " Create folder and save");
  if (ui_button_cai(save_label, ImVec2(0, 0), ok))
  {
    if (save_as_cai(m_save_folder))
      ImGui::CloseCurrentPopup();
  }
  ImGui::SameLine();
  if (ui_button_cai("Cancel", ImVec2(100.0f, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
    ImGui::CloseCurrentPopup();
  ImGui::EndPopup();
}

// The Discard popup: "are you sure".
void designer_session_cai::ui_discard_popup_cai()
{
  const auto answer = ui_popup_confirm_cai(k_popup_discard, "Discard all changes since the last save?\nThis cannot be undone.",
                                           "Discard", "Keep editing", true);
  if (answer == confirm_result::yes)
    discard_cai();
}

} // namespace mx::ui
