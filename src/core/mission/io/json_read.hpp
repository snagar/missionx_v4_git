#pragma once
// =====================================================================================
// core/mission/io/json_read.hpp
// Developer: Snagar.Dev
//
// Role:
//   Turns a parsed mission (nlohmann::ordered_json) into the mission model structs.
//   "//" keys are kept in each struct's comments list, with the key they came before.
//
// Functions:
//   read_mission_cai() - fills a mission from JSON. Never throws. Parts with a wrong
//                        type are skipped and reported, so the Designer can still
//                        open a broken mission.
//
// Flow:
//   mission_io::load_mission_cai() -> parse -> schema check -> read_mission_cai()
// =====================================================================================

#include <nlohmann/json.hpp>

#include "core/mission/io/report.hpp"
#include "core/mission/types.hpp"

namespace mx::mission::io
{

// Fills "out" from "root". Problems go to "report". Returns false when the root is
// not a JSON object (nothing could be read).
bool read_mission_cai(const nlohmann::ordered_json& root, mission& out, load_report& report);

} // namespace mx::mission::io
