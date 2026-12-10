#pragma once
// =====================================================================================
// core/engine/checkpoint.hpp
// Developer: Snagar.Dev
//
// Role:
//   Checkpoints: save a mission in flight and go on later (CODING_STANDARD "Checkpoints").
//   A checkpoint is one JSON file in <plugin>/saves/: the mission's id and file, the
//   engine state (runner_checkpoint), where the plane was, and plane datarefs (fuel,
//   payload, time).
//
// Functions:
//   k_plane_datarefs        - the datarefs saved with the plane.
//   save_checkpoint_cai()   - writes a file (temp file, then rename).
//   load_checkpoint_cai()   - reads a file; false + "error" when it cannot.
//   list_checkpoints_cai()  - the checkpoints in a folder (for one mission id, or all),
//                             newest first.
//   checkpoint_name_cai()   - "<mission id>_<yyyymmdd_hhmmss>.json".
// =====================================================================================

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "core/engine/runner.hpp"

namespace mx::engine
{

inline constexpr int k_checkpoint_format = 1;

// Saved with the plane (arrays whole). Missing datarefs are skipped.
inline const std::vector<std::string> k_plane_datarefs = {
  "sim/flightmodel/weight/m_fuel",       // fuel per tank (kg)
  "sim/flightmodel/weight/m_fixed",      // payload (kg)
  "sim/flightmodel/weight/m_stations",   // weight per station (kg)
  "sim/time/zulu_time_sec",
  "sim/time/local_date_days",
};

struct checkpoint_file
{
  int                                        format{ k_checkpoint_format };
  std::string                                mission_id;
  std::string                                mission_title;
  std::string                                mission_file;   // UTF-8
  std::string                                saved_at;       // "2026-12-10 01:30:00" (local time)
  mx::sim::plane_state                       plane;
  std::map<std::string, std::vector<double>> datarefs;
  runner_checkpoint                          runner;
};

struct checkpoint_entry
{
  std::filesystem::path file;
  std::string           mission_id;
  std::string           mission_title;
  std::string           saved_at;
  double                elapsed_sec{ 0.0 };
  std::string           active_leg;
};

bool save_checkpoint_cai(const std::filesystem::path& file, const checkpoint_file& c, std::string& error);
bool load_checkpoint_cai(const std::filesystem::path& file, checkpoint_file& c, std::string& error);
std::vector<checkpoint_entry> list_checkpoints_cai(const std::filesystem::path& folder, const std::string& mission_id);
std::string checkpoint_name_cai(const std::string& mission_id);
std::string now_text_cai();

} // namespace mx::engine
