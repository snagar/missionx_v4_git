#pragma once
// =====================================================================================
// core/mission/io/mission_io.hpp
// Developer: Snagar.Dev
//
// Role:
//   The two entry points for mission files: load and save.
//   No exception ever leaves these functions; every problem is in the report.
//
// Functions:
//   load_mission_cai() - reads, parses, schema-checks and reads a mission file.
//   save_mission_cai() - writes a mission file safely (temp file, then rename).
//
// Flow (load):
//   file -> read bytes -> parse (comments allowed) -> format check
//   (duplicate keys are found while parsing)
//   -> schema_checker_cai::validate_cai() -> read_mission_cai()
//   -> (schema passed) run_checks_cai(): checks 3-7 -> load_result
//
// Flow (save):
//   mission -> write_mission_cai() -> dump (UTF-8, indent 2) -> temp file -> rename
// =====================================================================================

#include <filesystem>

#include "core/mission/io/checks.hpp"
#include "core/mission/io/report.hpp"
#include "core/mission/io/schema_check.hpp"
#include "core/mission/types.hpp"

namespace mx::mission::io
{

// load_result
// Role: what a load gives back: the mission (as much as could be read) and the report.
struct load_result
{
  mission     data;
  load_report report;
  bool        parsed{ false };  // false = not valid JSON, "data" is empty
};

// Loads a mission file. The mission is always read as far as possible, even when the
// schema check fails, so the Designer can open it and fix it.
// Checks 3-7 run only when the schema check passed. The mission folders are worked out
// from "file". "finder" looks up 3D objects in the X-Plane library (nullptr = none).
load_result load_mission_cai(const std::filesystem::path& file,
                             const schema_checker_cai& checker,
                             const object_finder_cai*  finder = nullptr);

// Saves a mission file. Writes to "<file>.tmp" first, then replaces the file.
load_report save_mission_cai(const mission& m, const std::filesystem::path& file);

} // namespace mx::mission::io
