#pragma once
// =====================================================================================
// core/mission/io/json_write.hpp
// Developer: Snagar.Dev
//
// Role:
//   Turns the mission model structs back into JSON (nlohmann::ordered_json).
//   Keys are written in a fixed order (the schema's order). Each "//" comment is
//   written right before the key it was read before.
//   Optional values that are empty are not written, so the file does not grow.
//
// Functions:
//   write_mission_cai() - builds the JSON for a whole mission.
//
// Flow:
//   mission_io::save_mission_cai() -> write_mission_cai() -> dump -> file
// =====================================================================================

#include <nlohmann/json.hpp>

#include "core/mission/types.hpp"

namespace mx::mission::io
{

// Builds the JSON for a whole mission.
nlohmann::ordered_json write_mission_cai(const mission& m);

} // namespace mx::mission::io
