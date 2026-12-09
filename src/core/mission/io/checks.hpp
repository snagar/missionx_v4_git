#pragma once
// =====================================================================================
// core/mission/io/checks.hpp
// Developer: Snagar.Dev
//
// Role:
//   Mission checks 3-7, run after the schema check passed:
//     3. ids       - unique per kind
//     4. links     - every referenced task, leg, message, object exists
//     5. tasks     - rules per task type, no depends_on loops, ranges low <= high
//     6. leg flow  - every leg can be reached, the mission can end
//     7. files     - sounds, images, texts, scripts and 3D objects can be found
//   All results are collected in one run, each with its severity and JSON path.
//   Which check is an error and which is a warning: CODING_STANDARD.md 11.3.3.
//
// Functions:
//   run_checks_cai() - runs all checks on a mission.
//
// Leg flow rules (used by check 6 and by the engine):
//   - The first leg in the list starts the mission.
//   - start_leg starts a leg (and also reveals it, when hidden).
//   - When a leg succeeds and its on_success has no start_leg and no end_mission,
//     the next leg in the list starts. After the last leg, the mission ends with
//     success.
//
// Flow:
//   mission_io::load_mission_cai() -> schema passed -> run_checks_cai()
// =====================================================================================

#include "core/mission/io/paths.hpp"
#include "core/mission/io/report.hpp"
#include "core/mission/types.hpp"

namespace mx::mission::io
{

// check_options
// Role: what the file check (7) needs. Without folders, the file check is skipped.
struct check_options
{
  std::optional<mission_folders> folders;
  const object_finder_cai*       finder{ nullptr };  // nullptr = no X-Plane library
};

// Runs checks 3-7 on "m" and adds every result to "report".
void run_checks_cai(const mission& m, const check_options& options, load_report& report);

} // namespace mx::mission::io
