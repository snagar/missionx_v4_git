// =====================================================================================
// core/designer/document.cpp
// Developer: Snagar.Dev
//
// Role:
//   One mission being edited in the Designer (see document.hpp).
//
// Unsaved state:
//   Every state of the mission gets its own version number. Undo / redo bring back the
//   version that state had, so "undo, then redo back to the saved state" is clean again.
// =====================================================================================

#include "core/designer/document.hpp"

#include <utility>

#include "core/mission/defaults.hpp"
#include "core/mission/io/checks.hpp"
#include "core/mission/io/json_write.hpp"
#include "core/util/utf8_path.hpp"

namespace mx::designer
{
namespace
{

constexpr double k_feet_per_meter = 1.0 / 0.3048;

} // namespace


// Keeps the checker and the library lookup for later checks.
document_cai::document_cai(const mx::mission::io::schema_checker_cai& checker, const mx::mission::io::object_finder_cai* finder)
  : m_checker(checker), m_finder(finder)
{
}

// Loads a mission file. See document.hpp.
const mx::mission::io::load_report& document_cai::open_cai(const std::filesystem::path& file)
{
  auto result = mx::mission::io::load_mission_cai(file, m_checker, m_finder);

  m_mission = std::move(result.data);
  m_report  = std::move(result.report);
  m_file    = file;
  m_selected = {};
  m_undo.clear();
  m_redo.clear();
  m_version       = m_next_version++;
  m_saved_version = m_version;
  return m_report;
}

// A new mission at the plane's position. See document.hpp.
void document_cai::new_mission_cai(const mx::sim::plane_state& plane, const std::string& id, const std::string& title)
{
  namespace mm = mx::mission;

  // step 1: the mission and where it starts
  mm::mission m;
  m.info.id    = id;
  m.info.title = title;

  m.start.lat         = plane.lat;
  m.start.lon         = plane.lon;
  m.start.elev_ft     = plane.elev_m * k_feet_per_meter;
  m.start.heading_deg = mm::round_heading_cai(plane.heading_deg);   // build 48: 2 decimals

  mm::briefer_info b;
  b.text.how = mm::text_block::form::lines;
  b.text.lines.push_back("Write the briefing here.");
  m.briefer = std::move(b);

  // step 2: one leg at the same place, with one landing task, so the mission is valid
  mm::leg l;
  l.id         = "leg_1";

  mm::task t;
  t.id = "land";
  mm::task_location loc;
  mm::area_circle   circle;
  circle.radius_m = 50.0;
  circle.center   = mm::center_ref{};
  circle.center->at = mm::point{ plane.lat, plane.lon, {}, {} };
  loc.where.shape = circle;
  loc.on_ground   = true;
  t.kind          = std::move(loc);
  l.tasks.push_back(std::move(t));
  l.target.task = "land";   // the leg's target is its landing task (FIXES D30)
  m.flight_plan.legs.push_back(std::move(l));

  // step 3: a fresh, unsaved document
  m_mission  = std::move(m);
  m_file.clear();
  m_selected = {};
  m_undo.clear();
  m_redo.clear();
  m_version       = m_next_version++;
  m_saved_version = 0;   // never saved
  check_cai();
}

// Saves to the current file. See document.hpp.
mx::mission::io::load_report document_cai::save_cai()
{
  if (m_file.empty())
  {
    mx::mission::io::load_report r;
    r.add_error("/", "this mission has no file yet; use Save as");
    return r;
  }
  return save_as_cai(m_file);
}

// Saves to "file", which becomes the current file. See document.hpp.
mx::mission::io::load_report document_cai::save_as_cai(const std::filesystem::path& file)
{
  auto r = mx::mission::io::save_mission_cai(m_mission, file);
  if (!r.has_errors())
  {
    m_file          = file;
    m_saved_version = m_version;
    check_cai();   // file checks can change when the folder changes
  }
  return r;
}

// Makes one change. See document.hpp.
void document_cai::apply_cai(const std::string& label, const std::function<void(mx::mission::mission&)>& lmbda_change)
{
  // step 1: keep the mission as it is now, for undo
  m_undo.push_back({ label, m_mission, m_version });
  if (m_undo.size() > k_undo_limit)
    m_undo.pop_front();
  m_redo.clear();

  // step 2: change it, give it a new version, check it again
  lmbda_change(m_mission);
  m_version = m_next_version++;
  fix_selection_cai();
  check_cai();
}

// Goes one step back. See document.hpp.
bool document_cai::undo_cai()
{
  if (m_undo.empty())
    return false;

  undo_step step = std::move(m_undo.back());
  m_undo.pop_back();
  m_redo.push_back({ step.label, std::move(m_mission), m_version });

  m_mission = std::move(step.data);
  m_version = step.version;
  fix_selection_cai();
  check_cai();
  return true;
}

// Goes one step forward. See document.hpp.
bool document_cai::redo_cai()
{
  if (m_redo.empty())
    return false;

  undo_step step = std::move(m_redo.back());
  m_redo.pop_back();
  m_undo.push_back({ step.label, std::move(m_mission), m_version });

  m_mission = std::move(step.data);
  m_version = step.version;
  fix_selection_cai();
  check_cai();
  return true;
}

// Runs the schema check and checks 3-7. See document.hpp.
void document_cai::check_cai()
{
  m_report = {};

  // step 1: the schema check works on JSON, so build it from the structs
  const bool schema_ok = m_checker.validate_cai(mx::mission::io::write_mission_cai(m_mission), m_report);

  // step 2: checks 3-7, only when the schema check passed (as when loading)
  if (schema_ok)
  {
    mx::mission::io::check_options options;
    if (!m_file.empty())
      options.folders = mx::mission::io::folders_for_file_cai(m_file);
    options.finder = m_finder;
    mx::mission::io::run_checks_cai(m_mission, options, m_report);
  }
}

// A name for the window title. See document.hpp.
std::string document_cai::display_name_cai() const
{
  std::string name = m_file.empty() ? std::string("New mission") : mx::util::to_utf8_cai(m_file.filename());
  if (is_dirty_cai())
    name += " *";
  return name;
}

// Clears the selection when its item is gone.
void document_cai::fix_selection_cai()
{
  if (!item_exists_cai(m_mission, m_selected))
    m_selected = {};
}

} // namespace mx::designer
