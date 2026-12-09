#pragma once
// =====================================================================================
// core/designer/document.hpp
// Developer: Snagar.Dev
//
// Role:
//   One mission being edited in the Designer: the mission, its file, the unsaved state,
//   undo / redo, the selection, and the latest check results. No UI here, so all of it
//   is tested without windows.
//
// Functions:
//   open_cai()          - loads a mission file (it always opens, even with errors).
//   new_mission_cai()   - a new mission that starts at the plane's position.
//   save_cai()          - saves to the current file.
//   save_as_cai()       - saves to a new file, which becomes the current one.
//   apply_cai()         - makes one change: keeps an undo step, marks unsaved, checks again.
//   undo_cai() / redo_cai(), can_undo_cai() / can_redo_cai(), undo_label_cai() / redo_label_cai()
//   select_cai() / selected_cai() - the selection (cleared when its item is gone).
//   check_cai()         - runs the schema check and checks 3-7 on the current mission.
//   mission_cai(), report_cai(), file_cai(), is_dirty_cai(), display_name_cai()
//
// Flow:
//   open_cai() / new_mission_cai()
//   -> UI reads mission_cai() / report_cai()
//   -> UI edit committed -> apply_cai("set leg title", lmbda) -> check_cai()
//   -> undo_cai() / redo_cai() -> check_cai()
//   -> save_cai()
//
// Undo rules:
//   - One step per apply_cai(). A text field calls it once, when editing ends (not on
//     every key press).
//   - Each step is a full copy of the mission (cheap at mission sizes).
//   - At most k_undo_limit steps; the oldest is dropped.
// =====================================================================================

#include <cstddef>
#include <deque>
#include <filesystem>
#include <functional>
#include <string>

#include "core/designer/item_ref.hpp"
#include "core/mission/io/mission_io.hpp"
#include "core/sim/sim_interface.hpp"

namespace mx::designer
{

inline constexpr std::size_t k_undo_limit = 100;

// document_cai
// Role: one mission being edited (see the file comment).
class document_cai
{
public:
  // "checker" and "finder" must live longer than the document. finder may be nullptr.
  document_cai(const mx::mission::io::schema_checker_cai& checker, const mx::mission::io::object_finder_cai* finder);

  // Loads a mission file. It always opens, even with errors, so it can be fixed.
  // Clears undo / redo and the selection. Returns the load report.
  const mx::mission::io::load_report& open_cai(const std::filesystem::path& file);

  // A new, unsaved mission that starts at the plane's position, with one leg whose
  // target is also there (so it is valid from the start).
  void new_mission_cai(const mx::sim::plane_state& plane, const std::string& id, const std::string& title);

  // Saves to the current file. A new mission has no file yet: use save_as_cai().
  mx::mission::io::load_report save_cai();

  // Saves to "file", which becomes the current file.
  mx::mission::io::load_report save_as_cai(const std::filesystem::path& file);

  // Makes one change. "label" names it for the Undo button ("set leg title").
  void apply_cai(const std::string& label, const std::function<void(mx::mission::mission&)>& lmbda_change);

  // Goes one step back / forward. Returns false when there is nothing to undo / redo.
  bool undo_cai();
  bool redo_cai();

  // True when there is something to undo / redo.
  bool can_undo_cai() const { return !m_undo.empty(); }
  bool can_redo_cai() const { return !m_redo.empty(); }

  // The label of the step that undo / redo would change (empty when none).
  std::string undo_label_cai() const { return m_undo.empty() ? std::string{} : m_undo.back().label; }
  std::string redo_label_cai() const { return m_redo.empty() ? std::string{} : m_redo.back().label; }

  // Selects an item (none to clear).
  void select_cai(const item_ref& item) { m_selected = item; }

  // The selected item.
  const item_ref& selected_cai() const { return m_selected; }

  // Runs the schema check and checks 3-7 on the current mission.
  void check_cai();

  // The mission, read only. Changes go through apply_cai().
  const mx::mission::mission& mission_cai() const { return m_mission; }

  // The latest check results.
  const mx::mission::io::load_report& report_cai() const { return m_report; }

  // The current file (empty for a new mission not saved yet).
  const std::filesystem::path& file_cai() const { return m_file; }

  // True when there are changes since the last save (or open).
  bool is_dirty_cai() const { return m_version != m_saved_version; }

  // A name for the window title: "random.json", "random.json *", "New mission *".
  std::string display_name_cai() const;

private:
  // undo_step
  // Role: the mission as it was before one change.
  struct undo_step
  {
    std::string           label;
    mx::mission::mission  data;
    std::size_t           version{ 0 };
  };

  // Clears the selection when its item is gone.
  void fix_selection_cai();

  const mx::mission::io::schema_checker_cai& m_checker;
  const mx::mission::io::object_finder_cai*  m_finder{ nullptr };

  mx::mission::mission         m_mission;
  mx::mission::io::load_report m_report;
  std::filesystem::path        m_file;
  item_ref                     m_selected;

  std::deque<undo_step> m_undo;
  std::deque<undo_step> m_redo;
  std::size_t           m_version{ 0 };        // changes on every apply / undo / redo
  std::size_t           m_saved_version{ 0 };  // m_version at the last save or open
  std::size_t           m_next_version{ 1 };
};

} // namespace mx::designer
